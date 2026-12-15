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
#define MAX_SPECTATEURS 10
#define MAX_HISTORIQUE 512
#define EVENT_SIZE (BUF_SIZE + 24)

// envoie tout le message sur le socket
static int envoyer_ligne(socket_t sock, const char *message) {
    size_t longueur = strlen(message);
    size_t envoyes = 0;
    while (envoyes < longueur) {
        int n = send(sock, message + envoyes, (int)(longueur - envoyes), 0);
        if (n <= 0) return -1;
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
        if (n <= 0) return -1;
        if (caractere == '\n') break;
        if (caractere != '\r') buffer[i++] = caractere;
    }
    buffer[i] = '\0';
    return 0;
}

// ferme le socket d'un spectateur et le retire du tableau
static void retirer_spectateur(socket_t spectateurs[], int *nb, int indice) {
    CLOSE_SOCKET(spectateurs[indice]);
    for (int i = indice; i < *nb - 1; i++)
        spectateurs[i] = spectateurs[i + 1];
    (*nb)--;
}

// enregistre l'évènement dans l'historique et l'envoie à tous les spectateurs
static void diffuser_evenement(socket_t spectateurs[], int *nb_spectateurs,
                               char historique[][EVENT_SIZE], int *nb_evenements,
                               const char *role, const char *message) {
    char evenement[EVENT_SIZE];
    snprintf(evenement, sizeof(evenement), "EVT %s %s\n", role, message);

    // sauvegarde l'événement pour les spectateurs qui rejoindront plus tard
    if (*nb_evenements < MAX_HISTORIQUE) {
        snprintf(historique[*nb_evenements], EVENT_SIZE, "%s", evenement);
        (*nb_evenements)++;
    }

    // envoie l'événement à chaque spectateur connecté
    for (int i = 0; i < *nb_spectateurs; ) {
        if (envoyer_ligne(spectateurs[i], evenement) != 0) {
            printf("[Serveur V3] Un spectateur s'est déconnecté.\n");
            retirer_spectateur(spectateurs, nb_spectateurs, i);
        } else {
            i++;
        }
    }
}

int main(void) {
// initialise winsock
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        printf("Erreur WSAStartup.\n");
        return EXIT_FAILURE;
    }
#endif
    // créé le socket d'écoute du serveur (TCP)
    socket_t socket_serveur = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_serveur == INVALID_SOCKET) {
        perror("socket");
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    // permet de réutiliser le port immédiatement après la fermeture du serveur
    int option = 1;
    setsockopt(socket_serveur, SOL_SOCKET, SO_REUSEADDR,
               (const char *)&option, (int)sizeof(option));

    // configure l'adresse locale et le port d'écoute
    struct sockaddr_in adresse;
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
    // met le socket en mode écoute avec une file d'attente de 10 connexions maximales
    if (listen(socket_serveur, 10) == SOCKET_ERROR) {
        perror("listen");
        CLOSE_SOCKET(socket_serveur);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    printf("[Serveur V3] En écoute sur le port %d...\n", PORT);

    // boucle principale du serveur qui attend les parties en continu
    while (1) {
        struct sockaddr_in addr_client;
        socket_len_t len_client = (socket_len_t)sizeof(addr_client);

        // accepte le client 1 et lui attribue le rôle J1
        socket_t socket_j1 = accept(socket_serveur, (struct sockaddr *)&addr_client, &len_client);
        if (socket_j1 == INVALID_SOCKET) {
            perror("accept J1");
            continue;
        }
        printf("\n[Serveur V3] Premier client : J1.\n");
        if (envoyer_ligne(socket_j1, "J1\n") != 0) {
            CLOSE_SOCKET(socket_j1);
            continue;
        }

        // accepte le client 2 et lui attribue le rôle J2
        len_client = (socket_len_t)sizeof(addr_client);
        socket_t socket_j2 = accept(socket_serveur, (struct sockaddr *)&addr_client, &len_client);
        if (socket_j2 == INVALID_SOCKET) {
            perror("accept J2");
            CLOSE_SOCKET(socket_j1);
            continue;
        }
        printf("[Serveur V3] Deuxième client : J2.\n");
        if (envoyer_ligne(socket_j2, "J2\n") != 0) {
            CLOSE_SOCKET(socket_j1);
            CLOSE_SOCKET(socket_j2);
            continue;
        }

        // envoie le signal "start" aux deux joueurs pour lancer la partie
        if (envoyer_ligne(socket_j1, "start\n") != 0 ||
            envoyer_ligne(socket_j2, "start\n") != 0) {
            printf("[Serveur V3] Impossible de démarrer la partie.\n");
            CLOSE_SOCKET(socket_j1);
            CLOSE_SOCKET(socket_j2);
            continue;
        }
        printf("[Serveur V3] Partie commencée. Les connexions suivantes seront spectatrices.\n");

        // initialise les structures de suivi des spectateurs et de la partie
        socket_t spectateurs[MAX_SPECTATEURS];
        int nb_spectateurs = 0;
        char historique[MAX_HISTORIQUE][EVENT_SIZE];
        int nb_evenements = 0;
        char message[BUF_SIZE];
        int tour_j1 = 1;
        int partie_terminee = 0;

        // boucle d'arbitrage avec select pour gérer joueurs et spectateurs en parallèle
        while (!partie_terminee) {
            // prépare l'ensemble des sockets à surveiller
            fd_set ensemble;
            FD_ZERO(&ensemble);
            FD_SET(socket_serveur, &ensemble);
            FD_SET(tour_j1 ? socket_j1 : socket_j2, &ensemble);
            for (int i = 0; i < nb_spectateurs; i++)
                FD_SET(spectateurs[i], &ensemble);

// attend une activité sur l'un des sockets surveillés
#ifdef _WIN32
            int resultat_select = select(0, &ensemble, NULL, NULL, NULL);
#else
            socket_t max_socket = socket_serveur;
            if ((tour_j1 ? socket_j1 : socket_j2) > max_socket)
                max_socket = tour_j1 ? socket_j1 : socket_j2;
            for (int i = 0; i < nb_spectateurs; i++)
                if (spectateurs[i] > max_socket) max_socket = spectateurs[i];
            int resultat_select = select(max_socket + 1, &ensemble, NULL, NULL, NULL);
#endif
            if (resultat_select == SOCKET_ERROR) {
                perror("select");
                break;
            }

            // gère l'activité d'un nouveau client et lui attribue le rôle SPECTATEUR
            if (FD_ISSET(socket_serveur, &ensemble)) {
                len_client = (socket_len_t)sizeof(addr_client);
                socket_t nouveau = accept(socket_serveur,
                                          (struct sockaddr *)&addr_client, &len_client);
                if (nouveau != INVALID_SOCKET) {
                    if (nb_spectateurs >= MAX_SPECTATEURS) {
                        envoyer_ligne(nouveau, "REFUSE\n");
                        CLOSE_SOCKET(nouveau);
                        printf("[Serveur V3] Limite de spectateurs atteinte.\n");
                    } else if (envoyer_ligne(nouveau, "SPECTATEUR\n") != 0 ||
                               envoyer_ligne(nouveau, "start\n") != 0) {
                        CLOSE_SOCKET(nouveau);
                    } else {
                        spectateurs[nb_spectateurs++] = nouveau;
                        printf("[Serveur V3] Nouveau spectateur connecté (%d).\n", nb_spectateurs);
                        // envoie l'historique des coups déjà joués au nouveau spectateur
                        int ok = 1;
                        for (int h = 0; h < nb_evenements; h++) {
                            if (envoyer_ligne(nouveau, historique[h]) != 0) {
                                ok = 0;
                                break;
                            }
                        }
                        if (!ok) retirer_spectateur(spectateurs, &nb_spectateurs,
                                                    nb_spectateurs - 1);
                    }
                }
            }

            // vérifie si un spectateur s'est déconnecté ou a envoyé des données
            for (int i = 0; i < nb_spectateurs; ) {
                if (FD_ISSET(spectateurs[i], &ensemble)) {
                    char caractere;
                    int n = recv(spectateurs[i], &caractere, 1, 0);
                    if (n <= 0) {
                        printf("[Serveur V3] Spectateur déconnecté.\n");
                        retirer_spectateur(spectateurs, &nb_spectateurs, i);
                    } else {
                        // ignore tout message envoyé par un spectateur
                        i++;
                    }
                } else {
                    i++;
                }
            }

            // traite le coup du joueur dont c'est le tour
            socket_t socket_actif = tour_j1 ? socket_j1 : socket_j2;
            if (FD_ISSET(socket_actif, &ensemble)) {
                // reçoit le message du joueur actif et vérifie s'il est toujours connecté
                if (recevoir_ligne(socket_actif, message, sizeof(message)) != 0) {
                    printf("[Serveur V3] %s déconnecté. Fin de partie.\n", tour_j1 ? "J1" : "J2");
                    break;
                }
                // vérifie si un joueur annonce la victoire de son adversaire
                if (tour_j1 && strcmp(message, "2wins") == 0) {
                    envoyer_ligne(socket_j2, "2wins\n");
                    diffuser_evenement(spectateurs, &nb_spectateurs, historique,
                                       &nb_evenements, "FIN", "2wins");
                    printf("[Serveur V3] Joueur 2 gagne !\n");
                    partie_terminee = 1;
                } else if (!tour_j1 && strcmp(message, "1wins") == 0) {
                    envoyer_ligne(socket_j1, "1wins\n");
                    diffuser_evenement(spectateurs, &nb_spectateurs, historique,
                                       &nb_evenements, "FIN", "1wins");
                    printf("[Serveur V3] Joueur 1 gagne !\n");
                    partie_terminee = 1;
                } else {
                    // relaie le coup à l'adversaire et le diffuse aux spectateurs
                    char relais[BUF_SIZE + 2];
                    snprintf(relais, sizeof(relais), "%s\n", message);
                    socket_t socket_adverse = tour_j1 ? socket_j2 : socket_j1;
                    if (envoyer_ligne(socket_adverse, relais) != 0) {
                        printf("[Serveur V3] Le joueur adverse s'est déconnecté.\n");
                        break;
                    }
                    printf("[Serveur V3] %s -> %s : %s\n",
                           tour_j1 ? "J1" : "J2", tour_j1 ? "J2" : "J1", message);
                    diffuser_evenement(spectateurs, &nb_spectateurs, historique,
                                       &nb_evenements, tour_j1 ? "J1" : "J2", message);
                    tour_j1 = !tour_j1;
                }
            }
        }

        // ferme les sockets des deux joueurs et de tous les spectateurs
        CLOSE_SOCKET(socket_j1);
        CLOSE_SOCKET(socket_j2);
        for (int i = 0; i < nb_spectateurs; i++)
            CLOSE_SOCKET(spectateurs[i]);
        printf("[Serveur V3] Partie terminée. Connexions fermées.\n");
    }

    // ferme le socket serveur
    CLOSE_SOCKET(socket_serveur);
#ifdef _WIN32
    WSACleanup();
#endif
    return EXIT_SUCCESS;
}