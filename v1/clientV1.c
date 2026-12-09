#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <winsock2.h>
    #include <ws2tcpip.h>
    typedef SOCKET socket_t;
    typedef int socket_len_t;
    #define CLOSE_SOCKET(s) closesocket(s)
#else
    #include <unistd.h>
    #include <arpa/inet.h>
    #include <sys/socket.h>
    typedef int socket_t;
    typedef socklen_t socket_len_t;
    #define INVALID_SOCKET (-1)
    #define SOCKET_ERROR (-1)
    #define CLOSE_SOCKET(s) close(s)
#endif

#define BUF_SIZE 128
#define TAILLE 10
#define NB_BATEAUX 5

static const int longueurs_bateaux[NB_BATEAUX] = {5, 4, 3, 3, 2};

/* Envoie intégralement une chaîne, même si send() n'envoie qu'une partie. */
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

/* Reçoit une ligne TCP jusqu'au caractère '\n'. */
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

/* Initialise une grille avec des cases d'eau ('.'). */
static void initialiser_grille(char grille[TAILLE][TAILLE]) {
    for (int i = 0; i < TAILLE; i++)
        for (int j = 0; j < TAILLE; j++)
            grille[i][j] = '.';
}

/* Vérifie qu'un bateau peut être placé à cet endroit. */
static int placement_possible(char grille[TAILLE][TAILLE], int ligne,
                              int colonne, int longueur, int horizontal) {
    for (int k = 0; k < longueur; k++) {
        int l = ligne + (horizontal ? 0 : k);
        int c = colonne + (horizontal ? k : 0);
        if (l >= TAILLE || c >= TAILLE || grille[l][c] != '.') return 0;
    }
    return 1;
}

/* Place aléatoirement les cinq bateaux sur la grille du joueur. */
static void placer_bateaux_aleatoirement(char grille[TAILLE][TAILLE]) {
    for (int b = 0; b < NB_BATEAUX; b++) {
        int longueur = longueurs_bateaux[b];
        int place = 0;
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

/* Affiche une grille avec ses coordonnées. */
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

static void afficher_deux_grilles(char bateaux[TAILLE][TAILLE],
                                  char tirs[TAILLE][TAILLE]) {
    afficher_grille("MA GRILLE DE BATEAUX (B = bateau, X = touche, o = manque)", bateaux);
    afficher_grille("MA GRILLE DE TIRS (X = touche, o = manque)", tirs);
}

/* Transforme une saisie comme E4 en indices de tableau. */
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

/* Applique un tir reçu sur la grille de bateaux. Retourne HIT ou MISS. */
static const char *appliquer_tir(char grille[TAILLE][TAILLE], int ligne, int colonne) {
    if (grille[ligne][colonne] == 'B') {
        grille[ligne][colonne] = 'X';
        return "HIT";
    }
    if (grille[ligne][colonne] == '.') grille[ligne][colonne] = 'o';
    return "MISS";
}

/* Vérifie si tous les bateaux du joueur ont été touchés. */
static int flotte_detruite(char grille[TAILLE][TAILLE]) {
    for (int i = 0; i < TAILLE; i++)
        for (int j = 0; j < TAILLE; j++)
            if (grille[i][j] == 'B') return 0;
    return 1;
}

int main(int argc, char *argv[]) {
    if (argc != 3) {
        printf("Usage : %s adresse_ip port\n", argv[0]);
        return EXIT_FAILURE;
    }

    char *fin_port = NULL;
    long port = strtol(argv[2], &fin_port, 10);
    if (*fin_port != '\0' || port < 1 || port > 65535) {
        printf("Port invalide.\n");
        return EXIT_FAILURE;
    }

#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        printf("Erreur WSAStartup.\n");
        return EXIT_FAILURE;
    }
#endif

    socket_t sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock == INVALID_SOCKET) {
        perror("socket");
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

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

    if (connect(sock, (struct sockaddr *)&adresse_serveur, sizeof(adresse_serveur)) == SOCKET_ERROR) {
        perror("connect");
        CLOSE_SOCKET(sock);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }
    printf("Connexion au serveur %s:%ld réussie.\n", argv[1], port);

    char message[BUF_SIZE];
    if (recevoir_ligne(sock, message, sizeof(message)) != 0 || strcmp(message, "start") != 0) {
        printf("Le serveur n'a pas envoyé le message start.\n");
        CLOSE_SOCKET(sock);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    srand((unsigned int)time(NULL));
    char grille_bateaux[TAILLE][TAILLE];
    char grille_tirs[TAILLE][TAILLE];
    initialiser_grille(grille_bateaux);
    initialiser_grille(grille_tirs);
    placer_bateaux_aleatoirement(grille_bateaux);

    printf("\nLa partie commence. Vous êtes le joueur 1.\n");
    afficher_deux_grilles(grille_bateaux, grille_tirs);

    /* Résultat du dernier tir du serveur, transmis avec le prochain tir client. */
    char resultat_dernier_tir_serveur[8] = "NONE";

    while (1) {
        char saisie[BUF_SIZE];
        int ligne, colonne;

        do {
            printf("Choisissez une case à attaquer (ex : E4) : ");
            if (!fgets(saisie, sizeof(saisie), stdin)) {
                printf("Fin de saisie.\n");
                goto fin_client;
            }
            saisie[strcspn(saisie, "\r\n")] = '\0';
            if (parser_case(saisie, &ligne, &colonne) != 0) {
                printf("Saisie invalide : utilisez A1 à J10.\n");
            } else if (grille_tirs[ligne][colonne] != '.') {
                printf("Vous avez déjà tiré sur cette case. Choisissez-en une autre.\n");
                ligne = -1;
            }
        } while (ligne == -1);

        char case_tiree[16];
        snprintf(case_tiree, sizeof(case_tiree), "%c%d", 'A' + ligne, colonne + 1);
        char envoi[BUF_SIZE];
        snprintf(envoi, sizeof(envoi), "SHOT|%s|%s\n", case_tiree, resultat_dernier_tir_serveur);
        if (envoyer_ligne(sock, envoi) != 0) {
            printf("Erreur lors de l'envoi au serveur.\n");
            break;
        }

        if (recevoir_ligne(sock, message, sizeof(message)) != 0) {
            printf("Le serveur s'est déconnecté.\n");
            break;
        }

        if (strcmp(message, "1wins") == 0) {
            printf("\nVous avez gagné ! Le serveur vous annonce 1wins.\n");
            break;
        }
        if (strcmp(message, "2wins") == 0) {
            printf("\nLe serveur annonce 2wins : le joueur 2 a gagné.\n");
            break;
        }

        char case_serveur[8], resultat_tir_client[8];
        if (sscanf(message, "CONTINUE|%7[^|]|%7s", case_serveur, resultat_tir_client) != 2) {
            printf("Message serveur invalide : %s\n", message);
            break;
        }

        /* Le serveur nous communique le résultat de notre tir. */
        if (strcmp(resultat_tir_client, "HIT") == 0) {
            grille_tirs[ligne][colonne] = 'X';
            printf("Votre tir en %s touche un bateau adverse !\n", case_tiree);
        } else if (strcmp(resultat_tir_client, "MISS") == 0) {
            grille_tirs[ligne][colonne] = 'o';
            printf("Votre tir en %s tombe dans l'eau.\n", case_tiree);
        } else {
            printf("Résultat de tir inconnu : %s\n", resultat_tir_client);
            break;
        }

        /* On applique ensuite le tir du serveur sur notre propre grille. */
        int ligne_serveur, colonne_serveur;
        if (parser_case(case_serveur, &ligne_serveur, &colonne_serveur) != 0) {
            printf("Case envoyée par le serveur invalide : %s\n", case_serveur);
            break;
        }
        const char *resultat = appliquer_tir(grille_bateaux, ligne_serveur, colonne_serveur);
        snprintf(resultat_dernier_tir_serveur, sizeof(resultat_dernier_tir_serveur), "%s", resultat);
        printf("Le serveur tire en %s : %s.\n", case_serveur,
               strcmp(resultat, "HIT") == 0 ? "TOUCHÉ" : "MANQUÉ");
        afficher_deux_grilles(grille_bateaux, grille_tirs);

        /* Si tous nos bateaux sont détruits, le serveur gagne. */
        if (flotte_detruite(grille_bateaux)) {
            printf("Tous vos bateaux ont été détruits : le joueur 2 gagne.\n");
            if (envoyer_ligne(sock, "2wins\n") != 0)
                printf("Impossible d'envoyer le message 2wins.\n");
            break;
        }
    }

fin_client:
    CLOSE_SOCKET(sock);
#ifdef _WIN32
    WSACleanup();
#endif
    return EXIT_SUCCESS;
}