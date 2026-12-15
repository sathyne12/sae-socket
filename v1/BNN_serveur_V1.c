#include <stdio.h>   // Inclut les fonctions d'entrée/sortie (printf, perror)
#include <stdlib.h>  // Inclut les fonctions standard (strtol, rand, srand, EXIT_FAILURE, EXIT_SUCCESS)
#include <string.h>  // Inclut les fonctions sur les chaînes et la mémoire (strlen, strcmp, memset)
#include <time.h>    // Inclut la fonction time() pour initialiser l'aléatoire

// sous windows
#ifdef _WIN32                                // Teste si le programme est compilé sous Windows
    #define WIN32_LEAN_AND_MEAN              // Exclut les API Windows secondaires pour accélérer la compilation
    #include <winsock2.h>                    // Inclut la bibliothèque principale des sockets Windows
    #include <ws2tcpip.h>                    // Inclut les fonctions TCP/IP modernes sous Windows
    typedef SOCKET socket_t;                 // Définit socket_t comme un alias de SOCKET sous Windows
    typedef int socket_len_t;                // Définit socket_len_t comme un alias de int sous Windows
    #define CLOSE_SOCKET(s) closesocket(s)   // Associe CLOSE_SOCKET(s) à closesocket(s) sous Windows
// sous linux
#else                                        // Sinon (compilation sous Linux ou macOS)
    #include <unistd.h>                      // Inclut la fonction close() pour fermer un descripteur
    #include <arpa/inet.h>                   // Inclut htons() et htonl() pour les adresses et ports
    #include <sys/socket.h>                  // Inclut socket(), bind(), listen(), accept(), send(), recv()
    typedef int socket_t;                    // Définit socket_t comme un alias de int sous Linux
    typedef socklen_t socket_len_t;          // Définit socket_len_t comme un alias de socklen_t sous Linux
    #define INVALID_SOCKET (-1)              // Définit la valeur d'erreur de socket pour harmoniser avec Windows
    #define SOCKET_ERROR (-1)                // Définit la valeur d'erreur réseau pour harmoniser avec Windows
    #define CLOSE_SOCKET(s) close(s)         // Associe CLOSE_SOCKET(s) à close(s) sous Linux
#endif                                       // Fin de la sélection Windows / Linux

#define PORT 5000        // Définit le port TCP d'écoute du serveur (5000)
#define BUF_SIZE 128     // Définit la taille maximale des tampons de messages réseau
#define TAILLE 10        // Définit la dimension de la grille (10x10)
#define NB_BATEAUX 5     // Définit le nombre total de bateaux par flotte

// longueurs des 5 bateaux de bases
static const int longueurs_bateaux[NB_BATEAUX] = {5, 4, 3, 3, 2}; // Stocke la longueur de chacun des 5 bateaux

// envoie tout le message sur le socket
static int envoyer_ligne(socket_t sock, const char *message) { // Fonction d'envoi intégral d'un message sur sock
    size_t longueur = strlen(message);                         // Calcule la longueur en octets du message à envoyer
    size_t envoyes = 0;                                        // Initialise le compteur d'octets déjà transmis
    while (envoyes < longueur) {                               // Boucle tant qu'il reste des octets à envoyer
        int n = send(sock, message + envoyes, (int)(longueur - envoyes), 0); // Envoie la portion restante du message
        if (n <= 0) {                                          // Vérifie si send() échoue ou si le client est déconnecté
            return -1;                                         // Retourne -1 pour signaler l'échec
        }                                                      // Fin du test d'erreur
        envoyes += (size_t)n;                                  // Ajoute les n octets envoyés au compteur
    }                                                          // Fin de la boucle d'envoi
    return 0;                                                  // Retourne 0 : message entièrement envoyé
}                                                              // Fin de la fonction envoyer_ligne

// lit un message caractère par caractère jusqu'à un retour à la ligne
static int recevoir_ligne(socket_t sock, char *buffer, size_t taille) { // Lit une ligne complète terminée par '\n'
    size_t i = 0;                                              // Initialise l'indice d'écriture dans buffer
    while (i + 1 < taille) {                                   // Boucle tant qu'il reste de la place (en gardant 1 octet pour '\0')
        char caractere;                                        // Variable recevant l'octet lu
        int n = recv(sock, &caractere, 1, 0);                  // Lit 1 octet depuis le socket client
        if (n <= 0) {                                          // Vérifie si le client a coupé la connexion ou en cas d'erreur
            return -1;                                         // Retourne -1 pour signaler la déconnexion
        }                                                      // Fin du test d'erreur
        if (caractere == '\n') {                               // Vérifie si la fin de ligne est atteinte
            break;                                             // Sort de la boucle de lecture
        }                                                      // Fin du test '\n'
        if (caractere != '\r') {                               // Ignore le caractère '\r' éventuel
            buffer[i++] = caractere;                           // Stocke le caractère dans buffer et incrémente i
        }                                                      // Fin du test '\r'
    }                                                          // Fin de la boucle de lecture
    buffer[i] = '\0';                                          // Termine la chaîne C par le caractère nul
    return 0;                                                  // Retourne 0 : réception réussie
}                                                              // Fin de la fonction recevoir_ligne

// remplit la grille avec des points pour représenter l'eau
static void initialiser_grille(char grille[TAILLE][TAILLE]) { // Initialise toutes les cases d'une grille à '.'
    int i, j;                                                  // Déclare les indices i (ligne) et j (colonne)
    for (i = 0; i < TAILLE; i++) {                             // Parcourt les 10 lignes
        for (j = 0; j < TAILLE; j++) {                         // Parcourt les 10 colonnes
            grille[i][j] = '.';                                // Affecte '.' (eau) à la case [i][j]
        }                                                      // Fin de la boucle colonnes
    }                                                          // Fin de la boucle lignes
}                                                              // Fin de la fonction initialiser_grille

// vérifie que le bateau soit à un emplacement possible
static int placement_possible(char grille[TAILLE][TAILLE], int ligne, // Début de la signature de placement_possible
                              int colonne, int longueur, int horizontal) { // Paramètres : grille, position, longueur, orientation
    int k;                                                     // Déclare l'indice de progression k le long du bateau
    for (k = 0; k < longueur; k++) {                           // Parcourt chacune des cases du bateau
        int l = ligne + (horizontal ? 0 : k);                  // Calcule la ligne de la k-ième case
        int c = colonne + (horizontal ? k : 0);                // Calcule la colonne de la k-ième case
        if (l >= TAILLE || c >= TAILLE || grille[l][c] != '.') { // Vérifie si hors limites ou si la case est déjà occupée
            return 0;                                          // Retourne 0 : emplacement invalide
        }                                                      // Fin du test de validité
    }                                                          // Fin de la boucle sur le bateau
    return 1;                                                  // Retourne 1 : emplacement valide
}                                                              // Fin de la fonction placement_possible

// place les 5 bateaux aléatoirement sur la grille
static void placer_bateaux_aleatoirement(char grille[TAILLE][TAILLE]) { // Place aléatoirement les 5 bateaux sur grille
    int b, k;                                                  // Déclare b (numéro du bateau) et k (indice de case)
    for (b = 0; b < NB_BATEAUX; b++) {                         // Boucle sur les 5 bateaux
        int longueur = longueurs_bateaux[b];                   // Récupère la longueur du bateau courant
        int place = 0;                                         // Drapeau indiquant si le bateau est placé (0 = non)
        while (!place) {                                       // Boucle tant qu'une position valide n'est pas trouvée
            int horizontal = rand() % 2;                       // Tire l'orientation au hasard (0 = vertical, 1 = horizontal)
            int ligne = rand() % TAILLE;                       // Tire une ligne au hasard (0..9)
            int colonne = rand() % TAILLE;                     // Tire une colonne au hasard (0..9)
            if (placement_possible(grille, ligne, colonne, longueur, horizontal)) { // Vérifie si le placement est autorisé
                for (k = 0; k < longueur; k++) {               // Parcourt chaque case du bateau
                    int l = ligne + (horizontal ? 0 : k);      // Calcule la ligne de la k-ième case
                    int c = colonne + (horizontal ? k : 0);    // Calcule la colonne de la k-ième case
                    grille[l][c] = 'B';                        // Inscrit 'B' dans la case de la grille
                }                                              // Fin de la boucle d'inscription
                place = 1;                                     // Marque le bateau comme placé pour sortir du while
            }                                                  // Fin du if (placement_possible)
        }                                                      // Fin de la boucle while (!place)
    }                                                          // Fin de la boucle sur les bateaux
}                                                              // Fin de la fonction placer_bateaux_aleatoirement

// affiche une grille avec les lettres et chiffres
static void afficher_grille(const char *titre, char grille[TAILLE][TAILLE]) { // Affiche une grille dans la console serveur
    int i, j;                                                  // Déclare les indices i (ligne) et j (colonne)
    printf("\n=== %s ===\n", titre);                          // Affiche le titre de la grille
    printf("    1 2 3 4 5 6 7 8 9 10\n");                      // Affiche les numéros de colonnes
    for (i = 0; i < TAILLE; i++) {                             // Parcourt les 10 lignes
        printf(" %c  ", (char)('A' + i));                      // Affiche la lettre de la ligne ('A'..'J')
        for (j = 0; j < TAILLE; j++) {                         // Parcourt les 10 colonnes
            printf("%c ", grille[i][j]);                       // Affiche le caractère de la case [i][j]
        }                                                      // Fin de la boucle colonnes
        printf("\n");                                          // Retour à la ligne en fin de rangée
    }                                                          // Fin de la boucle lignes
    printf("==============================\n");                // Affiche la bordure inférieure
}                                                              // Fin de la fonction afficher_grille

// affiche la grille des bateaux puis la grille des tirs
static void afficher_deux_grilles(char bateaux[TAILLE][TAILLE], // Début de la signature d'affichage des deux grilles
                                  char tirs[TAILLE][TAILLE]) { // Paramètre : grille des tirs du serveur
    afficher_grille("MA GRILLE DE BATEAUX (B = bateau, X = touche, o = manque)", bateaux); // Affiche les bateaux du serveur
    afficher_grille("MA GRILLE DE TIRS (X = touche, o = manque)", tirs); // Affiche les tirs du serveur
}                                                              // Fin de la fonction afficher_deux_grilles

// convertit la saisie en indices de tableau
static int parser_case(const char *saisie, int *ligne, int *colonne) { // Convertit une case texte (ex: "C5") en indices 0..9
    if (!saisie || !saisie[0]) {                               // Vérifie si saisie est NULL ou vide
        return -1;                                             // Retourne -1 : format invalide
    }                                                          // Fin du test chaîne vide
    char l = saisie[0];                                        // Récupère le premier caractère (lettre de ligne)
    if (l >= 'a' && l <= 'j') {                                // Vérifie si la lettre est en minuscule ('a'..'j')
        l = (char)(l - 'a' + 'A');                             // Convertit manuellement la minuscule en majuscule ('A'..'J')
    }                                                          // Fin de la conversion en majuscule
    if (l < 'A' || l > 'J') {                                  // Vérifie que la lettre est dans l'intervalle 'A'..'J'
        return -1;                                             // Retourne -1 : ligne hors grille
    }                                                          // Fin du test de lettre
    char *fin = NULL;                                          // Pointeur pour vérifier la fin de conversion de strtol
    long c = strtol(saisie + 1, &fin, 10);                     // Convertit le numéro de colonne après la lettre en entier
    if (saisie[1] == '\0' || *fin != '\0' || c < 1 || c > 10) { // Vérifie que le numéro est strictement entre 1 et 10
        return -1;                                             // Retourne -1 : colonne invalide
    }                                                          // Fin du test de colonne
    *ligne = l - 'A';                                          // Stocke l'indice de ligne (0..9) dans *ligne
    *colonne = (int)c - 1;                                     // Stocke l'indice de colonne (0..9) dans *colonne
    return 0;                                                  // Retourne 0 : conversion réussie
}                                                              // Fin de la fonction parser_case

// met à jour la grille de bateaux après un tir adverse et renvoie "HIT" ou "MISS"
static const char *appliquer_tir(char grille[TAILLE][TAILLE], int ligne, int colonne) { // Applique un tir sur grille[ligne][colonne]
    if (grille[ligne][colonne] == 'B') {                       // Vérifie si un bateau ('B') occupe la case ciblée
        grille[ligne][colonne] = 'X';                          // Marque la case comme touchée ('X')
        return "HIT";                                          // Retourne "HIT"
    }                                                          // Fin du test de touche
    if (grille[ligne][colonne] == '.') {                       // Vérifie si la case ciblée était de l'eau ('.')
        grille[ligne][colonne] = 'o';                          // Marque la case comme manquée ('o')
    }                                                          // Fin du test d'eau
    return "MISS";                                             // Retourne "MISS"
}                                                              // Fin de la fonction appliquer_tir

// renvoie 1 si tous les bateaux sont coulés, 0 sinon
static int flotte_detruite(char grille[TAILLE][TAILLE]) {      // Teste si tous les bateaux d'une grille sont touchés
    int i, j;                                                  // Déclare les indices i (ligne) et j (colonne)
    for (i = 0; i < TAILLE; i++) {                             // Parcourt les 10 lignes
        for (j = 0; j < TAILLE; j++) {                         // Parcourt les 10 colonnes
            if (grille[i][j] == 'B') {                         // Vérifie s'il reste un morceau de bateau intact ('B')
                return 0;                                      // Retourne 0 : la flotte n'est pas encore détruite
            }                                                  // Fin du test sur la case
        }                                                      // Fin de la boucle colonnes
    }                                                          // Fin de la boucle lignes
    return 1;                                                  // Retourne 1 : plus aucun 'B', toute la flotte est détruite
}                                                              // Fin de la fonction flotte_detruite

// choisit aléatoirement une case pas encore visée dans la grille des tirs
// [EXTENSION] : Améliorer cette fonction avec une IA "chasse/ciblage" autour des cases 'X' déjà touchées
static int choisir_tir(char grille_tirs[TAILLE][TAILLE], int *ligne, int *colonne) { // Sélectionne une case vierge ('.') au hasard
    int disponibles = 0;                                       // Compteur du nombre de cases encore non visées ('.')
    int i, j;                                                  // Déclare les indices i (ligne) et j (colonne)
    for (i = 0; i < TAILLE; i++) {                             // Parcourt toutes les lignes pour compter les cases libres
        for (j = 0; j < TAILLE; j++) {                         // Parcourt toutes les colonnes
            if (grille_tirs[i][j] == '.') {                    // Vérifie si la case n'a jamais été ciblée
                disponibles++;                                 // Incrémente le compteur de cases disponibles
            }                                                  // Fin du test de case vierge
        }                                                      // Fin de la boucle colonnes
    }                                                          // Fin de la boucle lignes
    if (disponibles == 0) {                                    // Vérifie s'il ne reste plus aucune case disponible
        return -1;                                             // Retourne -1 : impossible de choisir un tir
    }                                                          // Fin du test disponibles == 0

    int choix = rand() % disponibles;                          // Tire un numéro aléatoire entre 0 et disponibles - 1
    for (i = 0; i < TAILLE; i++) {                             // Parcourt à nouveau les lignes pour retrouver la case tirée au sort
        for (j = 0; j < TAILLE; j++) {                         // Parcourt les colonnes
            if (grille_tirs[i][j] == '.') {                    // Ne compte que les cases encore vierges ('.')
                if (choix == 0) {                              // Vérifie si on a atteint la case correspondant au tirage
                    *ligne = i;                                // Stocke l'indice de ligne dans *ligne
                    *colonne = j;                              // Stocke l'indice de colonne dans *colonne
                    return 0;                                  // Retourne 0 : tir choisi avec succès
                }                                              // Fin du test choix == 0
                choix--;                                       // Décrémente choix jusqu'à atteindre 0
            }                                                  // Fin du test case vierge
        }                                                      // Fin de la boucle colonnes
    }                                                          // Fin de la boucle lignes
    return -1;                                                 // Sécurité : retourne -1 si aucune case n'a été retournée
}                                                              // Fin de la fonction choisir_tir

int main(void) {                                               // Point d'entrée principal du programme serveur
// initialise winsock
#ifdef _WIN32                                                  // Bloc exécuté uniquement sous Windows
    WSADATA wsa;                                               // Structure d'initialisation de Winsock
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {               // Initialise Winsock version 2.2
        printf("Erreur WSAStartup.\n");                        // Affiche un message d'erreur si l'initialisation échoue
        return EXIT_FAILURE;                                   // Quitte le serveur avec un code d'erreur
    }                                                          // Fin du test WSAStartup
#endif                                                         // Fin du bloc Windows

    // initialise le générateur de nombres aléatoires
    srand((unsigned int)time(NULL));                           // Initialise la graine aléatoire avec l'horloge système

    // créé le socket d'écoute du serveur (TCP)
    socket_t socket_serveur = socket(AF_INET, SOCK_STREAM, 0); // Crée le socket IPv4 TCP principal du serveur
    if (socket_serveur == INVALID_SOCKET) {                    // Vérifie si la création du socket a échoué
        perror("socket");                                      // Affiche l'erreur système
#ifdef _WIN32                                                  // Si sous Windows
        WSACleanup();                                          // Libère Winsock
#endif                                                         // Fin du bloc Windows
        return EXIT_FAILURE;                                   // Quitte le serveur avec un code d'erreur
    }                                                          // Fin du test socket_serveur

    // permet de réutiliser le port immédiatement après la fermeture du serveur
    int option = 1;                                            // Active l'option booléenne à 1
    setsockopt(socket_serveur, SOL_SOCKET, SO_REUSEADDR,       // Configure l'option SO_REUSEADDR sur socket_serveur
               (const char *)&option, (int)sizeof(option));    // Passe la valeur 1 et sa taille en octets

    // configure l'adresse locale et le port d'écoute
    struct sockaddr_in adresse;                                // Déclare la structure d'adresse réseau du serveur
    memset(&adresse, 0, sizeof(adresse));                      // Met toute la structure adresse à zéro
    adresse.sin_family = AF_INET;                              // Définit la famille d'adresses sur IPv4
    adresse.sin_addr.s_addr = htonl(INADDR_ANY);               // Accepte les connexions sur toutes les interfaces réseau locales
    adresse.sin_port = htons(PORT);                            // Définit le port d'écoute (5000) au format réseau

    // associe le socket à l'adresse et au port configurés
    if (bind(socket_serveur, (struct sockaddr *)&adresse, sizeof(adresse)) == SOCKET_ERROR) { // Attache le socket au port 5000
        perror("bind");                                        // Affiche l'erreur si le port est déjà occupé ou interdit
        CLOSE_SOCKET(socket_serveur);                          // Ferme le socket d'écoute
#ifdef _WIN32                                                  // Si sous Windows
        WSACleanup();                                          // Nettoie Winsock
#endif                                                         // Fin du bloc Windows
        return EXIT_FAILURE;                                   // Quitte le serveur en erreur
    }                                                          // Fin du test bind()

    // met le socket en mode écoute avec une file d'attente avec 5 connexions maximales
    if (listen(socket_serveur, 5) == SOCKET_ERROR) {           // Passe socket_serveur en mode passif (écoute de clients)
        perror("listen");                                      // Affiche l'erreur système en cas d'échec
        CLOSE_SOCKET(socket_serveur);                          // Ferme le socket d'écoute
#ifdef _WIN32                                                  // Si sous Windows
        WSACleanup();                                          // Nettoie Winsock
#endif                                                         // Fin du bloc Windows
        return EXIT_FAILURE;                                   // Quitte le serveur en erreur
    }                                                          // Fin du test listen()

    printf("[Serveur V1] En écoute sur le port %d...\n", PORT); // Indique dans la console que le serveur est prêt

    // boucle principale du serveur qui attend les clients en continu
    // [EXTENSION] : Utiliser fork() (Linux) ou des threads pour gérer plusieurs clients en parallèle,
    // ou accepter 2 clients (Joueur 1 et Joueur 2) pour un mode Joueur contre Joueur
    while (1) {                                                // Boucle infinie permettant d'enchaîner les parties successives
        struct sockaddr_in adresse_client;                     // Structure qui recevra l'adresse IP/port du client connecté
        socket_len_t longueur_adresse = (socket_len_t)sizeof(adresse_client); // Initialise la taille de la structure client
        socket_t socket_client = accept(socket_serveur,        // Attend (bloquant) la connexion d'un client
                                        (struct sockaddr *)&adresse_client, // Remplit l'adresse du client
                                        &longueur_adresse);    // Met à jour la taille de l'adresse
        if (socket_client == INVALID_SOCKET) {                 // Vérifie si accept() a échoué
            perror("accept");                                  // Affiche l'erreur système
            continue;                                          // Passe à l'itération suivante pour attendre un autre client
        }                                                      // Fin du test socket_client
        printf("\n[Serveur V1] Client connecté : nouvelle partie.\n"); // Annonce l'arrivée d'un joueur

        // initialise les 2 grilles et place les bateaux du serveur aléatoirement
        char grille_bateaux[TAILLE][TAILLE];                   // Déclare la grille des bateaux du serveur (Joueur 2)
        char grille_tirs[TAILLE][TAILLE];                      // Déclare la grille des tirs du serveur sur le client
        initialiser_grille(grille_bateaux);                    // Remplit grille_bateaux avec '.'
        initialiser_grille(grille_tirs);                       // Remplit grille_tirs avec '.'
        placer_bateaux_aleatoirement(grille_bateaux);          // Place les 5 bateaux du serveur aléatoirement
        afficher_deux_grilles(grille_bateaux, grille_tirs);    // Affiche les grilles initiales dans la console serveur

        // envoie le signal "start" au client pour lancer la partie
        if (envoyer_ligne(socket_client, "start\n") != 0) {    // Envoie "start\n" au client pour démarrer le tour 1
            printf("Impossible d'envoyer start.\n");           // Affiche une erreur si l'envoi échoue
            CLOSE_SOCKET(socket_client);                       // Ferme la connexion avec ce client
            continue;                                          // Retourne attendre un nouveau client
        }                                                      // Fin de l'envoi de "start"

        char message[BUF_SIZE];                                // Tampon recevant les messages du client
        int partie_terminee = 0;                               // Drapeau indiquant si la partie en cours est finie (0 = en cours)
        int tir_serveur_en_attente = 0;                        // Drapeau : 1 si le serveur attend le résultat de son tir précédent
        int derniere_ligne_serveur = -1;                       // Mémorise la ligne du dernier tir envoyé par le serveur
        int derniere_colonne_serveur = -1;                     // Mémorise la colonne du dernier tir envoyé par le serveur

        // boucle de jeu avec le client connecté
        while (!partie_terminee) {                             // Boucle des tours tant que la partie n'est pas terminée
            // reçoit le message du client et vérifie s'il est toujours connecté
            if (recevoir_ligne(socket_client, message, sizeof(message)) != 0) { // Lit le message du client
                printf("[Serveur V1] Client déconnecté.\n");   // Informe si le client a fermé la connexion
                break;                                         // Sort de la boucle de partie
            }                                                  // Fin du test de réception

            // vérifie si le client annonce la victoire du joueur 2
            if (strcmp(message, "2wins") == 0) {               // Teste si le client confirme que tous ses bateaux sont coulés
                printf("[Serveur V1] Le joueur 2 gagne : tous les bateaux du client sont détruits.\n"); // Affiche la victoire serveur
                partie_terminee = 1;                           // Passe le drapeau de fin de partie à 1
                break;                                         // Sort de la boucle de partie
            }                                                  // Fin du test "2wins"

            // découpe le message
            char case_client[8];                               // Tampon pour la case visée par le client (ex: "E4")
            char resultat_serveur[8];                          // Tampon pour le résultat ("HIT", "MISS" ou "NONE") du tir serveur précédent
            if (sscanf(message, "continue %7s %7s", case_client, resultat_serveur) != 2) { // Extrait les 2 champs du message
                printf("[Serveur V1] Message client invalide : %s\n", message); // Signale un format incorrect
                break;                                         // Sort de la boucle de partie
            }                                                  // Fin du découpage sscanf

            // met à jour la grille des tirs du serveur avec le retour du client
            if (tir_serveur_en_attente) {                      // Si le serveur avait effectué un tir au tour précédent
                if (strcmp(resultat_serveur, "HIT") == 0) {    // Si le client indique que le tir serveur a touché
                    grille_tirs[derniere_ligne_serveur][derniere_colonne_serveur] = 'X'; // Marque 'X' sur grille_tirs
                } else if (strcmp(resultat_serveur, "MISS") == 0) { // Si le client indique que le tir serveur a manqué
                    grille_tirs[derniere_ligne_serveur][derniere_colonne_serveur] = 'o'; // Marque 'o' sur grille_tirs
                } else {                                       // Si le résultat reçu n'est ni "HIT" ni "MISS"
                    printf("[Serveur V1] Résultat du tir serveur invalide : %s\n", resultat_serveur); // Signale l'anomalie
                    break;                                     // Sort de la boucle de partie
                }                                              // Fin de la mise à jour de grille_tirs
                tir_serveur_en_attente = 0;                    // Réinitialise l'attente de résultat à 0
            } else if (strcmp(resultat_serveur, "NONE") != 0) { // Au tour 1 (aucun tir en attente), vérifie que le client envoie "NONE"
                printf("[Serveur V1] Résultat initial inattendu : %s\n", resultat_serveur); // Signale une incohérence au tour 1
                break;                                         // Sort de la boucle de partie
            }                                                  // Fin du traitement du résultat du tir précédent

            // vérifie la validité de la case jouée par le client
            int ligne_client, colonne_client;                  // Déclare les indices de la case ciblée par le client
            if (parser_case(case_client, &ligne_client, &colonne_client) != 0) { // Convertit la case client en indices 0..9
                printf("[Serveur V1] Case client invalide : %s\n", case_client); // Signale une coordonnée invalide
                break;                                         // Sort de la boucle de partie
            }                                                  // Fin de la validation syntaxique de la case
            if (grille_bateaux[ligne_client][colonne_client] == 'X' || // Vérifie si la case a déjà été touchée ('X')
                grille_bateaux[ligne_client][colonne_client] == 'o') { // Ou déjà manquée ('o') auparavant
                printf("[Serveur V1] Le client a rejoué une case déjà visée.\n"); // Signale un doublon interdit
                break;                                         // Sort de la boucle de partie
            }                                                  // Fin de la vérification anti-doublon

            // applique le tir du client sur la grille des bateaux et affiche les 2 grilles
            const char *resultat_tir_client = appliquer_tir(grille_bateaux, // Appelle appliquer_tir sur grille_bateaux
                                                             ligne_client,   // Passe la ligne attaquée par le client
                                                             colonne_client); // Passe la colonne attaquée par le client
            printf("[Serveur V1] Le client tire en %s : %s.\n", case_client, // Affiche la case visée par le client
                   strcmp(resultat_tir_client, "HIT") == 0 ? "TOUCHÉ" : "MANQUÉ"); // Affiche "TOUCHÉ" ou "MANQUÉ"
            afficher_deux_grilles(grille_bateaux, grille_tirs); // Réaffiche les deux grilles du serveur

            // vérifie si tous les bateaux du serveur sont coulés
            if (flotte_detruite(grille_bateaux)) {             // Teste si le client vient de couler le dernier bateau serveur
                printf("[Serveur V1] Le joueur 1 gagne.\n");   // Affiche la victoire du client (Joueur 1)
                envoyer_ligne(socket_client, "1wins\n");       // Envoie "1wins\n" au client pour lui annoncer sa victoire
                partie_terminee = 1;                           // Passe le drapeau de fin de partie à 1
                break;                                         // Sort de la boucle de partie
            }                                                  // Fin du test flotte_detruite

            // tire une case aléatoirement pour le tour du serveur
            int ligne_serveur, colonne_serveur;                // Déclare les indices de la case que le serveur va attaquer
            if (choisir_tir(grille_tirs, &ligne_serveur, &colonne_serveur) != 0) { // Choisit une case vierge sur grille_tirs
                printf("[Serveur V1] Toutes les cases ont déjà été jouées.\n"); // Affiche un message si la grille est pleine
                break;                                         // Sort de la boucle de partie
            }                                                  // Fin du choix de tir du serveur
            char case_serveur[16];                             // Tampon pour formater la case du serveur (ex: "D7")
            snprintf(case_serveur, sizeof(case_serveur), "%c%d", // Formate la coordonnée en lettre + numéro
                     'A' + ligne_serveur, colonne_serveur + 1); // Convertit ligne (0..9 -> 'A'..'J') et colonne (0..9 -> 1..10)

            // envoie la case du serveur et le résultat du tir du client
            char reponse[BUF_SIZE];                            // Tampon pour construire la réponse réseau du serveur
            snprintf(reponse, sizeof(reponse), "continue %s %s\n", // Formate "continue <case_serveur> <HIT/MISS>\n"
                     case_serveur, resultat_tir_client);       // Insère la case attaquée par le serveur et le résultat du tir client
            if (envoyer_ligne(socket_client, reponse) != 0) {  // Envoie la réponse au client
                printf("[Serveur V1] Erreur d'envoi au client.\n"); // Affiche une erreur en cas d'échec d'envoi
                break;                                         // Sort de la boucle de partie
            }                                                  // Fin du test d'envoi

            derniere_ligne_serveur = ligne_serveur;            // Sauvegarde la ligne tirée par le serveur
            derniere_colonne_serveur = colonne_serveur;        // Sauvegarde la colonne tirée par le serveur
            tir_serveur_en_attente = 1;                        // Indique qu'on attend le retour ("HIT"/"MISS") au prochain tour
            printf("[Serveur V1] Tir envoyé au client : %s.\n", case_serveur); // Affiche le tir effectué dans la console serveur
        }                                                      // Fin de la boucle de jeu while (!partie_terminee)

        // ferme le socket serveur
        CLOSE_SOCKET(socket_client);                           // Ferme le socket dédié au client qui vient de terminer sa partie
        printf("[Serveur V1] Connexion client fermée. En attente d'un autre client...\n"); // Annonce le retour en attente
    }                                                          // Fin de la boucle infinie while (1)

    CLOSE_SOCKET(socket_serveur);                              // Ferme le socket principal d'écoute du serveur
#ifdef _WIN32                                                  // Si sous Windows
    WSACleanup();                                              // Libère les ressources Winsock
#endif                                                         // Fin du bloc Windows
    return EXIT_SUCCESS;                                       // Termine le programme avec le code de succès
}                                                              // Fin de la fonction main