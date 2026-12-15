#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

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

#define BUF_SIZE 64
#define TAILLE 10

// affiche la grille de jeu
static void afficher_grille(char grille[TAILLE][TAILLE]) {
    printf("\n=== GRILLE DE TIR (V0) ===\n");
    printf("    1 2 3 4 5 6 7 8 9 10\n");
    for (int i = 0; i < TAILLE; i++) {
        printf(" %c  ", (char)('A' + i));
        for (int j = 0; j < TAILLE; j++) {
            printf("%c ", grille[i][j]);
        }
        printf("\n");
    }
    printf("==========================\n");
}

// convertit la saisie pour chercher dans le tableau (renvoie 0 si valide, -1 sinon)
static int parser_case(const char *saisie, int *ligne, int *col) {
    if (!saisie || saisie[0] == '\0') return -1;
    char l = (char)toupper((unsigned char)saisie[0]);
    if (l < 'A' || l > 'J') return -1;

    int c = atoi(saisie + 1);
    if (c < 1 || c > 10) return -1;

    *ligne = l - 'A';
    *col = c - 1;
    return 0;
}

int main(int argc, char *argv[]) {
    char ip_dest[16];
    int port_dest;

    // récupère l'IP et le port passé en paramètres
    if (argc >= 3) {
        strncpy(ip_dest, argv[1], sizeof(ip_dest) - 1);
        ip_dest[sizeof(ip_dest) - 1] = '\0';
        port_dest = atoi(argv[2]);
    } else {
        printf("USAGE : %s ip port\n", argv[0]);
        return EXIT_FAILURE;
    }

// initialise winsock pour windows
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        printf("Erreur WSAStartup\n");
        return EXIT_FAILURE;
    }
#endif

    socket_t sock_fd = INVALID_SOCKET;
    struct sockaddr_in srv_addr;
    char buffer[BUF_SIZE];
    char grille_tir[TAILLE][TAILLE];

    // place des points sur toutes les cases de la grille
    for (int i = 0; i < TAILLE; i++) {
        for (int j = 0; j < TAILLE; j++) {
            grille_tir[i][j] = '.';
        }
    }

    // créé le socket réseau (TCP)
    sock_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_fd == INVALID_SOCKET) {
        perror("socket");
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    // configure l'adresse et le port du serveur ciblé
    memset(&srv_addr, 0, sizeof(srv_addr));
    srv_addr.sin_family = AF_INET;
    srv_addr.sin_port = htons((unsigned short)port_dest);
    if (inet_pton(AF_INET, ip_dest, &srv_addr.sin_addr) <= 0) {
        perror("inet_pton");
        CLOSE_SOCKET(sock_fd);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    // connexion au serveur
    if (connect(sock_fd, (struct sockaddr *)&srv_addr, sizeof(srv_addr)) == SOCKET_ERROR) {
        perror("connect");
        CLOSE_SOCKET(sock_fd);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }
    printf("Connexion au serveur %s:%d réussie !\n", ip_dest, port_dest);

    // attend le signal "start" du serveur pour commencer la partie
    memset(buffer, 0, sizeof(buffer));
    int n = recv(sock_fd, buffer, (int)(sizeof(buffer) - 1), 0);
    if (n <= 0) {
        printf("Connexion fermée avant le démarrage.\n");
        CLOSE_SOCKET(sock_fd);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }
    buffer[n] = '\0';
    if (strcmp(buffer, "start") != 0) {
        printf("Message inattendu reçu : %s\n", buffer);
        CLOSE_SOCKET(sock_fd);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    afficher_grille(grille_tir);

    // boucle principale du jeu
    while (1) {
        char choix[BUF_SIZE];
        int l = -1, c = -1;

        // demande une case valide au joueur
        do {
            printf("Choisissez une case (ex: E4) : ");
            if (!fgets(choix, sizeof(choix), stdin)) {
                CLOSE_SOCKET(sock_fd);
#ifdef _WIN32
                WSACleanup();
#endif
                return EXIT_SUCCESS;
            }
            choix[strcspn(choix, "\r\n")] = '\0';
            if (parser_case(choix, &l, &c) != 0) {
                printf("Format invalide. Utilisez une lettre de A à J et un chiffre de 1 à 10.\n");
            }
        } while (parser_case(choix, &l, &c) != 0);

        // marque le tir sur la grille et l'affiche
        grille_tir[l][c] = 'X';
        afficher_grille(grille_tir);

        // envoie la case jouée au serveur
        char case_norm[8];
        snprintf(case_norm, sizeof(case_norm), "%c%d", (char)('A' + l), c + 1);
        if (send(sock_fd, case_norm, (int)strlen(case_norm), 0) == SOCKET_ERROR) {
            perror("send");
            break;
        }

        // attend et affiche le coup joué par le serveur
        memset(buffer, 0, sizeof(buffer));
        n = recv(sock_fd, buffer, (int)(sizeof(buffer) - 1), 0);
        if (n <= 0) {
            printf("Serveur déconnecté.\n");
            break;
        }
        buffer[n] = '\0';
        printf("Le serveur a joué la case : %s\n", buffer);
    }

    // ferme la connexion
    CLOSE_SOCKET(sock_fd);
#ifdef _WIN32
    WSACleanup();
#endif
    return EXIT_SUCCESS;
}