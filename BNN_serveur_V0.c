#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <winsock2.h>
    #include <ws2tcpip.h>
    typedef SOCKET socket_t;
    #define CLOSE_SOCKET(s) closesocket(s)
#else
    #include <unistd.h>
    #include <arpa/inet.h>
    #include <sys/socket.h>
    typedef int socket_t;
    #define INVALID_SOCKET (-1)
    #define SOCKET_ERROR (-1)
    #define CLOSE_SOCKET(s) close(s)
#endif

#define PORT 8080
#define BUF_SIZE 64

/* Tire une case aléatoire au format "A1".."J10" */
static void tirer_case_aleatoire(char *out, size_t size) {
    char ligne = (char)('A' + (rand() % 10));
    int colonne = (rand() % 10) + 1;
    snprintf(out, size, "%c%d", ligne, colonne);
}

int main(void) {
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

    srand((unsigned int)time(NULL));

    /* 1. Création du socket TCP */
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == INVALID_SOCKET) {
        perror("socket");
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, sizeof(opt));

    /* 2. Association à l'adresse et au port (bind) */
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(PORT);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) == SOCKET_ERROR) {
        perror("bind");
        CLOSE_SOCKET(server_fd);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    /* 3. Mise en écoute (listen) */
    if (listen(server_fd, 5) == SOCKET_ERROR) {
        perror("listen");
        CLOSE_SOCKET(server_fd);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    printf("[Serveur V0] En écoute sur le port %d...\n", PORT);

    /* Un serveur ne quitte jamais et boucle sur les connexions */
    while (1) {
        client_fd = accept(server_fd, (struct sockaddr *)&addr, &addr_len);
        if (client_fd == INVALID_SOCKET) {
            perror("accept");
            continue;
        }
        printf("[Serveur V0] Client connecté.\n");

        /* Envoi du message "start" pour lancer la partie */
        const char *start_msg = "start";
        if (send(client_fd, start_msg, (int)strlen(start_msg), 0) == SOCKET_ERROR) {
            perror("send start");
            CLOSE_SOCKET(client_fd);
            continue;
        }

        /* Boucle de jeu pour la session courante */
        while (1) {
            memset(buffer, 0, sizeof(buffer));
            int n = recv(client_fd, buffer, (int)(sizeof(buffer) - 1), 0);
            if (n <= 0) {
                printf("[Serveur V0] Client déconnecté.\n");
                break;
            }
            buffer[n] = '\0';
            printf("[Serveur V0] Case jouée par le client : %s\n", buffer);

            /* Choix aléatoire d'une case par le serveur et envoi au client */
            char case_srv[BUF_SIZE];
            tirer_case_aleatoire(case_srv, sizeof(case_srv));
            if (send(client_fd, case_srv, (int)strlen(case_srv), 0) == SOCKET_ERROR) {
                perror("send case_srv");
                break;
            }
            printf("[Serveur V0] Case envoyée au client : %s\n", case_srv);
        }

        CLOSE_SOCKET(client_fd);
    }

    CLOSE_SOCKET(server_fd);
#ifdef _WIN32
    WSACleanup();
#endif
    return EXIT_SUCCESS;
}