#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

#define PORT 5000
#define BUF_SIZE 128
#define TAILLE 10
#define NB_BATEAUX 5

static const int longueurs_bateaux[NB_BATEAUX] = {5, 4, 3, 3, 2};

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

static void initialiser_grille(char grille[TAILLE][TAILLE]) {
    for (int i = 0; i < TAILLE; i++)
        for (int j = 0; j < TAILLE; j++)
            grille[i][j] = '.';
}

static int placement_possible(char grille[TAILLE][TAILLE], int ligne,
                              int colonne, int longueur, int horizontal) {
    for (int k = 0; k < longueur; k++) {
        int l = ligne + (horizontal ? 0 : k);
        int c = colonne + (horizontal ? k : 0);
        if (l >= TAILLE || c >= TAILLE || grille[l][c] != '.') return 0;
    }
    return 1;
}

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

static int parser_case(const char *saisie, int *ligne, int *colonne) {
    if (!saisie || !saisie[0]) return -1;
    char l = saisie[0];
    if (l >= 'a' && l <= 'j') l = (char)(l - 'a' + 'A');
    if (l < 'A' || l > 'J') return -1;
    char *fin = NULL;
    long c = strtol(saisie + 1, &fin, 10);
    if (saisie[1] == '\0' || *fin != '\0' || c < 1 || c > 10) return -1;
    *ligne = l - 'A';
    *colonne = (int)c - 1;
    return 0;
}

static const char *appliquer_tir(char grille[TAILLE][TAILLE], int ligne, int colonne) {
    if (grille[ligne][colonne] == 'B') {
        grille[ligne][colonne] = 'X';
        return "HIT";
    }
    if (grille[ligne][colonne] == '.') grille[ligne][colonne] = 'o';
    return "MISS";
}

static int flotte_detruite(char grille[TAILLE][TAILLE]) {
    for (int i = 0; i < TAILLE; i++)
        for (int j = 0; j < TAILLE; j++)
            if (grille[i][j] == 'B') return 0;
    return 1;
}

/* Choisit une case qui n'a pas encore été visée par le serveur. */
static int choisir_tir(char grille_tirs[TAILLE][TAILLE], int *ligne, int *colonne) {
    int disponibles = 0;
    for (int i = 0; i < TAILLE; i++)
        for (int j = 0; j < TAILLE; j++)
            if (grille_tirs[i][j] == '.') disponibles++;
    if (disponibles == 0) return -1;

    int choix = rand() % disponibles;
    for (int i = 0; i < TAILLE; i++) {
        for (int j = 0; j < TAILLE; j++) {
            if (grille_tirs[i][j] == '.') {
                if (choix == 0) {
                    *ligne = i;
                    *colonne = j;
                    return 0;
                }
                choix--;
            }
        }
    }
    return -1;
}

int main(void) {
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        printf("Erreur WSAStartup.\n");
        return EXIT_FAILURE;
    }
#endif

    srand((unsigned int)time(NULL));
    socket_t socket_serveur = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_serveur == INVALID_SOCKET) {
        perror("socket");
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    int option = 1;
    setsockopt(socket_serveur, SOL_SOCKET, SO_REUSEADDR,
               (const char *)&option, (int)sizeof(option));

    struct sockaddr_in adresse;
    memset(&adresse, 0, sizeof(adresse));
    adresse.sin_family = AF_INET;
    adresse.sin_addr.s_addr = htonl(INADDR_ANY);
    adresse.sin_port = htons(PORT);

    if (bind(socket_serveur, (struct sockaddr *)&adresse, sizeof(adresse)) == SOCKET_ERROR) {
        perror("bind");
        CLOSE_SOCKET(socket_serveur);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }
    if (listen(socket_serveur, 5) == SOCKET_ERROR) {
        perror("listen");
        CLOSE_SOCKET(socket_serveur);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    printf("[Serveur V1] En écoute sur le port %d...\n", PORT);

    /* Le serveur reste en attente de nouveaux clients après chaque partie. */
    while (1) {
        struct sockaddr_in adresse_client;
        socket_len_t longueur_adresse = (socket_len_t)sizeof(adresse_client);
        socket_t socket_client = accept(socket_serveur,
                                        (struct sockaddr *)&adresse_client,
                                        &longueur_adresse);
        if (socket_client == INVALID_SOCKET) {
            perror("accept");
            continue;
        }
        printf("\n[Serveur V1] Client connecté : nouvelle partie.\n");

        char grille_bateaux[TAILLE][TAILLE];
        char grille_tirs[TAILLE][TAILLE];
        initialiser_grille(grille_bateaux);
        initialiser_grille(grille_tirs);
        placer_bateaux_aleatoirement(grille_bateaux);
        afficher_deux_grilles(grille_bateaux, grille_tirs);

        if (envoyer_ligne(socket_client, "start\n") != 0) {
            printf("Impossible d'envoyer start.\n");
            CLOSE_SOCKET(socket_client);
            continue;
        }

        char message[BUF_SIZE];
        int partie_terminee = 0;
        int tir_serveur_en_attente = 0;
        int derniere_ligne_serveur = -1;
        int derniere_colonne_serveur = -1;

        while (!partie_terminee) {
            if (recevoir_ligne(socket_client, message, sizeof(message)) != 0) {
                printf("[Serveur V1] Client déconnecté.\n");
                break;
            }

            if (strcmp(message, "2wins") == 0) {
                printf("[Serveur V1] Le joueur 2 gagne : tous les bateaux du client sont détruits.\n");
                partie_terminee = 1;
                break;
            }

            /* Chaque tir client contient le résultat du précédent tir serveur. */
            char case_client[8], resultat_serveur[8];
            if (sscanf(message, "SHOT|%7[^|]|%7s", case_client, resultat_serveur) != 2) {
                printf("[Serveur V1] Message client invalide : %s\n", message);
                break;
            }

            if (tir_serveur_en_attente) {
                if (strcmp(resultat_serveur, "HIT") == 0)
                    grille_tirs[derniere_ligne_serveur][derniere_colonne_serveur] = 'X';
                else if (strcmp(resultat_serveur, "MISS") == 0)
                    grille_tirs[derniere_ligne_serveur][derniere_colonne_serveur] = 'o';
                else {
                    printf("[Serveur V1] Résultat du tir serveur invalide : %s\n", resultat_serveur);
                    break;
                }
                tir_serveur_en_attente = 0;
            } else if (strcmp(resultat_serveur, "NONE") != 0) {
                printf("[Serveur V1] Résultat initial inattendu : %s\n", resultat_serveur);
                break;
            }

            int ligne_client, colonne_client;
            if (parser_case(case_client, &ligne_client, &colonne_client) != 0) {
                printf("[Serveur V1] Case client invalide : %s\n", case_client);
                break;
            }
            if (grille_bateaux[ligne_client][colonne_client] == 'X' ||
                grille_bateaux[ligne_client][colonne_client] == 'o') {
                printf("[Serveur V1] Le client a rejoué une case déjà visée.\n");
                break;
            }

            const char *resultat_tir_client = appliquer_tir(grille_bateaux,
                                                             ligne_client,
                                                             colonne_client);
            printf("[Serveur V1] Le client tire en %s : %s.\n", case_client,
                   strcmp(resultat_tir_client, "HIT") == 0 ? "TOUCHÉ" : "MANQUÉ");
            afficher_deux_grilles(grille_bateaux, grille_tirs);

            /* Le joueur 1 a détruit toute la flotte du serveur. */
            if (flotte_detruite(grille_bateaux)) {
                printf("[Serveur V1] Le joueur 1 gagne.\n");
                envoyer_ligne(socket_client, "1wins\n");
                partie_terminee = 1;
                break;
            }

            /* Le serveur choisit une case non encore jouée chez le client. */
            int ligne_serveur, colonne_serveur;
            if (choisir_tir(grille_tirs, &ligne_serveur, &colonne_serveur) != 0) {
                printf("[Serveur V1] Toutes les cases ont déjà été jouées.\n");
                break;
            }
            char case_serveur[16];
            snprintf(case_serveur, sizeof(case_serveur), "%c%d",
                     'A' + ligne_serveur, colonne_serveur + 1);

            /* Le résultat du tir client et le tir serveur sont envoyés ensemble. */
            char reponse[BUF_SIZE];
            snprintf(reponse, sizeof(reponse), "CONTINUE|%s|%s\n",
                     case_serveur, resultat_tir_client);
            if (envoyer_ligne(socket_client, reponse) != 0) {
                printf("[Serveur V1] Erreur d'envoi au client.\n");
                break;
            }

            derniere_ligne_serveur = ligne_serveur;
            derniere_colonne_serveur = colonne_serveur;
            tir_serveur_en_attente = 1;
            printf("[Serveur V1] Tir envoyé au client : %s.\n", case_serveur);
        }

        CLOSE_SOCKET(socket_client);
        printf("[Serveur V1] Connexion client fermée. En attente d'un autre client...\n");
    }

    CLOSE_SOCKET(socket_serveur);
#ifdef _WIN32
    WSACleanup();
#endif
    return EXIT_SUCCESS;
}