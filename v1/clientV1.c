#include <stdio.h>   // Inclut les fonctions d'entrée/sortie (printf, fgets, perror)
#include <stdlib.h>  // Inclut les fonctions standard (strtol, rand, srand, EXIT_FAILURE, EXIT_SUCCESS)
#include <string.h>  // Inclut les fonctions sur les chaînes et la mémoire (strlen, strcmp, memset, strcspn)
#include <ctype.h>   // Inclut les fonctions de test/conversion de caractères (toupper)
#include <time.h>    // Inclut la fonction time() pour initialiser l'aléatoire

// sous windows
#ifdef _WIN32                                // Teste si le programme est compilé sous Windows
    #define WIN32_LEAN_AND_MEAN              // Exclut les API Windows secondaires pour accélérer la compilation
    #include <winsock2.h>                    // Inclut la bibliothèque principale des sockets Windows
    #include <ws2tcpip.h>                    // Inclut les fonctions TCP/IP modernes (inet_pton) sous Windows
    typedef SOCKET socket_t;                 // Définit socket_t comme un alias de SOCKET sous Windows
    typedef int socket_len_t;                // Définit socket_len_t comme un alias de int sous Windows
    #define CLOSE_SOCKET(s) closesocket(s)   // Associe CLOSE_SOCKET(s) à closesocket(s) sous Windows
// sous linux
#else                                        // Sinon (compilation sous Linux ou macOS)
    #include <unistd.h>                      // Inclut la fonction close() pour fermer un descripteur
    #include <arpa/inet.h>                   // Inclut htons() et inet_pton() pour les adresses IP
    #include <sys/socket.h>                  // Inclut socket(), connect(), send(), recv()
    typedef int socket_t;                    // Définit socket_t comme un alias de int sous Linux
    typedef socklen_t socket_len_t;          // Définit socket_len_t comme un alias de socklen_t sous Linux
    #define INVALID_SOCKET (-1)              // Définit la valeur d'erreur de socket pour harmoniser avec Windows
    #define SOCKET_ERROR (-1)                // Définit la valeur d'erreur réseau pour harmoniser avec Windows
    #define CLOSE_SOCKET(s) close(s)         // Associe CLOSE_SOCKET(s) à close(s) sous Linux
#endif                                       // Fin de la sélection Windows / Linux

#define BUF_SIZE 128     // Définit la taille maximale (en octets) des tampons de texte et réseau
#define TAILLE 10        // Définit la dimension de la grille (10 lignes x 10 colonnes)
#define NB_BATEAUX 5     // Définit le nombre total de bateaux par joueur

// longueur des 5 bateaux de base
// [EXTENSION] : Modifier ce tableau ou NB_BATEAUX pour changer la composition de la flotte
static const int longueurs_bateaux[NB_BATEAUX] = {5, 4, 3, 3, 2}; // Stocke la taille (en cases) de chacun des 5 bateaux

// envoie tout le message sur le socket
static int envoyer_ligne(socket_t sock, const char *message) { // Fonction d'envoi complet d'une chaîne sur sock
    size_t longueur = strlen(message);                         // Calcule le nombre total d'octets à envoyer
    size_t envoyes = 0;                                        // Initialise le compteur d'octets déjà envoyés à 0
    while (envoyes < longueur) {                               // Boucle tant que la totalité du message n'est pas partie
        int n = send(sock, message + envoyes, (int)(longueur - envoyes), 0); // Envoie les octets restants à partir de message + envoyes
        if (n <= 0) {                                          // Vérifie si send() a échoué (n < 0) ou si la connexion est coupée (n == 0)
            return -1;                                         // Retourne -1 pour signaler une erreur d'envoi
        }                                                      // Fin du test d'erreur d'envoi
        envoyes += (size_t)n;                                  // Ajoute le nombre d'octets envoyés au compteur total
    }                                                          // Fin de la boucle d'envoi
    return 0;                                                  // Retourne 0 pour indiquer que tout le message est envoyé
}                                                              // Fin de la fonction envoyer_ligne

// lit un message caractère par caractère jusqu'à un retour à la ligne
static int recevoir_ligne(socket_t sock, char *buffer, size_t taille) { // Fonction de lecture d'une ligne réseau dans buffer
    size_t i = 0;                                              // Initialise l'indice d'écriture dans le buffer à 0
    while (i + 1 < taille) {                                   // Boucle tant qu'il reste au moins 2 places (caractère + '\0')
        char caractere;                                        // Déclare une variable pour stocker l'octet reçu
        int n = recv(sock, &caractere, 1, 0);                  // Lit exactement 1 octet depuis le socket
        if (n <= 0) {                                          // Vérifie si le serveur a fermé la connexion ou s'il y a une erreur
            return -1;                                         // Retourne -1 pour signaler la coupure ou l'erreur
        }                                                      // Fin du test d'erreur de réception
        if (caractere == '\n') {                               // Vérifie si le caractère reçu est le saut de ligne de fin de message
            break;                                             // Sort immédiatement de la boucle de lecture
        }                                                      // Fin du test de fin de ligne
        if (caractere != '\r') {                               // Ignore le caractère '\r' (retour chariot Windows)
            buffer[i++] = caractere;                           // Écrit le caractère dans buffer et incrémente l'indice i
        }                                                      // Fin du test sur '\r'
    }                                                          // Fin de la boucle de lecture caractère par caractère
    buffer[i] = '\0';                                          // Ajoute le caractère nul de fin de chaîne C
    return 0;                                                  // Retourne 0 pour indiquer que la ligne est lue avec succès
}                                                              // Fin de la fonction recevoir_ligne

// remplit la grille avec des points pour l'eau
static void initialiser_grille(char grille[TAILLE][TAILLE]) { // Fonction d'initialisation d'une grille 10x10
    int i, j;                                                  // Déclare les indices i (ligne) et j (colonne)
    for (i = 0; i < TAILLE; i++) {                             // Parcourt toutes les lignes de 0 à TAILLE - 1
        for (j = 0; j < TAILLE; j++) {                         // Parcourt toutes les colonnes de 0 à TAILLE - 1
            grille[i][j] = '.';                                // Place le caractère '.' (eau) dans la case [i][j]
        }                                                      // Fin de la boucle sur les colonnes
    }                                                          // Fin de la boucle sur les lignes
}                                                              // Fin de la fonction initialiser_grille

// vérifie que l'emplacement des bateaux soit possible (sur la grille et pas en contact avec un autre bateau)
// [EXTENSION] : Ajouter ici une vérification des cases voisines si tu interdis que deux bateaux se touchent
static int placement_possible(char grille[TAILLE][TAILLE], int ligne, // Début de la signature de placement_possible
                              int colonne, int longueur, int horizontal) { // Paramètres : grille, départ, taille, orientation
    int k;                                                     // Déclare l'indice k pour parcourir les cases du bateau
    for (k = 0; k < longueur; k++) {                           // Boucle sur chacune des cases que occupera le bateau
        int l = ligne + (horizontal ? 0 : k);                  // Calcule la ligne de la k-ième case (fixe si horizontal, +k si vertical)
        int c = colonne + (horizontal ? k : 0);                // Calcule la colonne de la k-ième case (+k si horizontal, fixe si vertical)
        if (l >= TAILLE || c >= TAILLE || grille[l][c] != '.') { // Vérifie si la case sort de la grille ou n'est pas de l'eau
            return 0;                                          // Retourne 0 : le placement est impossible ici
        }                                                      // Fin du test de validité de la case
    }                                                          // Fin de la boucle sur les cases du bateau
    return 1;                                                  // Retourne 1 : toutes les cases sont libres et dans la grille
}                                                              // Fin de la fonction placement_possible

// place les 5 bateaux aléatoirement sur la grille
// [EXTENSION] : Créer une fonction placer_bateaux_manuellement() sur le même principe pour laisser le joueur choisir
static void placer_bateaux_aleatoirement(char grille[TAILLE][TAILLE]) { // Fonction de placement aléatoire de la flotte
    int b, k;                                                  // Déclare b (indice du bateau) et k (indice de case du bateau)
    for (b = 0; b < NB_BATEAUX; b++) {                         // Parcourt les 5 bateaux à placer
        int longueur = longueurs_bateaux[b];                   // Récupère la longueur du bateau numéro b
        int place = 0;                                         // Initialise le drapeau de placement à 0 (non placé)
        while (!place) {                                       // Répète tant que le bateau b n'a pas trouvé de place valide
            int horizontal = rand() % 2;                       // Tire au sort l'orientation : 0 (vertical) ou 1 (horizontal)
            int ligne = rand() % TAILLE;                       // Tire au sort une ligne de départ entre 0 et 9
            int colonne = rand() % TAILLE;                     // Tire au sort une colonne de départ entre 0 et 9
            if (placement_possible(grille, ligne, colonne, longueur, horizontal)) { // Teste si le bateau rentre à cet endroit
                for (k = 0; k < longueur; k++) {               // Parcourt chaque case du bateau à inscrire
                    int l = ligne + (horizontal ? 0 : k);      // Calcule la ligne de la k-ième case
                    int c = colonne + (horizontal ? k : 0);    // Calcule la colonne de la k-ième case
                    grille[l][c] = 'B';                        // Marque la case avec 'B' pour indiquer un bateau
                    // [EXTENSION] : Utiliser '1'..'5' au lieu de 'B' permettrait de savoir quel bateau précis est coulé
                }                                              // Fin de la boucle d'inscription du bateau
                place = 1;                                     // Passe place à 1 pour valider ce bateau et sortir du while
            }                                                  // Fin du bloc if (placement_possible)
        }                                                      // Fin de la boucle while (!place)
    }                                                          // Fin de la boucle sur les 5 bateaux
}                                                              // Fin de la fonction placer_bateaux_aleatoirement

// affiche une grille avec les lettres et les chiffres
static void afficher_grille(const char *titre, char grille[TAILLE][TAILLE]) { // Fonction d'affichage d'une grille avec titre
    int i, j;                                                  // Déclare les indices i (ligne) et j (colonne)
    printf("\n=== %s ===\n", titre);                          // Affiche le bandeau de titre de la grille
    printf("    1 2 3 4 5 6 7 8 9 10\n");                      // Affiche l'en-tête des numéros de colonnes
    for (i = 0; i < TAILLE; i++) {                             // Parcourt chaque ligne de 0 à 9
        printf(" %c  ", (char)('A' + i));                      // Affiche la lettre de la ligne ('A' pour 0, 'B' pour 1, etc.)
        for (j = 0; j < TAILLE; j++) {                         // Parcourt chaque colonne de 0 à 9
            printf("%c ", grille[i][j]);                       // Affiche le caractère contenu dans grille[i][j] suivi d'un espace
        }                                                      // Fin de la boucle sur les colonnes
        printf("\n");                                          // Passe à la ligne suivante après avoir affiché toute la rangée
    }                                                          // Fin de la boucle sur les lignes
    printf("==============================\n");                // Affiche la ligne de séparation basse
}                                                              // Fin de la fonction afficher_grille

// affiche la grille des bateaux puis la grille des tirs
static void afficher_deux_grilles(char bateaux[TAILLE][TAILLE], // Début de la signature d'affichage des deux grilles
                                  char tirs[TAILLE][TAILLE]) { // Paramètre : grille des tirs du joueur
    afficher_grille("MA GRILLE DE BATEAUX (B = bateau, X = touche, o = manque)", bateaux); // Affiche la grille défensive
    afficher_grille("MA GRILLE DE TIRS (X = touche, o = manque)", tirs); // Affiche la grille offensive
}                                                              // Fin de la fonction afficher_deux_grilles

// convertit la saisie en indices de tableau
static int parser_case(const char *saisie, int *ligne, int *colonne) { // Convertit une case texte (ex: "E4") en indices 0..9
    if (!saisie || !saisie[0]) {                               // Vérifie si le pointeur saisie est NULL ou si la chaîne est vide
        return -1;                                             // Retourne -1 pour signaler une saisie invalide
    }                                                          // Fin du test de chaîne vide
    char l = (char)toupper((unsigned char)saisie[0]);          // Récupère le 1er caractère et le passe en majuscule
    if (l < 'A' || l > 'J') {                                  // Vérifie que la lettre de ligne est bien entre 'A' et 'J'
        return -1;                                             // Retourne -1 si la lettre est hors grille
    }                                                          // Fin du test sur la lettre
    char *fin = NULL;                                          // Déclare un pointeur pour récupérer le premier caractère non numérique
    long c = strtol(saisie + 1, &fin, 10);                     // Convertit la sous-chaîne après la lettre en entier base 10
    if (saisie[1] == '\0' || *fin != '\0' || c < 1 || c > 10) { // Vérifie qu'il y a un nombre exact compris entre 1 et 10
        return -1;                                             // Retourne -1 si le numéro de colonne est absent, mal formé ou hors 1..10
    }                                                          // Fin du test sur la colonne
    *ligne = l - 'A';                                          // Calcule l'indice de ligne (0 à 9) et le stocke via le pointeur
    *colonne = (int)c - 1;                                     // Calcule l'indice de colonne (0 à 9) et le stocke via le pointeur
    return 0;                                                  // Retourne 0 pour indiquer que la conversion a réussi
}                                                              // Fin de la fonction parser_case

// met à jour la grille de bateaux après un tir adverse et renvoie "HIT" ou "MISS"
// [EXTENSION] : Renvoyer "SUNK" si toutes les cases du bateau touché sont détruites
static const char *appliquer_tir(char grille[TAILLE][TAILLE], int ligne, int colonne) { // Applique un tir sur grille[ligne][colonne]
    if (grille[ligne][colonne] == 'B') {                       // Vérifie si un bateau intact ('B') se trouve sur cette case
        grille[ligne][colonne] = 'X';                          // Remplace 'B' par 'X' (bateau touché)
        return "HIT";                                          // Renvoie la chaîne "HIT"
    }                                                          // Fin du test de touche
    if (grille[ligne][colonne] == '.') {                       // Vérifie si la case visée était de l'eau ('.')
        grille[ligne][colonne] = 'o';                          // Remplace '.' par 'o' (tir manqué)
    }                                                          // Fin du test d'eau
    return "MISS";                                             // Renvoie la chaîne "MISS"
}                                                              // Fin de la fonction appliquer_tir

// renvoie 1 si tous les bateaux sont coulés, 0 sinon
static int flotte_detruite(char grille[TAILLE][TAILLE]) {      // Vérifie s'il reste des bateaux intacts sur la grille
    int i, j;                                                  // Déclare les indices i (ligne) et j (colonne)
    for (i = 0; i < TAILLE; i++) {                             // Parcourt toutes les lignes de la grille
        for (j = 0; j < TAILLE; j++) {                         // Parcourt toutes les colonnes de la grille
            if (grille[i][j] == 'B') {                         // Vérifie si la case contient encore un morceau de bateau intact
                return 0;                                      // Retourne 0 immédiatement : la flotte n'est pas détruite
            }                                                  // Fin du test sur la case
        }                                                      // Fin de la boucle sur les colonnes
    }                                                          // Fin de la boucle sur les lignes
    return 1;                                                  // Retourne 1 : aucun 'B' n'a été trouvé, tout est coulé
}                                                              // Fin de la fonction flotte_detruite

int main(int argc, char *argv[]) {                             // Point d'entrée principal du programme client
    // vérifie les arguments IP et port passés en paramètres
    if (argc != 3) {                                           // Vérifie que le programme a reçu exactement 2 arguments (IP et port)
        printf("Usage : %s adresse_ip port\n", argv[0]);       // Affiche la syntaxe d'exécution attendue
        return EXIT_FAILURE;                                   // Quitte le programme avec un code d'erreur
    }                                                          // Fin du test sur argc

    // convertit et vérifie le numéro de port
    char *fin_port = NULL;                                     // Pointeur pour vérifier que tout l'argument port est numérique
    long port = strtol(argv[2], &fin_port, 10);                // Convertit la chaîne du port (argv[2]) en entier long
    if (*fin_port != '\0' || port < 1 || port > 65535) {       // Vérifie qu'il n'y a pas de caractères parasites et que le port est valide
        printf("Port invalide.\n");                            // Affiche un message d'erreur de port
        return EXIT_FAILURE;                                   // Quitte le programme avec un code d'erreur
    }                                                          // Fin de la validation du port

// initialise winsock pour windows
#ifdef _WIN32                                                  // Bloc exécuté uniquement sous Windows
    WSADATA wsa;                                               // Structure recevant les informations de l'implémentation Winsock
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {               // Démarre Winsock en version 2.2
        printf("Erreur WSAStartup.\n");                        // Affiche un message si l'initialisation échoue
        return EXIT_FAILURE;                                   // Quitte le programme en erreur
    }                                                          // Fin du test WSAStartup
#endif                                                         // Fin du bloc spécifique Windows

    // crée le socket réseau (TCP)
    socket_t sock = socket(AF_INET, SOCK_STREAM, 0);           // Crée un socket IPv4 (AF_INET) en mode connecté TCP (SOCK_STREAM)
    if (sock == INVALID_SOCKET) {                              // Vérifie si la création du socket a échoué
        perror("socket");                                      // Affiche l'erreur système associée
#ifdef _WIN32                                                  // Si sous Windows
        WSACleanup();                                          // Libère les ressources Winsock avant de quitter
#endif                                                         // Fin du bloc Windows
        return EXIT_FAILURE;                                   // Quitte le programme avec un code d'erreur
    }                                                          // Fin du test de création du socket

    // configure l'adresse et le port du serveur ciblé
    struct sockaddr_in adresse_serveur;                        // Déclare la structure d'adresse IPv4 du serveur
    memset(&adresse_serveur, 0, sizeof(adresse_serveur));      // Met tous les octets de la structure à zéro
    adresse_serveur.sin_family = AF_INET;                      // Indique que l'adresse est de type IPv4
    adresse_serveur.sin_port = htons((unsigned short)port);    // Convertit le numéro de port en ordre d'octets réseau (Big Endian)
    if (inet_pton(AF_INET, argv[1], &adresse_serveur.sin_addr) <= 0) { // Convertit l'adresse IP texte (argv[1]) en binaire
        printf("Adresse IP invalide.\n");                      // Affiche une erreur si l'IP n'est pas au bon format
        CLOSE_SOCKET(sock);                                    // Ferme le socket créé
#ifdef _WIN32                                                  // Si sous Windows
        WSACleanup();                                          // Nettoie Winsock
#endif                                                         // Fin du bloc Windows
        return EXIT_FAILURE;                                   // Quitte le programme avec un code d'erreur
    }                                                          // Fin de la conversion d'adresse IP

    // connexion au serveur
    if (connect(sock, (struct sockaddr *)&adresse_serveur, sizeof(adresse_serveur)) == SOCKET_ERROR) { // Tente la connexion TCP au serveur
        perror("connect");                                     // Affiche la raison de l'échec de connexion (ex: serveur éteint)
        CLOSE_SOCKET(sock);                                    // Ferme le socket
#ifdef _WIN32                                                  // Si sous Windows
        WSACleanup();                                          // Nettoie Winsock
#endif                                                         // Fin du bloc Windows
        return EXIT_FAILURE;                                   // Quitte le programme avec un code d'erreur
    }                                                          // Fin du test de connexion
    printf("Connexion au serveur %s:%ld réussie.\n", argv[1], port); // Confirme à l'utilisateur que la connexion est établie

    // attend le signal "start" du serveur pour commencer la partie
    char message[BUF_SIZE];                                    // Déclare le tampon qui recevra les messages du serveur
    if (recevoir_ligne(sock, message, sizeof(message)) != 0 || strcmp(message, "start") != 0) { // Lit le 1er message et vérifie qu'il vaut "start"
        printf("Le serveur n'a pas envoyé le message start.\n"); // Affiche une erreur si le protocole n'est pas respecté
        CLOSE_SOCKET(sock);                                    // Ferme le socket
#ifdef _WIN32                                                  // Si sous Windows
        WSACleanup();                                          // Nettoie Winsock
#endif                                                         // Fin du bloc Windows
        return EXIT_FAILURE;                                   // Quitte le programme avec un code d'erreur
    }                                                          // Fin de l'attente du signal "start"

    // initialise les 2 grilles et place les bateaux aléatoirement
    srand((unsigned int)(time(NULL) + 1));                     // Initialise le générateur aléatoire (+1 pour différer du serveur)
    char grille_bateaux[TAILLE][TAILLE];                       // Déclare la grille 10x10 des bateaux du client
    char grille_tirs[TAILLE][TAILLE];                          // Déclare la grille 10x10 des tirs effectués par le client
    initialiser_grille(grille_bateaux);                        // Remplit grille_bateaux avec des points '.'
    initialiser_grille(grille_tirs);                           // Remplit grille_tirs avec des points '.'
    placer_bateaux_aleatoirement(grille_bateaux);              // Place les 5 bateaux du client sur grille_bateaux
    // [EXTENSION] : Proposer ici au joueur de choisir entre placement manuel et placement aléatoire

    printf("\nLa partie commence. Vous êtes le joueur 1.\n");  // Annonce le début de la partie au joueur
    afficher_deux_grilles(grille_bateaux, grille_tirs);        // Affiche les deux grilles initiales dans le terminal

    // mémorise le résultat du dernier tir du serveur à renvoyer au prochain tour
    char resultat_dernier_tir_serveur[8] = "NONE";             // Initialise à "NONE" car le serveur n'a pas encore tiré au 1er tour

    // boucle principale du jeu
    while (1) {                                                // Boucle infinie des tours de jeu (interrompue par break ou goto)
        char saisie[BUF_SIZE];                                 // Tampon pour stocker la saisie clavier du joueur
        int ligne = -1;                                        // Initialise l'indice de ligne choisie à -1 (non valide)
        int colonne = -1;                                      // Initialise l'indice de colonne choisie à -1 (non valide)

        // demande une case valide pas encore jouée
        do {                                                   // Début de la boucle de saisie utilisateur
            printf("Choisissez une case à attaquer (ex : E4) : "); // Invite le joueur à entrer une coordonnée
            // [EXTENSION] : Gérer ici des commandes spéciales comme "quit" ou "aide" avant parser_case()
            if (!fgets(saisie, sizeof(saisie), stdin)) {       // Lit une ligne au clavier ; renvoie NULL si fin de flux (Ctrl+D)
                printf("Fin de saisie.\n");                    // Informe de l'arrêt de la saisie
                goto fin_client;                               // Saute à l'étiquette fin_client pour fermer proprement le socket
            }                                                  // Fin du test fgets
            saisie[strcspn(saisie, "\r\n")] = '\0';            // Remplace le premier '\r' ou '\n' par '\0' pour nettoyer la chaîne
            if (parser_case(saisie, &ligne, &colonne) != 0) {  // Convertit la saisie en indices et vérifie sa validité
                printf("Saisie invalide : utilisez A1 à J10.\n"); // Affiche un message d'erreur si la case n'existe pas
            } else if (grille_tirs[ligne][colonne] != '.') {   // Vérifie si le joueur a déjà tiré sur cette case auparavant
                printf("Vous avez déjà tiré sur cette case. Choisissez-en une autre.\n"); // Signale le doublon
                ligne = -1;                                    // Remet ligne à -1 pour obliger la boucle do..while à recommencer
            }                                                  // Fin des vérifications de la case saisie
        } while (ligne == -1);                                 // Continue tant qu'une case valide et non jouée n'est pas choisie

        // envoie la case jouée et le résultat du tir précédent au serveur
        char case_tiree[16];                                   // Tampon pour formater la coordonnée normalisée (ex: "E4")
        snprintf(case_tiree, sizeof(case_tiree), "%c%d", 'A' + ligne, colonne + 1); // Reconstruit la chaîne "A1".."J10"
        char envoi[BUF_SIZE];                                  // Tampon pour construire la commande réseau complète
        snprintf(envoi, sizeof(envoi), "continue %s %s\n", case_tiree, resultat_dernier_tir_serveur); // Formate "continue <case> <HIT/MISS/NONE>\n"
        if (envoyer_ligne(sock, envoi) != 0) {                 // Envoie la commande au serveur
            printf("Erreur lors de l'envoi au serveur.\n");    // Affiche un message en cas de perte de connexion
            break;                                             // Sort de la boucle de jeu
        }                                                      // Fin du test d'envoi

        // attend la réponse du serveur et vérifie s'il est toujours connecté
        if (recevoir_ligne(sock, message, sizeof(message)) != 0) { // Lit la ligne de réponse du serveur
            printf("Le serveur s'est déconnecté.\n");          // Informe si le serveur a coupé la connexion
            break;                                             // Sort de la boucle de jeu
        }                                                      // Fin du test de réception

        // vérifie si le joueur a gagné
        if (strcmp(message, "1wins") == 0) {                   // Teste si le serveur annonce la victoire du joueur 1 (client)
            printf("\nVous avez gagné ! Le serveur vous annonce 1wins.\n"); // Affiche le message de victoire
            break;                                             // Sort de la boucle de jeu pour terminer la partie
        }                                                      // Fin du test "1wins"
        if (strcmp(message, "2wins") == 0) {                   // Teste si le serveur annonce la victoire du joueur 2 (serveur)
            printf("\nLe serveur annonce 2wins : le joueur 2 a gagné.\n"); // Affiche le message de défaite
            break;                                             // Sort de la boucle de jeu
        }                                                      // Fin du test "2wins"

        // découpe la réponse
        char case_serveur[8];                                  // Tampon pour extraire la case attaquée par le serveur
        char resultat_tir_client[8];                           // Tampon pour extraire "HIT" ou "MISS" concernant le tir du client
        if (sscanf(message, "continue %7s %7s", case_serveur, resultat_tir_client) != 2) { // Extrait les deux paramètres après "continue"
            printf("Message serveur invalide : %s\n", message); // Signale un message mal formé
            break;                                             // Sort de la boucle de jeu
        }                                                      // Fin du découpage du message

        // marque le tir du client sur sa grille de tirs
        if (strcmp(resultat_tir_client, "HIT") == 0) {         // Si le serveur indique que le tir du client a touché
            grille_tirs[ligne][colonne] = 'X';                 // Place 'X' sur la grille de tirs du client
            printf("Votre tir en %s touche un bateau adverse !\n", case_tiree); // Informe le joueur qu'il a touché
        } else if (strcmp(resultat_tir_client, "MISS") == 0) { // Si le serveur indique que le tir du client est manqué
            grille_tirs[ligne][colonne] = 'o';                 // Place 'o' sur la grille de tirs du client
            printf("Votre tir en %s tombe dans l'eau.\n", case_tiree); // Informe le joueur qu'il a manqué
        } else {                                               // Si le résultat n'est ni "HIT" ni "MISS"
            printf("Résultat de tir inconnu : %s\n", resultat_tir_client); // Affiche une erreur de protocole
            break;                                             // Sort de la boucle de jeu
        }                                                      // Fin de la mise à jour de grille_tirs

        // applique le tir du serveur sur la grille des bateaux et affiche les 2 grilles
        int ligne_serveur, colonne_serveur;                    // Déclare les indices de la case ciblée par le serveur
        if (parser_case(case_serveur, &ligne_serveur, &colonne_serveur) != 0) { // Convertit la case reçue en indices 0..9
            printf("Case envoyée par le serveur invalide : %s\n", case_serveur); // Affiche une erreur si la case est invalide
            break;                                             // Sort de la boucle de jeu
        }                                                      // Fin de la conversion de la case serveur
        const char *resultat = appliquer_tir(grille_bateaux, ligne_serveur, colonne_serveur); // Applique le tir sur grille_bateaux et récupère "HIT"/"MISS"
        snprintf(resultat_dernier_tir_serveur, sizeof(resultat_dernier_tir_serveur), "%s", resultat); // Mémorise "HIT" ou "MISS" pour l'envoyer au prochain tour
        printf("Le serveur tire en %s : %s.\n", case_serveur, // Affiche la case visée par le serveur
               strcmp(resultat, "HIT") == 0 ? "TOUCHÉ" : "MANQUÉ"); // Affiche "TOUCHÉ" ou "MANQUÉ" selon resultat
        afficher_deux_grilles(grille_bateaux, grille_tirs);    // Réaffiche les deux grilles mises à jour

        // vérifie si tous les bateaux du client sont coulés
        if (flotte_detruite(grille_bateaux)) {                 // Teste s'il ne reste plus aucun 'B' sur grille_bateaux
            printf("Tous vos bateaux ont été détruits : le joueur 2 gagne.\n"); // Annonce la défaite du client
            if (envoyer_ligne(sock, "2wins\n") != 0) {         // Envoie "2wins\n" au serveur pour lui signaler sa victoire
                printf("Impossible d'envoyer le message 2wins.\n"); // Affiche une erreur si l'envoi échoue
            }                                                  // Fin du test d'envoi de "2wins"
            break;                                             // Sort de la boucle de jeu
        }                                                      // Fin du test flotte_detruite
    }                                                          // Fin de la boucle principale while (1)

fin_client:                                                    // Étiquette de sortie propre du client
    // ferme la connexion
    CLOSE_SOCKET(sock);                                        // Ferme le socket réseau
#ifdef _WIN32                                                  // Si sous Windows
    WSACleanup();                                              // Libère la bibliothèque Winsock
#endif                                                         // Fin du bloc Windows
    return EXIT_SUCCESS;                                       // Termine le programme avec le code de succès
}                                                              // Fin de la fonction main