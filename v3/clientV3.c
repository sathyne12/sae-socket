#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

// sous windows
#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <winsock2.h>
    #include <ws2tcpip.h>
    typedef SOCKET socket_t;
    #define CLOSE_SOCKET(s) closesocket(s)
// sous linux
#else
    #include <unistd.h>
    #include <arpa/inet.h>
    #include <sys/socket.h>
    typedef int socket_t;
    #define INVALID_SOCKET (-1)
    #define SOCKET_ERROR (-1)
    #define CLOSE_SOCKET(s) close(s)
#endif

#define BUF_SIZE 128
#define TAILLE 10
#define NB_BATEAUX 5

// longueur des 5 bateaux de base
static const int longueurs_bateaux[NB_BATEAUX] = {5, 4, 3, 3, 2};

// envoie tout le message sur le socket
static int envoyer_ligne(socket_t sock, const char *message) {
    size_t longueur = strlen(message), envoyes = 0;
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

// remplit la grille avec des points pour l'eau
static void initialiser_grille(char grille[TAILLE][TAILLE]) {
    for (int i = 0; i < TAILLE; i++)
        for (int j = 0; j < TAILLE; j++) grille[i][j] = '.';
}

// vérifie que l'emplacement des bateaux soit possible (sur la grille et pas en contact avec un autre bateau)
static int placement_possible(char grille[TAILLE][TAILLE], int ligne,
                              int colonne, int longueur, int horizontal) {
    for (int k = 0; k < longueur; k++) {
        int l = ligne + (horizontal ? 0 : k);
        int c = colonne + (horizontal ? k : 0);
        if (l >= TAILLE || c >= TAILLE || grille[l][c] != '.') return 0;
    }
    return 1;
}

// place les 5 bateaux aléatoirement sur la grille
static void placer_bateaux_aleatoirement(char grille[TAILLE][TAILLE]) {
    for (int b = 0; b < NB_BATEAUX; b++) {
        int longueur = longueurs_bateaux[b], place = 0;
        while (!place) {
            int horizontal = rand() % 2;
            int ligne = rand() % TAILLE;
            int colonne = rand() % TAILLE;
            if (placement_possible(grille, ligne, colonne, longueur, horizontal)) {
                for (int k = 0; k < longueur; k++) {
                    int l = ligne + (horizontal ? 0 : k);
                    int c = colonne + (horizontal ? k : 0);
                    grille[l][c] = 'B';
                }
                place = 1;
            }
        }
    }
}

// affiche une grille avec les lettres et les chiffres
static void afficher_grille(const char *titre, char grille[TAILLE][TAILLE]) {
    printf("\n=== %s ===\n", titre);
    printf("    1 2 3 4 5 6 7 8 9 10\n");
    for (int i = 0; i < TAILLE; i++) {
        printf(" %c  ", (char)('A' + i));
        for (int j = 0; j < TAILLE; j++) printf("%c ", grille[i][j]);
        printf("\n");
    }
    printf("==============================\n");
}

// affiche la grille des bateaux puis la grille des tirs
static void afficher_deux_grilles(char bateaux[TAILLE][TAILLE],
                                  char tirs[TAILLE][TAILLE]) {
    afficher_grille("MA GRILLE DE BATEAUX (B = bateau, X = touche, o = manque)", bateaux);
    afficher_grille("MA GRILLE DE TIRS (X = touche, o = manque, ? = en attente)", tirs);
}

// convertit la saisie en indices de tableau
static int parser_case(const char *saisie, int *ligne, int *colonne) {
    if (!saisie || !saisie[0]) return -1;
    char l = (char)toupper((unsigned char)saisie[0]);
    if (l < 'A' || l > 'J') return -1;
    char *fin = NULL;
    long c = strtol(saisie + 1, &fin, 10);
    if (saisie[1] == '\0' || *fin != '\0' || c < 1 || c > 10) return -1;
    *ligne = l - 'A';
    *colonne = (int)c - 1;
    return 0;
}

// met à jour la grille de bateaux après un tir adverse et renvoie "HIT" ou "MISS"
static const char *appliquer_tir(char grille[TAILLE][TAILLE], int ligne, int colonne) {
    if (grille[ligne][colonne] == 'B') {
        grille[ligne][colonne] = 'X';
        return "HIT";
    }
    if (grille[ligne][colonne] == '.') grille[ligne][colonne] = 'o';
    return "MISS";
}

// renvoie 1 si tous les bateaux sont coulés, 0 sinon
static int flotte_detruite(char grille[TAILLE][TAILLE]) {
    for (int i = 0; i < TAILLE; i++)
        for (int j = 0; j < TAILLE; j++)
            if (grille[i][j] == 'B') return 0;
    return 1;
}

// demande une case de tir au joueur, l'envoie au serveur et met à jour la grille de tirs
static int jouer_un_coup(socket_t sock, int role, char grille_tirs[TAILLE][TAILLE],
                         const char *resultat_dernier_tir_adverse,
                         int *derniere_ligne, int *derniere_colonne) {
    char saisie[BUF_SIZE];
    int ligne = -1, colonne = -1;

    // demande une case valide pas encore jouée
    do {
        printf("\n[Joueur %d] Choisissez une case à attaquer (ex : E4) : ", role);
        if (!fgets(saisie, sizeof(saisie), stdin)) return -1;
        saisie[strcspn(saisie, "\r\n")] = '\0';
        if (parser_case(saisie, &ligne, &colonne) != 0) {
            printf("Saisie invalide : utilisez A1 à J10.\n");
        } else if (grille_tirs[ligne][colonne] != '.') {
            printf("Vous avez déjà tiré sur cette case. Choisissez-en une autre.\n");
            ligne = -1;
        }
    } while (ligne == -1);

    // envoie la case jouée et le résultat du dernier tir adverse au serveur
    char case_tiree[16];
    snprintf(case_tiree, sizeof(case_tiree), "%c%d", (char)('A' + ligne), colonne + 1);
    char envoi[BUF_SIZE];
    snprintf(envoi, sizeof(envoi), "continue %s %s\n",
             case_tiree, resultat_dernier_tir_adverse);
    if (envoyer_ligne(sock, envoi) != 0) {
        printf("Erreur lors de l'envoi au serveur.\n");
        return -1;
    }

    // marque la case en attente ('?') et affiche la grille de tirs
    grille_tirs[ligne][colonne] = '?';
    *derniere_ligne = ligne;
    *derniere_colonne = colonne;
    afficher_grille("MA GRILLE DE TIRS (X = touche, o = manque, ? = en attente)", grille_tirs);
    printf("Tir en %s envoyé. En attente du coup de l'adversaire...\n", case_tiree);
    return 0;
}

// reçoit et affiche en direct les coups et la gin de la partie pour un spectateur
static void observer_partie(socket_t sock) {
    char message[BUF_SIZE];
    printf("\nVous observez la partie. Vous ne pouvez pas jouer.\n");
    printf("Les événements de la partie vont s'afficher ci-dessous.\n");
    // boucle d'écoute des évènements diffusés par le serveur
    while (recevoir_ligne(sock, message, sizeof(message)) == 0) {
        char role[16], contenu[BUF_SIZE];
        if (sscanf(message, "EVT %15s %127[^\n]", role, contenu) == 2) {
            // vérifie si le serveur annonce la fin de la partie
            if (strcmp(role, "FIN") == 0) {
                if (strcmp(contenu, "1wins") == 0)
                    printf("\n=== FIN DE PARTIE : le Joueur 1 a gagné ! ===\n");
                else if (strcmp(contenu, "2wins") == 0)
                    printf("\n=== FIN DE PARTIE : le Joueur 2 a gagné ! ===\n");
                else
                    printf("\n=== Fin de partie : %s ===\n", contenu);
                break;
            }
            // affiche le coup joué et le résultat du tir précédent
            char case_tiree[16], resultat[16] = "NONE";
            if (sscanf(contenu, "continue %15s %15s", case_tiree, resultat) == 2) {
                printf("\n[Joueur %s] Tir joué en %s.\n", role, case_tiree);
                if (strcmp(resultat, "HIT") == 0)
                    printf("Le tir précédent de l'adversaire a TOUCHÉ.\n");
                else if (strcmp(resultat, "MISS") == 0)
                    printf("Le tir précédent de l'adversaire a MANQUÉ.\n");
            } else {
                printf("Événement reçu : %s %s\n", role, contenu);
            }
        } else {
            printf("Message reçu : %s\n", message);
        }
    }
    printf("\nLa connexion au serveur est terminée.\n");
}

int main(int argc, char *argv[]) {
    // vérifie les arguments IP et port
    if (argc != 3) {
        printf("Usage : %s adresse_ip port\n", argv[0]);
        return EXIT_FAILURE;
    }
    // convertit et vérifie le numéro de port
    char *fin_port = NULL;
    long port = strtol(argv[2], &fin_port, 10);
    if (*fin_port != '\0' || port < 1 || port > 65535) {
        printf("Port invalide.\n");
        return EXIT_FAILURE;
    }

// initialise winsock pour windows
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        printf("Erreur WSAStartup.\n");
        return EXIT_FAILURE;
    }
#endif
    // créé le socket réseau (TCP)
    socket_t sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock == INVALID_SOCKET) {
        perror("socket");
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    // configure l'adresse et le port du serveur ciblé
    struct sockaddr_in adresse_serveur;
    memset(&adresse_serveur, 0, sizeof(adresse_serveur));
    adresse_serveur.sin_family = AF_INET;
    adresse_serveur.sin_port = htons((unsigned short)port);
    if (inet_pton(AF_INET, argv[1], &adresse_serveur.sin_addr) <= 0) {
        printf("Adresse IP invalide.\n");
        CLOSE_SOCKET(sock);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }
    // connexion au serveur
    if (connect(sock, (struct sockaddr *)&adresse_serveur, sizeof(adresse_serveur)) == SOCKET_ERROR) {
        perror("connect");
        CLOSE_SOCKET(sock);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }
    printf("Connexion au serveur %s:%ld réussie.\n", argv[1], port);

    // attend le rôle ("J1", "J2" ou "SPECTATEUR") attribué par le serveur
    char message[BUF_SIZE];
    if (recevoir_ligne(sock, message, sizeof(message)) != 0) {
        printf("Connexion fermée avant la réception du rôle.\n");
        CLOSE_SOCKET(sock);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    // si le client est un spectateur, attend "start" puis passe en mode observation
    if (strcmp(message, "SPECTATEUR") == 0) {
        if (recevoir_ligne(sock, message, sizeof(message)) != 0 || strcmp(message, "start") != 0) {
            printf("Le serveur n'a pas envoyé start au spectateur.\n");
        } else {
            observer_partie(sock);
        }
        CLOSE_SOCKET(sock);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_SUCCESS;
    }
    // quitte si le serveur refuse la connexion (s'il y a trop de spectateurs)
    if (strcmp(message, "REFUSE") == 0) {
        printf("Connexion refusée : trop de spectateurs.\n");
        CLOSE_SOCKET(sock);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    // récupère le numéro de joueur (1 ou 2)
    int role = 0;
    if (strcmp(message, "J1") == 0) role = 1;
    else if (strcmp(message, "J2") == 0) role = 2;
    else {
        printf("Rôle inattendu reçu du serveur : %s\n", message);
        CLOSE_SOCKET(sock);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    // initialise les 2 grilles et place les bateaux aléatoirement
    srand((unsigned int)(time(NULL) + role * 100));
    char grille_bateaux[TAILLE][TAILLE], grille_tirs[TAILLE][TAILLE];
    initialiser_grille(grille_bateaux);
    initialiser_grille(grille_tirs);
    placer_bateaux_aleatoirement(grille_bateaux);
    printf("\nVous êtes le Joueur %d.\n", role);
    afficher_deux_grilles(grille_bateaux, grille_tirs);

    // attend le signal "start" du serveur pour commencer la partie
    if (role == 1)
        printf("En attente de la connexion du Joueur 2 et du signal 'start'...\n");
    else
        printf("En attente du signal 'start' du serveur...\n");

    if (recevoir_ligne(sock, message, sizeof(message)) != 0 || strcmp(message, "start") != 0) {
        printf("Le serveur n'a pas envoyé start (ou s'est déconnecté).\n");
        CLOSE_SOCKET(sock);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }
    printf("\nSignal 'start' reçu ! La partie commence.\n");

    // variables de suivi des tirs et des messages de victoire
    char resultat_dernier_tir_adverse[8] = "NONE";
    int derniere_ligne_tiree = -1, derniere_colonne_tiree = -1;
    const char *msg_victoire_moi = (role == 1) ? "1wins" : "2wins";
    const char *msg_victoire_adv = (role == 1) ? "2wins\n" : "1wins\n";

    // le joueur 1 tire en premier, le joueur 2 attend le premier tir
    if (role == 1) {
        if (jouer_un_coup(sock, role, grille_tirs, resultat_dernier_tir_adverse,
                          &derniere_ligne_tiree, &derniere_colonne_tiree) != 0)
            goto fin_client;
    } else {
        printf("En attente du premier tir du Joueur 1...\n");
    }

    // boucle principale du jeu
    while (1) {
        // attend la réponse du serveur et vérifie s'il est toujours connecté
        if (recevoir_ligne(sock, message, sizeof(message)) != 0) {
            printf("\nLe serveur s'est déconnecté.\n");
            break;
        }
        // vérifie si le joueur a gagné
        if (strcmp(message, msg_victoire_moi) == 0) {
            if (derniere_ligne_tiree != -1)
                grille_tirs[derniere_ligne_tiree][derniere_colonne_tiree] = 'X';
            afficher_deux_grilles(grille_bateaux, grille_tirs);
            printf("\n=== Joueur %d gagne ! Tous les bateaux adverses sont coulés (%s). ===\n",
                   role, msg_victoire_moi);
            break;
        }

        // découpe la réponse
        char case_adverse[8], resultat_mon_tir[8];
        if (sscanf(message, "continue %7s %7s", case_adverse, resultat_mon_tir) != 2) {
            printf("Message serveur invalide : %s\n", message);
            break;
        }
        // marque le tir du client sur sa grille de tirs
        if (derniere_ligne_tiree != -1) {
            if (strcmp(resultat_mon_tir, "HIT") == 0) {
                grille_tirs[derniere_ligne_tiree][derniere_colonne_tiree] = 'X';
                printf("\nVotre précédent tir a TOUCHÉ un bateau adverse !\n");
            } else if (strcmp(resultat_mon_tir, "MISS") == 0) {
                grille_tirs[derniere_ligne_tiree][derniere_colonne_tiree] = 'o';
                printf("\nVotre précédent tir est tombé dans l'eau (MANQUÉ).\n");
            } else {
                printf("Résultat de tir inconnu : %s\n", resultat_mon_tir);
                break;
            }
        }

        // applique le tir adverse sur la grille des bateaux et affiche les 2 grilles
        int ligne_adv, colonne_adv;
        if (parser_case(case_adverse, &ligne_adv, &colonne_adv) != 0) {
            printf("Case adverse invalide : %s\n", case_adverse);
            break;
        }
        const char *resultat = appliquer_tir(grille_bateaux, ligne_adv, colonne_adv);
        snprintf(resultat_dernier_tir_adverse, sizeof(resultat_dernier_tir_adverse), "%s", resultat);
        printf("Le Joueur %d tire en %s : %s.\n",
               (role == 1) ? 2 : 1, case_adverse,
               strcmp(resultat, "HIT") == 0 ? "TOUCHÉ" : "MANQUÉ");
        afficher_deux_grilles(grille_bateaux, grille_tirs);

        // vérifie si tous les bateaux du client sont coulés
        if (flotte_detruite(grille_bateaux)) {
            printf("\n=== Joueur %d gagne ! Tous vos bateaux ont été détruits. ===\n",
                   (role == 1) ? 2 : 1);
            envoyer_ligne(sock, msg_victoire_adv);
            break;
        }
        // joue le tour suivant
        if (jouer_un_coup(sock, role, grille_tirs, resultat_dernier_tir_adverse,
                          &derniere_ligne_tiree, &derniere_colonne_tiree) != 0)
            break;
    }

fin_client:
    // ferme la connexion
    CLOSE_SOCKET(sock);
#ifdef _WIN32
    WSACleanup();
#endif
    return EXIT_SUCCESS;
}