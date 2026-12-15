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
    typedef int socket_t;
    typedef socklen_t socket_len_t;
    #define INVALID_SOCKET (-1)
    #define SOCKET_ERROR (-1)
    #define CLOSE_SOCKET(s) close(s)
#endif

#define PORT 5000
#define BUF_SIZE 128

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

int main(void) {
// initialise winsock
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        printf("Erreur WSAStartup.\n");
        return EXIT_FAILURE;
    }
#endif

    // crée le socket d'écoute du serveur (TCP)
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

    // met le socket en mode écoute avec une file d'attente de 5 connexions maximales
    if (listen(socket_serveur, 5) == SOCKET_ERROR) {
        perror("listen");
        CLOSE_SOCKET(socket_serveur);
#ifdef _WIN32
        WSACleanup();
#endif
        return EXIT_FAILURE;
    }

    printf("[Serveur V2 - Arbitre] En écoute sur le port %d...\n", PORT);

    // boucle principale du serveur qui attend les parties en continu
    while (1) {
        struct sockaddr_in addr_client;
        socket_len_t len_client = (socket_len_t)sizeof(addr_client);

        // accepte le client 1 et lui attribue le rôle J1
        socket_t socket_j1 = accept(socket_serveur,
                                    (struct sockaddr *)&addr_client,
                                    &len_client);
        if (socket_j1 == INVALID_SOCKET) {
            perror("accept J1");
            continue;
        }
        printf("\n[Serveur V2] Client 1 connecté. Attribution du rôle J1.\n");
        if (envoyer_ligne(socket_j1, "J1\n") != 0) {
            printf("[Serveur V2] Erreur d'envoi J1.\n");
            CLOSE_SOCKET(socket_j1);
            continue;
        }

        // accepte le client 2 et lui attribue le rôle J2
        len_client = (socket_len_t)sizeof(addr_client);
        socket_t socket_j2 = accept(socket_serveur,
                                    (struct sockaddr *)&addr_client,
                                    &len_client);
        if (socket_j2 == INVALID_SOCKET) {
            perror("accept J2");
            CLOSE_SOCKET(socket_j1);
            continue;
        }
        printf("[Serveur V2] Client 2 connecté. Attribution du rôle J2.\n");
        if (envoyer_ligne(socket_j2, "J2\n") != 0) {
            printf("[Serveur V2] Erreur d'envoi J2.\n");
            CLOSE_SOCKET(socket_j1);
            CLOSE_SOCKET(socket_j2);
            continue;
        }

       // envoie le signal "start" aux deux joueurs pour lancer la partie
        if (envoyer_ligne(socket_j1, "start\n") != 0 ||
            envoyer_ligne(socket_j2, "start\n") != 0) {
            printf("[Serveur V2] Impossible d'envoyer start aux deux joueurs.\n");
            CLOSE_SOCKET(socket_j1);
            CLOSE_SOCKET(socket_j2);
            continue;
        }
        printf("[Serveur V2] Signal 'start' envoyé aux deux joueurs. La partie commence !\n");

        char message[BUF_SIZE];
        char relais[BUF_SIZE + 8];

       // boucle d'arbitrage de la partie entre J1 et J2
        while (1) {
            // reçoit le message du client 1 et vérifie s'il est toujours connecté
            if (recevoir_ligne(socket_j1, message, sizeof(message)) != 0) {
                printf("[Serveur V2] Client 1 déconnecté. Fin de la partie.\n");
                break;
            }

            // vérifie si le client 1 annonce la victoire du joueur 2 
            if (strcmp(message, "2wins") == 0) {
                envoyer_ligne(socket_j2, "2wins\n");
                printf("[Serveur V2] Joueur 2 gagne !\n");
                break;
            }

            // relaie le coup du joueur 1 vers le joueur 2
            printf("[Serveur V2] J1 -> J2 : %s\n", message);
            snprintf(relais, sizeof(relais), "%s\n", message);
            if (envoyer_ligne(socket_j2, relais) != 0) {
                printf("[Serveur V2] Client 2 déconnecté lors du relais. Fin de la partie.\n");
                break;
            }

            // reçoit le message du client 2 et vérifie s'il est toujours connecté
            if (recevoir_ligne(socket_j2, message, sizeof(message)) != 0) {
                printf("[Serveur V2] Client 2 déconnecté. Fin de la partie.\n");
                break;
            }

           // vérifie si le client 2 annonce la victoire du joueur 1
            if (strcmp(message, "1wins") == 0) {
                envoyer_ligne(socket_j1, "1wins\n");
                printf("[Serveur V2] Joueur 1 gagne !\n");
                break;
            }

            // relaie le coup du joueur 2 vers le joueur 1
            printf("[Serveur V2] J2 -> J1 : %s\n", message);
            snprintf(relais, sizeof(relais), "%s\n", message);
            if (envoyer_ligne(socket_j1, relais) != 0) {
                printf("[Serveur V2] Client 1 déconnecté lors du relais. Fin de la partie.\n");
                break;
            }
        }

        // ferme les sockets des deux joueurs avant d'attendre une nouvelle partie
        CLOSE_SOCKET(socket_j1);
        CLOSE_SOCKET(socket_j2);
        printf("[Serveur V2] Sockets clients fermés. En attente de nouveaux joueurs...\n");
    }

    // ferme le socket serveur
    CLOSE_SOCKET(socket_serveur);
#ifdef _WIN32
    WSACleanup();
#endif
    return EXIT_SUCCESS;
}