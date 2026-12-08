// BNN_serveur_V1.c - Bataille Navale Net, version 1 (Serveur)
// SAE 3.01 - Groupe : Nolan, Gabin, Kevin, Gabriel

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define PORT 5000
#define LG_MESSAGE 256
#define TAILLE 10
#define LG_CASE 8

#define EAU '.'
#define BATEAU 'B'
#define TOUCHE 'X'
#define RATE 'o'
#define NON_TIRE '.'
#define TIRE 'X'
#define RESULTAT_TOUCHE "hit"
#define RESULTAT_RATE "miss"

// Mode demo compilable avec -DMODE_DEMO=1 (2 bateaux au lieu de 5)
#ifndef MODE_DEMO
#define MODE_DEMO 0
#endif

#if MODE_DEMO
#define NB_BATEAUX 2
int TAILLES_BATEAUX[NB_BATEAUX] = {3, 2};
#else
#define NB_BATEAUX 5
int TAILLES_BATEAUX[NB_BATEAUX] = {5, 4, 3, 3, 2};
#endif

// Envoie un message termine par '\n' en bouclant tant que tout n'est pas envoye
int envoyer_message(int socketDialogue, const char *message)
{
    char buffer[LG_MESSAGE];
    int longueur, envoyes, nb;

    longueur = snprintf(buffer, LG_MESSAGE, "%s\n", message);
    if (longueur < 0 || longueur >= LG_MESSAGE) {
        fprintf(stderr, "Erreur : message trop long\n");
        return -1;
    }

    envoyes = 0;
    while (envoyes < longueur) {
        nb = send(socketDialogue, buffer + envoyes, longueur - envoyes, MSG_NOSIGNAL);
        if (nb == -1) {
            perror("send");
            return -1;
        }
        envoyes += nb;
    }
    return 0;
}

// Lit un message octet par octet jusqu'au '\n'
int recevoir_message(int socketDialogue, char *message, int tailleMax)
{
    int i = 0, lus;
    char c;

    while (1) {
        lus = recv(socketDialogue, &c, 1, 0);
        if (lus == -1) {
            perror("recv");
            return -1;
        }
        if (lus == 0) {
            return 0;
        }
        if (c == '\n') {
            break;
        }
        if (c != '\r' && i < tailleMax - 1) {
            message[i] = c;
            i++;
        }
    }
    message[i] = '\0';
    return 1;
}

// Cree le socket d'ecoute TCP sur le port 5000
int creer_socket_ecoute()
{
    int socketEcoute;
    int option = 1;
    struct sockaddr_in pointDeRencontreLocal;
    socklen_t longueurAdresse;

    socketEcoute = socket(AF_INET, SOCK_STREAM, 0);
    if (socketEcoute < 0) {
        perror("socket");
        return -1;
    }

    // Evite l'erreur "Address already in use" si on relance vite le serveur
    if (setsockopt(socketEcoute, SOL_SOCKET, SO_REUSEADDR, &option, sizeof(option)) < 0) {
        perror("setsockopt");
        close(socketEcoute);
        return -1;
    }

    longueurAdresse = sizeof(pointDeRencontreLocal);
    memset(&pointDeRencontreLocal, 0x00, longueurAdresse);
    pointDeRencontreLocal.sin_family = AF_INET;
    pointDeRencontreLocal.sin_addr.s_addr = htonl(INADDR_ANY);
    pointDeRencontreLocal.sin_port = htons(PORT);

    if (bind(socketEcoute, (struct sockaddr *)&pointDeRencontreLocal, longueurAdresse) < 0) {
        perror("bind");
        close(socketEcoute);
        return -1;
    }

    if (listen(socketEcoute, 5) < 0) {
        perror("listen");
        close(socketEcoute);
        return -1;
    }

    printf("Serveur en ecoute sur le port %d...\n", PORT);
    return socketEcoute;
}

// Remplit toute la grille avec le caractere passe en parametre
void initialiser_grille(char grille[TAILLE][TAILLE], char valeur)
{
    int i, j;
    for (i = 0; i < TAILLE; i++) {
        for (j = 0; j < TAILLE; j++) {
            grille[i][j] = valeur;
        }
    }
}

// Affiche cote a cote la grille des bateaux et la grille des tirs du serveur
void afficher_grilles(char bateaux[TAILLE][TAILLE], char tirs[TAILLE][TAILLE])
{
    int i, j;

    printf("\n    Bateaux du serveur          Tirs du serveur\n    ");
    for (j = 0; j < TAILLE; j++) {
        printf("%c ", 'A' + j);
    }
    printf("       ");
    for (j = 0; j < TAILLE; j++) {
        printf("%c ", 'A' + j);
    }
    printf("\n");

    for (i = 0; i < TAILLE; i++) {
        printf("%3d ", i + 1);
        for (j = 0; j < TAILLE; j++) {
            printf("%c ", bateaux[i][j]);
        }
        printf("   %3d ", i + 1);
        for (j = 0; j < TAILLE; j++) {
            printf("%c ", tirs[i][j]);
        }
        printf("\n");
    }
    printf("\n");
}

// Convertit une case (ex: "B7") en indices ligne/colonne (0 a 9)
int convertir_case(const char *texte, int *ligne, int *colonne)
{
    char lettre;
    char *fin;
    long numero;

    if (strlen(texte) < 2)
        return 0;
    lettre = toupper((unsigned char)texte[0]);
    if (lettre < 'A' || lettre >= 'A' + TAILLE)
        return 0;
    if (!isdigit((unsigned char)texte[1]))
        return 0;
    numero = strtol(texte + 1, &fin, 10);
    if (*fin != '\0' || numero < 1 || numero > TAILLE)
        return 0;

    *colonne = lettre - 'A';
    *ligne = (int)numero - 1;
    return 1;
}

// Verifie qu'un bateau tient dans la grille sans chevaucher un autre navire
int peut_placer(char bateaux[TAILLE][TAILLE], int ligne, int colonne, int taille, char sens)
{
    int i, l, c;
    for (i = 0; i < taille; i++) {
        if (sens == 'V') {
            l = ligne + i;
            c = colonne;
        } else {
            l = ligne;
            c = colonne + i;
        }

        if (l >= TAILLE || c >= TAILLE || bateaux[l][c] != EAU) {
            return 0;
        }
    }
    return 1;
}

// Positionne aleatoirement tous les bateaux du serveur sur sa grille
void placer_flotte_aleatoire(char bateaux[TAILLE][TAILLE])
{
    int b, i, ligne, colonne;
    char sens;

    for (b = 0; b < NB_BATEAUX; b++) {
        do {
            ligne = rand() % TAILLE;
            colonne = rand() % TAILLE;
            if (rand() % 2 == 0) {
                sens = 'H';
            } else {
                sens = 'V';
            }
        } while (!peut_placer(bateaux, ligne, colonne, TAILLES_BATEAUX[b], sens));

        for (i = 0; i < TAILLES_BATEAUX[b]; i++) {
            if (sens == 'V') {
                bateaux[ligne + i][colonne] = BATEAU;
            } else {
                bateaux[ligne][colonne + i] = BATEAU;
            }
        }
    }
}

// Met a jour la grille du serveur apres un tir du client (retourne 1 si touche, 0 sinon)
int recevoir_tir(char bateaux[TAILLE][TAILLE], int ligne, int colonne)
{
    if (bateaux[ligne][colonne] == BATEAU || bateaux[ligne][colonne] == TOUCHE) {
        bateaux[ligne][colonne] = TOUCHE;
        return 1;
    }
    bateaux[ligne][colonne] = RATE;
    return 0;
}

// Compte le nombre de cases 'B' restantes (0 signifie que toute la flotte est coulee)
int cases_bateau_restantes(char bateaux[TAILLE][TAILLE])
{
    int i, j, nb = 0;
    for (i = 0; i < TAILLE; i++) {
        for (j = 0; j < TAILLE; j++) {
            if (bateaux[i][j] == BATEAU) {
                nb++;
            }
        }
    }
    return nb;
}

// Choisit une case libre au hasard dans la grille des tirs du serveur
int tirer_case(char tirs[TAILLE][TAILLE], char *caseTiree)
{
    int i, j, nbLibres = 0, choix;

    for (i = 0; i < TAILLE; i++) {
        for (j = 0; j < TAILLE; j++) {
            if (tirs[i][j] == NON_TIRE) {
                nbLibres++;
            }
        }
    }

    if (nbLibres == 0) {
        return 0;
    }

    choix = rand() % nbLibres;
    for (i = 0; i < TAILLE; i++) {
        for (j = 0; j < TAILLE; j++) {
            if (tirs[i][j] == NON_TIRE) {
                if (choix == 0) {
                    tirs[i][j] = TIRE;
                    snprintf(caseTiree, LG_CASE, "%c%d", 'A' + j, i + 1);
                    return 1;
                }
                choix--;
            }
        }
    }
    return 0;
}

// Deroule une partie complete avec le client connecte
void gerer_client(int socketDialogue)
{
    char bateaux[TAILLE][TAILLE];
    char tirs[TAILLE][TAILLE];
    char messageRecu[LG_MESSAGE];
    char messageAEnvoyer[LG_MESSAGE];
    char caseTiree[LG_CASE];
    int ligne, colonne, retour, tirTouche;

    // 1. Envoi du message de depart et placement de la flotte
    if (envoyer_message(socketDialogue, "start") == -1) {
        return;
    }
    printf("Message \"start\" envoye.\n");

    initialiser_grille(bateaux, EAU);
    initialiser_grille(tirs, NON_TIRE);
    placer_flotte_aleatoire(bateaux);
    afficher_grilles(bateaux, tirs);

    while (1) {
        // 2. Reception du coup du client (ou "2wins" s'il a perdu)
        retour = recevoir_message(socketDialogue, messageRecu, LG_MESSAGE);
        if (retour == 0) {
            printf("Client deconnecte.\n");
            return;
        }
        if (retour == -1) {
            return;
        }

        if (strcmp(messageRecu, "2wins") == 0) {
            printf("Plus de bateaux chez le client : le serveur gagne (2wins).\n");
            return;
        }

        if (!convertir_case(messageRecu, &ligne, &colonne)) {
            fprintf(stderr, "Case invalide recue : %s\n", messageRecu);
            return;
        }

        // 3. Evaluation du tir client et envoi de "hit" ou "miss"
        tirTouche = recevoir_tir(bateaux, ligne, colonne);
        if (tirTouche) {
            printf("Tir client en %s : touche !\n", messageRecu);
            if (envoyer_message(socketDialogue, RESULTAT_TOUCHE) == -1) return;
        } else {
            printf("Tir client en %s : rate.\n", messageRecu);
            if (envoyer_message(socketDialogue, RESULTAT_RATE) == -1) return;
        }

        // 4. Si tous nos bateaux sont coules -> "1wins", sinon on tire une case -> "continue <case>"
        if (cases_bateau_restantes(bateaux) == 0) {
            snprintf(messageAEnvoyer, LG_MESSAGE, "1wins");
        } else {
            if (!tirer_case(tirs, caseTiree)) {
                fprintf(stderr, "Plus aucune case libre.\n");
                return;
            }
            snprintf(messageAEnvoyer, LG_MESSAGE, "continue %s", caseTiree);
        }

        if (envoyer_message(socketDialogue, messageAEnvoyer) == -1) {
            return;
        }
        printf("Envoi : \"%s\"\n", messageAEnvoyer);
        afficher_grilles(bateaux, tirs);

        if (strcmp(messageAEnvoyer, "1wins") == 0) {
            printf("Flotte coulee : le client gagne (1wins).\n");
            return;
        }
    }
}

int main()
{
    int socketEcoute, socketDialogue;
    struct sockaddr_in pointDeRencontreDistant;
    socklen_t longueurAdresse;

    srand(time(NULL));

    socketEcoute = creer_socket_ecoute();
    if (socketEcoute == -1) {
        return 1;
    }

    // Le serveur reste actif en permanence et enchaine les parties
    while (1) {
        printf("En attente d'un client (Ctrl-C pour quitter)...\n\n");

        longueurAdresse = sizeof(pointDeRencontreDistant);
        socketDialogue = accept(socketEcoute, (struct sockaddr *)&pointDeRencontreDistant, &longueurAdresse);
        if (socketDialogue < 0) {
            perror("accept");
            continue;
        }

        printf("Client connecte : %s:%d\n", inet_ntoa(pointDeRencontreDistant.sin_addr), ntohs(pointDeRencontreDistant.sin_port));

        gerer_client(socketDialogue);

        close(socketDialogue);
        printf("Connexion fermee.\n\n");
    }

    close(socketEcoute);
    return 0;
}