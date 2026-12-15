#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// sous windows
#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <winsock2.h>
    #include <ws2tcpip.h>
    typedef SOCKET socket_t;
    typedef int socket_len_t;
    #define CLOSE_SOCKET(s) closesocket(s)
// sous linux
#else
    #include <unistd.h>
    #include <arpa/inet.h>
    #include <sys/socket.h>
    #include <sys/select.h>
    typedef int socket_t;
    typedef socklen_t socket_len_t;
    #define INVALID_SOCKET (-1)
    #define SOCKET_ERROR (-1)
    #define CLOSE_SOCKET(s) close(s)
#endif

#define PORT 5000
#define BUF_SIZE 128
#define MAX_PARTIES 10
#define MAX_SPECTATEURS 10
#define MAX_HISTORIQUE 512
#define EVENT_SIZE (BUF_SIZE + 24)

#define ETAT_LIBRE 0
#define ETAT_ATTENTE_J2 1
#define ETAT_EN_COURS 2

// structure représentant un salon de jeu avec ses 2 joueurs, ses spectateurs et son historique
typedef struct {
    int etat;
    socket_t socket_j1;
    socket_t socket_j2;
    socket_t spectateurs[MAX_SPECTATEURS];
    int nb_spectateurs;
    char historique[MAX_HISTORIQUE][EVENT_SIZE];
    int nb_evenements;
    int tour_j1;
} Partie;

// envoie tout le message sur le socket
static int envoyer_ligne(socket_t sock, const char *message) {
    size_t longueur = strlen(message);
    size_t envoyes = 0;
    while (envoyes < longueur) {
        int n = send(sock, message + envoyes, (int)(longueur - envoyes), 0);
        if (n <= 0) {
            return -1;
        }
        envoyes += (size_t)n;
    }
    return 0;
}

// lit un message caractère par caractère jusqu'à un retour à la ligne
static int recevoir_ligne(socket_t sock, char *buffer, size_t taille) {
    size_t i = 0;
    while (i + 1 < taille) {
        char caractere;
        int n = recv(sock, &caractere, 1, 0);
        if (n <= 0) {
            return -1;
        }
        if (caractere == '\n') {
            break;
        }
        if (caractere != '\r') {
            buffer[i++] = caractere;
        }
    }
    buffer[i] = '\0';
    return 0;
}

// initialise ou réinitialise un salon de partie à l'état libre
static void initialiser_partie(Partie *p) {
    int i;
    p->etat = ETAT_LIBRE;
    p->socket_j1 = INVALID_SOCKET;
    p->socket_j2 = INVALID_SOCKET;
    for (i = 0; i < MAX_SPECTATEURS; i++) {
        p->spectateurs[i] = INVALID_SOCKET;
    }
    p->nb_spectateurs = 0;
    p->nb_evenements = 0;
    p->tour_j1 = 1;
}

// ferme tous les sockets d'une partie (joueurs et spectateurs) et libère le salon
static void fermer_et_liberer_partie(Partie parties[], int k) {
    int i;
    if (parties[k].socket_j1 != INVALID_SOCKET) {
        CLOSE_SOCKET(parties[k].socket_j1);
    }
    if (parties[k].socket_j2 != INVALID_SOCKET) {
        CLOSE_SOCKET(parties[k].socket_j2);
    }
    for (i = 0; i < parties[k].nb_spectateurs; i++) {
        if (parties[k].spectateurs[i] != INVALID_SOCKET) {
            CLOSE_SOCKET(parties[k].spectateurs[i]);
        }
    }
    initialiser_partie(&parties[k]);
    printf("[Serveur V34] Salon %d fermé et libéré.\n", k);
}

// ferme le socket d'un spectateur et le retire du tableau de la partie
static void retirer_spectateur(Partie *p, int indice) {
    int i;
    CLOSE_SOCKET(p->spectateurs[indice]);
    for (i = indice; i < p->nb_spectateurs - 1; i++) {
        p->spectateurs[i] = p->spectateurs[i + 1];
    }
    p->spectateurs[p->nb_spectateurs - 1] = INVALID_SOCKET;
    p->nb_spectateurs--;
}

// enregistre l'événement dans l'historique de la partie et l'envoie à tous ses spectateurs
static void diffuser_evenement(Partie *p, int k, const char *role, const char *message) {
    char evenement[EVENT_SIZE];
    int i = 0;
    snprintf(evenement, sizeof(evenement), "EVT %s %s\n", role, message);

    // sauvegarde l'événement pour les spectateurs qui rejoindront plus tard
    if (p->nb_evenements < MAX_HISTORIQUE) {
        snprintf(p->historique[p->nb_evenements], EVENT_SIZE, "%s", evenement);
        p->nb_evenements++;
    }

    // envoie l'événement à chaque spectateur connecté sur cette partie
    while (i < p->nb_spectateurs) {
        if (envoyer_ligne(p->spectateurs[i], evenement) != 0) {
            printf("[Serveur V34] Partie %d : un spectateur s'est déconnecté.\n", k);
            retirer_spectateur(p, i);
        } else {
            i++;
        }
    }
}

// recherche l'indice d'une partie en attente d'un second joueur (-1 si aucune)
static int trouver_partie_en_attente(Partie parties[]) {
    int k;
    for (k = 0; k < MAX_PARTIES; k++) {
        if (parties[k].etat == ETAT_ATTENTE_J2) {
            return k;
        }
    }
    return -1;
}

// recherche l'indice d'un salon libre pour créer une nouvelle partie (-1 si plein)
static int trouver_partie_libre(Partie parties[]) {
    int k;
    for (k = 0; k < MAX_PARTIES; k++) {
        if (parties[k].etat == ETAT_LIBRE) {
            return k;
        }
    }
    return -1;
}

// accepte un nouveau client, lit sa demande (JOUER ou SPECTATEUR) et l'oriente vers un salon
static void traiter_nouvelle_connexion(socket_t socket_serveur, Partie parties[]) {
    struct sockaddr_in addr_client;
    socket_len_t len_client = (socket_len_t)sizeof(addr_client);
    socket_t nouveau = accept(socket_serveur, (struct sockaddr *)&addr_client, &len_client);
    char demande[BUF_SIZE];
    char mode[32];
    int cible = -1;

    if (nouveau == INVALID_SOCKET) {
        perror("accept");
        return;
    }

    // reçoit la ligne de demande du client
    if (recevoir_ligne(nouveau, demande, sizeof(demande)) != 0) {
        CLOSE_SOCKET(nouveau);
        return;
    }

    // extrait le mode demandé et le numéro de partie éventuel
    if (sscanf(demande, "%31s %d", mode, &cible) < 1) {
        envoyer_ligne(nouveau, "REFUSE demande invalide\n");
        CLOSE_SOCKET(nouveau);
        return;
    }

    // gère un client qui souhaite jouer
    if (strcmp(mode, "JOUER") == 0) {
        int k = -1;
        // sélectionne le salon demandé ou trouve automatiquement une partie ouverte/libre
        if (cible >= 0 && cible < MAX_PARTIES) {
            k = cible;
        } else {
            k = trouver_partie_en_attente(parties);
            if (k == -1) {
                k = trouver_partie_libre(parties);
            }
        }

        // refuse si aucun salon n'est disponible
        if (k == -1) {
            envoyer_ligne(nouveau, "REFUSE aucun salon disponible\n");
            CLOSE_SOCKET(nouveau);
            printf("[Serveur V34] Connexion JOUER refusée : salons pleins.\n");
            return;
        }

        // créé la partie si le salon est libre et attribue le rôle J1
        if (parties[k].etat == ETAT_LIBRE) {
            char reponse[BUF_SIZE];
            snprintf(reponse, sizeof(reponse), "J1 %d\n", k);
            if (envoyer_ligne(nouveau, reponse) != 0) {
                CLOSE_SOCKET(nouveau);
                return;
            }
            parties[k].etat = ETAT_ATTENTE_J2;
            parties[k].socket_j1 = nouveau;
            parties[k].tour_j1 = 1;
            printf("[Serveur V34] Partie %d créée : Joueur 1 connecté.\n", k);
        // complète la partie si J1 attendait, attribue J2 et envoie "start"
        } else if (parties[k].etat == ETAT_ATTENTE_J2) {
            char reponse[BUF_SIZE];
            int h;
            snprintf(reponse, sizeof(reponse), "J2 %d\n", k);
            if (envoyer_ligne(nouveau, reponse) != 0) {
                CLOSE_SOCKET(nouveau);
                return;
            }
            parties[k].socket_j2 = nouveau;
            if (envoyer_ligne(parties[k].socket_j1, "start\n") != 0 ||
                envoyer_ligne(parties[k].socket_j2, "start\n") != 0) {
                printf("[Serveur V34] Partie %d : erreur envoi start.\n", k);
                fermer_et_liberer_partie(parties, k);
                return;
            }
            parties[k].etat = ETAT_EN_COURS;
            for (h = 0; h < parties[k].nb_spectateurs; h++) {
                envoyer_ligne(parties[k].spectateurs[h], "start\n");
            }
            printf("[Serveur V34] Partie %d : Joueur 2 connecté, partie démarrée !\n", k);
        } else {
            envoyer_ligne(nouveau, "REFUSE partie deja complete\n");
            CLOSE_SOCKET(nouveau);
        }
    // gère un client qui souhaite observer une partie en tant que spectateur
    } else if (strcmp(mode, "SPECTATEUR") == 0) {
        if (cible < 0 || cible >= MAX_PARTIES || parties[cible].etat == ETAT_LIBRE) {
            envoyer_ligne(nouveau, "REFUSE partie inexistante\n");
            CLOSE_SOCKET(nouveau);
            return;
        }
        if (parties[cible].nb_spectateurs >= MAX_SPECTATEURS) {
            envoyer_ligne(nouveau, "REFUSE trop de spectateurs\n");
            CLOSE_SOCKET(nouveau);
            return;
        }
        char reponse[BUF_SIZE];
        int h;
        snprintf(reponse, sizeof(reponse), "SPECTATEUR %d\n", cible);
        if (envoyer_ligne(nouveau, reponse) != 0) {
            CLOSE_SOCKET(nouveau);
            return;
        }
        if (parties[cible].etat == ETAT_EN_COURS) {
            if (envoyer_ligne(nouveau, "start\n") != 0) {
                CLOSE_SOCKET(nouveau);
                return;
            }
        }
        parties[cible].spectateurs[parties[cible].nb_spectateurs++] = nouveau;
        printf("[Serveur V34] Partie %d : nouveau spectateur (%d).\n",
               cible, parties[cible].nb_spectateurs);

        // envoie l'historique des coups déjà joués au nouveau spectateur
        for (h = 0; h < parties[cible].nb_evenements; h++) {
            if (envoyer_ligne(nouveau, parties[cible].historique[h]) != 0) {
                retirer_spectateur(&parties[cible], parties[cible].nb_spectateurs - 1);
                break;
            }
        }
    } else {
        envoyer_ligne(nouveau, "REFUSE mode inconnu\n");
        CLOSE_SOCKET(nouveau);
    }
}

int main(void) {
    socket_t socket_serveur;
    struct sockaddr_in adresse;
    int option = 1;
    Partie parties[MAX_PARTIES];
    int k;

// initialise winsock
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        printf("Erreur WSAStartup.\n");
        return EXIT_FAILURE;
    }
#endif
    // initialise tous les salons de parties
    for (k = 0; k < MAX_PARTIES; k++) {
        initialiser_partie(&parties[k]);
    }

    // créé le socket d'écoute du serveur (TCP)
    socket_serveur = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_serveur == INVALID_SOCKET) {
        perror("socket");
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    // permet de réutiliser le port immédiatement après la fermeture du serveur
    setsockopt(socket_serveur, SOL_SOCKET, SO_REUSEADDR,
               (const char *)&option, (int)sizeof(option));

    // configure l'adresse locale et le port d'écoute
    memset(&adresse, 0, sizeof(adresse));
    adresse.sin_family = AF_INET;
    adresse.sin_addr.s_addr = htonl(INADDR_ANY);
    adresse.sin_port = htons(PORT);

    // associe le socket à l'adresse et au port configurés
    if (bind(socket_serveur, (struct sockaddr *)&adresse, sizeof(adresse)) == SOCKET_ERROR) {
        perror("bind");
        CLOSE_SOCKET(socket_serveur);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    // met le socket en mode écoute avec une file d'attente de 20 connexions maximales
    if (listen(socket_serveur, 20) == SOCKET_ERROR) {
        perror("listen");
        CLOSE_SOCKET(socket_serveur);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    printf("[Serveur V34] Multi-parties & spectateurs en écoute sur le port %d...\n", PORT);

    // boucle principale du serveur gérant toutes les parties simultanées via select
    while (1) {
        fd_set ensemble;
        socket_t max_socket = socket_serveur;
        int resultat_select;

        // prépare l'ensemble des sockets à surveiller (écoute + toutes les parties en cours)
        FD_ZERO(&ensemble);
        FD_SET(socket_serveur, &ensemble);

        for (k = 0; k < MAX_PARTIES; k++) {
            if (parties[k].etat != ETAT_LIBRE) {
                int s;
                if (parties[k].socket_j1 != INVALID_SOCKET) {
                    FD_SET(parties[k].socket_j1, &ensemble);
                    if (parties[k].socket_j1 > max_socket) {
                        max_socket = parties[k].socket_j1;
                    }
                }
                if (parties[k].socket_j2 != INVALID_SOCKET) {
                    FD_SET(parties[k].socket_j2, &ensemble);
                    if (parties[k].socket_j2 > max_socket) {
                        max_socket = parties[k].socket_j2;
                    }
                }
                for (s = 0; s < parties[k].nb_spectateurs; s++) {
                    FD_SET(parties[k].spectateurs[s], &ensemble);
                    if (parties[k].spectateurs[s] > max_socket) {
                        max_socket = parties[k].spectateurs[s];
                    }
                }
            }
        }

// attend une activité sur l'un des sockets surveillés
#ifdef _WIN32
        resultat_select = select(0, &ensemble, NULL, NULL, NULL);
#else
        resultat_select = select(max_socket + 1, &ensemble, NULL, NULL, NULL);
#endif
        if (resultat_select == SOCKET_ERROR) {
            perror("select");
            break;
        }

        // traite une éventuelle nouvelle connexion sur le socket d'écoute
        if (FD_ISSET(socket_serveur, &ensemble)) {
            traiter_nouvelle_connexion(socket_serveur, parties);
        }

        // parcourt chaque partie active pour traiter l'activité de ses clients
        for (k = 0; k < MAX_PARTIES; k++) {
            if (parties[k].etat == ETAT_LIBRE) {
                continue;
            }

            // vérifie si un spectateur de la partie s'est déconnecté ou a envoyé des données
            int s = 0;
            while (s < parties[k].nb_spectateurs) {
                socket_t sock_spec = parties[k].spectateurs[s];
                if (FD_ISSET(sock_spec, &ensemble)) {
                    char caractere;
                    int n = recv(sock_spec, &caractere, 1, 0);
                    if (n <= 0) {
                        printf("[Serveur V34] Partie %d : spectateur déconnecté.\n", k);
                        retirer_spectateur(&parties[k], s);
                    } else {
                        // ignore tout message envoyé par un spectateur
                        s++;
                    }
                } else {
                    s++;
                }
            }

            // surveille si J1 se déconnecte pendant l'attente de J2
            if (parties[k].etat == ETAT_ATTENTE_J2) {
                if (FD_ISSET(parties[k].socket_j1, &ensemble)) {
                    char caractere;
                    int n = recv(parties[k].socket_j1, &caractere, 1, 0);
                    if (n <= 0) {
                        printf("[Serveur V34] Partie %d : J1 déconnecté avant le début.\n", k);
                        fermer_et_liberer_partie(parties, k);
                    }
                }
                continue;
            }

            // traite les échanges d'une partie en cours
            if (parties[k].etat == ETAT_EN_COURS) {
                socket_t sock_j1 = parties[k].socket_j1;
                socket_t sock_j2 = parties[k].socket_j2;
                socket_t sock_actif = parties[k].tour_j1 ? sock_j1 : sock_j2;
                socket_t sock_inactif = parties[k].tour_j1 ? sock_j2 : sock_j1;

                // détecte une déconnexion du joueur qui n'a pas la main
                if (FD_ISSET(sock_inactif, &ensemble)) {
                    char caractere;
                    int n = recv(sock_inactif, &caractere, 1, 0);
                    if (n <= 0) {
                        printf("[Serveur V34] Partie %d : %s déconnecté.\n",
                               k, parties[k].tour_j1 ? "J2" : "J1");
                        fermer_et_liberer_partie(parties, k);
                        continue;
                    }
                }

                // traite le message du joueur dont c'est le tour
                if (FD_ISSET(sock_actif, &ensemble)) {
                    char message[BUF_SIZE];
                    if (recevoir_ligne(sock_actif, message, sizeof(message)) != 0) {
                        printf("[Serveur V34] Partie %d : %s déconnecté.\n",
                               k, parties[k].tour_j1 ? "J1" : "J2");
                        fermer_et_liberer_partie(parties, k);
                        continue;
                    }

                    // vérifie si un joueur annonce la victoire de son adversaire
                    if (parties[k].tour_j1 && strcmp(message, "2wins") == 0) {
                        envoyer_ligne(sock_j2, "2wins\n");
                        diffuser_evenement(&parties[k], k, "FIN", "2wins");
                        printf("[Serveur V34] Partie %d : Joueur 2 gagne !\n", k);
                        fermer_et_liberer_partie(parties, k);
                    } else if (!parties[k].tour_j1 && strcmp(message, "1wins") == 0) {
                        envoyer_ligne(sock_j1, "1wins\n");
                        diffuser_evenement(&parties[k], k, "FIN", "1wins");
                        printf("[Serveur V34] Partie %d : Joueur 1 gagne !\n", k);
                        fermer_et_liberer_partie(parties, k);
                    } else {
                        // relaie le coup à l'adversaire, le diffuse aux spectateurs et change de tour
                        char relais[BUF_SIZE + 2];
                        snprintf(relais, sizeof(relais), "%s\n", message);
                        if (envoyer_ligne(sock_inactif, relais) != 0) {
                            printf("[Serveur V34] Partie %d : adversaire déconnecté.\n", k);
                            fermer_et_liberer_partie(parties, k);
                            continue;
                        }
                        printf("[Serveur V34] Partie %d (%s -> %s) : %s\n",
                               k,
                               parties[k].tour_j1 ? "J1" : "J2",
                               parties[k].tour_j1 ? "J2" : "J1",
                               message);
                        diffuser_evenement(&parties[k], k,
                                           parties[k].tour_j1 ? "J1" : "J2",
                                           message);
                        parties[k].tour_j1 = !parties[k].tour_j1;
                    }
                }
            }
        }
    }

    // ferme toutes les parties encore actives et le socket serveur
    for (k = 0; k < MAX_PARTIES; k++) {
        if (parties[k].etat != ETAT_LIBRE) {
            fermer_et_liberer_partie(parties, k);
        }
    }
    CLOSE_SOCKET(socket_serveur);
#ifdef _WIN32
    WSACleanup();
#endif
    return EXIT_SUCCESS;
}