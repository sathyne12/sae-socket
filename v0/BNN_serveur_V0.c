#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

#define PORT 5000
#define BUF_SIZE 64

// génère une case aléatoire valide
static void tirer_case_aleatoire(char *out, size_t size) {
    char ligne = (char)('A' + (rand() % 10));
    int colonne = (rand() % 10) + 1;
    snprintf(out, size, "%c%d", ligne, colonne);
}

int main(void) {
// initialise winsock
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        printf("Erreur WSAStartup\n");
        return EXIT_FAILURE;
    }
#endif

    socket_t server_fd = INVALID_SOCKET, client_fd = INVALID_SOCKET;
    struct sockaddr_in addr;
    socklen_t addr_len = sizeof(addr);
    char buffer[BUF_SIZE];

    // initialise le générateur de nombres aléatoires
    srand((unsigned int)time(NULL));

    // créé le socket d'écoute du serveur (TCP)
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == INVALID_SOCKET) {
        perror("socket");
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    // permet de réutiliser le port immédiatement après la fermeture du serveur
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, sizeof(opt));

    // configure l'adresse locale et le port d'écoute
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(PORT);

    // associe le socket à l'adresse et au port configurés
    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) == SOCKET_ERROR) {
        perror("bind");
        CLOSE_SOCKET(server_fd);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    // met le socket en mode écoute avec une file d'attente de 5 connexions max
    if (listen(server_fd, 5) == SOCKET_ERROR) {
        perror("listen");
        CLOSE_SOCKET(server_fd);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    printf("[Serveur V0] En écoute sur le port %d...\n", PORT);

    // boucle principale du jeu
    while (1) {
        client_fd = accept(server_fd, (struct sockaddr *)&addr, &addr_len);
        if (client_fd == INVALID_SOCKET) {
            perror("accept");
            continue;
        }
        printf("[Serveur V0] Client connecté.\n");

        // envoie le signal "start" au client pour lancer la partie
        const char *start_msg = "start";
        if (send(client_fd, start_msg, (int)strlen(start_msg), 0) == SOCKET_ERROR) {
            perror("send start");
            CLOSE_SOCKET(client_fd);
            continue;
        }

        // boucle de jeu avec le client connecté
        while (1) {
            // reçoit le tir du client
            memset(buffer, 0, sizeof(buffer));
            int n = recv(client_fd, buffer, (int)(sizeof(buffer) - 1), 0);
            if (n <= 0) {
                printf("[Serveur V0] Client déconnecté.\n");
                break;
            }
            buffer[n] = '\0';
            printf("[Serveur V0] Case jouée par le client : %s\n", buffer);

            // tire une case au hasard et la renvoie au client
            char case_srv[BUF_SIZE];
            tirer_case_aleatoire(case_srv, sizeof(case_srv));
            if (send(client_fd, case_srv, (int)strlen(case_srv), 0) == SOCKET_ERROR) {
                perror("send case_srv");
                break;
            }
            printf("[Serveur V0] Case envoyée au client : %s\n", case_srv);
        }

        // femre la connexion avec le client actuel avant d'attendre le suivant
        CLOSE_SOCKET(client_fd);
    }

    // ferme le socket serveur
    CLOSE_SOCKET(server_fd);
#ifdef _WIN32
    WSACleanup();
#endif
    return EXIT_SUCCESS;
}