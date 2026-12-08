// BNN_client_V1.c - Bataille Navale Net, version 1 (Client)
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

#define LG_MESSAGE 256
#define TAILLE 10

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
char *NOMS_BATEAUX[NB_BATEAUX] = {"Contre-torpilleur", "Torpilleur"};
#else
#define NB_BATEAUX 5
int TAILLES_BATEAUX[NB_BATEAUX] = {5, 4, 3, 3, 2};
char *NOMS_BATEAUX[NB_BATEAUX] = {"Porte-avions", "Croiseur", "Contre-torpilleur", "Sous-marin", "Torpilleur"};
#endif

// Envoie un message termine par '\n' en bouclant tant que tout n'est pas envoye
int envoyer_message(int descripteurSocket, const char *message)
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
        nb = send(descripteurSocket, buffer + envoyes, longueur - envoyes, MSG_NOSIGNAL);
        if (nb == -1) {
            perror("send");
            return -1;
        }
        envoyes += nb;
    }
    return 0;
}

// Lit un message octet par octet jusqu'au '\n'
int recevoir_message(int descripteurSocket, char *message, int tailleMax)
{
    int i = 0, lus;
    char c;

    while (1) {
        lus = recv(descripteurSocket, &c, 1, 0);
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

// Cree le socket TCP et se connecte au serveur ip:port
int connexion_serveur(const char *ip, int port)
{
    int descripteurSocket;
    struct sockaddr_in sockaddrDistant;
    socklen_t longueurAdresse;

    descripteurSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (descripteurSocket == -1) {
        perror("socket");
        return -1;
    }

    longueurAdresse = sizeof(sockaddrDistant);
    memset(&sockaddrDistant, 0x00, longueurAdresse);
    sockaddrDistant.sin_family = AF_INET;
    sockaddrDistant.sin_port = htons(port);
    if (inet_pton(AF_INET, ip, &sockaddrDistant.sin_addr) != 1) {
        fprintf(stderr, "Adresse IP invalide : %s\n", ip);
        close(descripteurSocket);
        return -1;
    }

    if (connect(descripteurSocket, (struct sockaddr *)&sockaddrDistant, longueurAdresse) == -1) {
        perror("connect");
        close(descripteurSocket);
        return -1;
    }

    printf("Connexion au serveur %s:%d reussie !\n", ip, port);
    return descripteurSocket;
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

// Affiche cote a cote la grille des bateaux du joueur et sa grille de tirs
void afficher_grilles(char bateaux[TAILLE][TAILLE], char tirs[TAILLE][TAILLE])
{
    int i, j;

    printf("\n       Mes bateaux                 Mes tirs\n    ");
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
    printf("\nMes tirs : X = bateau touche, o = tir dans l'eau.\n\n");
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

// Verifie qu'un bateau tient dans la grille sans chevaucher un autre bateau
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

// Inscrit le bateau dans la grille (apres validation avec peut_placer)
void placer_bateau(char bateaux[TAILLE][TAILLE], int ligne, int colonne, int taille, char sens)
{
    int i;
    for (i = 0; i < taille; i++) {
        if (sens == 'V') {
            bateaux[ligne + i][colonne] = BATEAU;
        } else {
            bateaux[ligne][colonne + i] = BATEAU;
        }
    }
}

// Place toute la flotte au hasard sur la grille
void placer_flotte_aleatoire(char bateaux[TAILLE][TAILLE])
{
    int b, ligne, colonne;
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
        placer_bateau(bateaux, ligne, colonne, TAILLES_BATEAUX[b], sens);
    }
}

// Lit une ligne au clavier et retire le '\n' final
int lire_ligne(char *saisie, int taille)
{
    if (fgets(saisie, taille, stdin) == NULL) {
        return 0;
    }
    saisie[strcspn(saisie, "\r\n")] = '\0';
    return 1;
}

// Demande au joueur de placer chacun de ses bateaux (ex: "B2 H")
int placer_flotte_manuelle(char bateaux[TAILLE][TAILLE], char tirs[TAILLE][TAILLE])
{
    char saisie[LG_MESSAGE], texteCase[LG_MESSAGE], sens;
    int b, ligne, colonne;

    for (b = 0; b < NB_BATEAUX; b++) {
        afficher_grilles(bateaux, tirs);
        while (1) {
            printf("%s (%d cases) : case de depart et sens H/V (ex. B2 H) : ", NOMS_BATEAUX[b], TAILLES_BATEAUX[b]);
            fflush(stdout);
            if (!lire_ligne(saisie, LG_MESSAGE)) {
                return 0;
            }
            if (sscanf(saisie, "%3s %c", texteCase, &sens) != 2 || !convertir_case(texteCase, &ligne, &colonne)) {
                printf("Saisie invalide.\n");
                continue;
            }
            sens = toupper(sens);
            if (sens != 'H' && sens != 'V') {
                printf("Le sens doit etre H ou V.\n");
            } else if (!peut_placer(bateaux, ligne, colonne, TAILLES_BATEAUX[b], sens)) {
                printf("Le bateau sort de la grille ou chevauche un autre bateau.\n");
            } else {
                placer_bateau(bateaux, ligne, colonne, TAILLES_BATEAUX[b], sens);
                break;
            }
        }
    }
    return 1;
}

// Choix entre placement manuel ou aleatoire
int placer_flotte(char bateaux[TAILLE][TAILLE], char tirs[TAILLE][TAILLE])
{
    char saisie[LG_MESSAGE];

    while (1) {
        printf("Placement des bateaux : (m)anuel ou (a)leatoire ? ");
        fflush(stdout);
        if (!lire_ligne(saisie, LG_MESSAGE)) {
            return 0;
        }
        if (saisie[0] == 'a' || saisie[0] == 'A') {
            placer_flotte_aleatoire(bateaux);
            return 1;
        }
        if (saisie[0] == 'm' || saisie[0] == 'M') {
            return placer_flotte_manuelle(bateaux, tirs);
        }
        printf("Repondez m ou a.\n");
    }
}

// Applique le tir du serveur sur notre grille des bateaux (1 = touche, 0 = eau)
int recevoir_tir(char bateaux[TAILLE][TAILLE], int ligne, int colonne)
{
    if (bateaux[ligne][colonne] == BATEAU || bateaux[ligne][colonne] == TOUCHE) {
        bateaux[ligne][colonne] = TOUCHE;
        return 1;
    }
    bateaux[ligne][colonne] = RATE;
    return 0;
}

// Compte le nombre de cases de bateaux encore intactes (0 = defaite)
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

// Demande une case valide et pas encore tiree
int saisir_case(char tirs[TAILLE][TAILLE], char *caseChoisie, int *ligne, int *colonne)
{
    char saisie[LG_MESSAGE];

    while (1) {
        printf("Votre tir (ex. B7) : ");
        fflush(stdout);
        if (!lire_ligne(saisie, LG_MESSAGE)) {
            return 0;
        }
        if (!convertir_case(saisie, ligne, colonne)) {
            printf("Case invalide (A-J puis 1-10).\n");
        } else if (tirs[*ligne][*colonne] != NON_TIRE) {
            printf("Case deja jouee.\n");
        } else {
            snprintf(caseChoisie, LG_MESSAGE, "%c%d", 'A' + *colonne, *ligne + 1);
            return 1;
        }
    }
}

// Boucle principale de jeu cote client
void jouer(int descripteurSocket, char bateaux[TAILLE][TAILLE], char tirs[TAILLE][TAILLE])
{
    char caseChoisie[LG_MESSAGE];
    char messageRecu[LG_MESSAGE];
    int ligne, colonne, retour;

    while (1) {
        // 1. Verification de defaite avant de jouer
        if (cases_bateau_restantes(bateaux) == 0) {
            envoyer_message(descripteurSocket, "2wins");
            printf("Tous vos bateaux sont coules : vous avez PERDU (2wins).\n");
            return;
        }

        // 2. Saisie et envoi de la case visee au serveur
        if (!saisir_case(tirs, caseChoisie, &ligne, &colonne)) {
            printf("\nFin de la saisie.\n");
            return;
        }
        if (envoyer_message(descripteurSocket, caseChoisie) == -1) {
            return;
        }

        // 3. Reception du resultat du tir ("hit" ou "miss") et mise a jour de la grille de tirs
        printf("Attente du resultat du tir...\n");
        retour = recevoir_message(descripteurSocket, messageRecu, LG_MESSAGE);
        if (retour == 0) {
            printf("Le serveur s'est deconnecte.\n");
            return;
        }
        if (retour == -1) {
            return;
        }

        if (strcmp(messageRecu, RESULTAT_TOUCHE) == 0) {
            tirs[ligne][colonne] = TIRE;
            printf("Votre tir en %s : TOUCHE !\n", caseChoisie);
        } else if (strcmp(messageRecu, RESULTAT_RATE) == 0) {
            tirs[ligne][colonne] = RATE;
            printf("Votre tir en %s : a l'eau.\n", caseChoisie);
        } else {
            fprintf(stderr, "Resultat inattendu : \"%s\"\n", messageRecu);
            return;
        }
        afficher_grilles(bateaux, tirs);

        // 4. Reception de la suite : victoire ("1wins") ou tir adverse ("continue <case>")
        printf("Attente de la reponse du serveur...\n");
        retour = recevoir_message(descripteurSocket, messageRecu, LG_MESSAGE);
        if (retour == 0) {
            printf("Le serveur s'est deconnecte.\n");
            return;
        }
        if (retour == -1) {
            return;
        }

        if (strcmp(messageRecu, "1wins") == 0) {
            printf("Vous avez coule toute la flotte du serveur : GAGNE (1wins) !\n");
            return;
        }

        if (strncmp(messageRecu, "continue ", 9) != 0 || !convertir_case(messageRecu + 9, &ligne, &colonne)) {
            fprintf(stderr, "Message inattendu : \"%s\"\n", messageRecu);
            return;
        }

        if (recevoir_tir(bateaux, ligne, colonne)) {
            printf("Le serveur a tire en %s : TOUCHE !\n", messageRecu + 9);
        } else {
            printf("Le serveur a tire en %s : a l'eau.\n", messageRecu + 9);
        }
        afficher_grilles(bateaux, tirs);
    }
}

int main(int argc, char *argv[])
{
    int descripteurSocket, port;
    char messageRecu[LG_MESSAGE];
    char bateaux[TAILLE][TAILLE];
    char tirs[TAILLE][TAILLE];

    // Verification des arguments en ligne de commande
    if (argc != 3) {
        printf("USAGE : %s ip port\n", argv[0]);
        printf("Exemple : %s 127.0.0.1 5000\n", argv[0]);
        return 1;
    }

    port = atoi(argv[2]);
    if (port <= 0 || port > 65535) {
        fprintf(stderr, "Port invalide : %s\n", argv[2]);
        return 1;
    }

    srand(time(NULL));

    descripteurSocket = connexion_serveur(argv[1], port);
    if (descripteurSocket == -1) {
        return 1;
    }

    // Attente du top depart envoye par le serveur
    printf("Attente du message \"start\" du serveur...\n");
    if (recevoir_message(descripteurSocket, messageRecu, LG_MESSAGE) != 1 || strcmp(messageRecu, "start") != 0) {
        fprintf(stderr, "Message \"start\" non recu, arret du client.\n");
        close(descripteurSocket);
        return 1;
    }
    printf("La partie commence !\n");

    // Initialisation des grilles, placement de la flotte et lancement de la partie
    initialiser_grille(bateaux, EAU);
    initialiser_grille(tirs, NON_TIRE);
    if (placer_flotte(bateaux, tirs)) {
        afficher_grilles(bateaux, tirs);
        jouer(descripteurSocket, bateaux, tirs);
    }

    close(descripteurSocket);
    printf("Client termine.\n");
    return 0;
}