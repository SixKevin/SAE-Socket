/*
 * BNN_serveur_V1.c — Bataille Navale Net, version 1, programme SERVEUR (joueur 2)
 *
 * SAÉ 3.01 C3 — Communications client/serveur par sockets TCP/IP
 * Groupe : Nolan, Gabin, Kevin, Gabriel
 *
 * Rôle du serveur (voir organigramme_V1.pdf) :
 *   1. crée le socket d'écoute sur le port 5000 ;
 *   2. boucle infinie : accepte un client, lui envoie "start", place ses bateaux au hasard ;
 *   3. boucle de jeu :
 *        - attend un message du client :
 *            "2wins" -> le serveur a gagné, fin de la partie ;
 *            une case -> la coche dans sa grille des bateaux ;
 *        - indique au client si son tir a touché ("hit") ou raté ("miss"),
 *        - si tous ses bateaux sont coulés : message = "1wins" (le client a gagné),
 *          sinon il tire une case au hasard : message = "continue E3" ;
 *        - envoie le résultat du tir puis "continue <case>" ou "1wins" ;
 *          si c'était "1wins", la partie est finie ;
 *   4. en fin de partie ou si le client se déconnecte : close(socketDialogue)
 *      puis retour à l'attente d'un client. Le serveur ne s'arrête jamais.
 *
 * Deux grilles :
 *   grille des bateaux : . = eau, B = bateau, X = bateau touché, o = tir adverse dans l'eau
 *   grille des tirs    : . = pas encore tiré, X = case déjà tirée
 *
 * Protocole : messages texte terminés par '\n'
 *   S -> C : "start", puis pour chaque tir du client "hit" ou "miss",
 *            puis "continue E3" ou "1wins"
 *   C -> S : une case, ex. "B7"   ou   "2wins"
 *
 * Compilation : gcc -Wall -Wextra -g BNN_serveur_V1.c -o serveur_V1
 *   mode démo (2 petits bateaux) : gcc -Wall -Wextra -g -DMODE_DEMO=1 BNN_serveur_V1.c -o serveur_V1
 *   (le client doit être compilé avec le même mode)
 * Lancement   : ./serveur_V1
 */

#include <stdio.h>
#include <stdlib.h>      /* exit, rand, srand, strtol */
#include <string.h>      /* memset, strcmp, strlen */
#include <ctype.h>       /* toupper, isdigit */
#include <time.h>        /* time */
#include <unistd.h>      /* close */
#include <sys/types.h>
#include <sys/socket.h>  /* socket, setsockopt, bind, listen, accept, send, recv */
#include <netinet/in.h>  /* struct sockaddr_in, INADDR_ANY */
#include <arpa/inet.h>   /* htons, htonl, ntohs, inet_ntoa */

#define PORT       5000  /* port d'écoute du serveur */
#define LG_MESSAGE 256   /* taille maximale d'un message */
#define TAILLE     10    /* grille TAILLE x TAILLE */
#define LG_CASE    8     /* taille d'un texte de case, ex. "J10" */

#define EAU        '.'
#define BATEAU     'B'
#define TOUCHE     'X'
#define RATE       'o'
#define NON_TIRE   '.'
#define TIRE       'X'
#define RESULTAT_TOUCHE "hit"
#define RESULTAT_RATE   "miss"

/* Flotte : MODE_DEMO = 0 -> règles Wikipédia, MODE_DEMO = 1 -> 2 petits bateaux */
#ifndef MODE_DEMO
#define MODE_DEMO 0
#endif

#if MODE_DEMO
#define NB_BATEAUX 2
static const int TAILLES_BATEAUX[NB_BATEAUX] = {3, 2};
#else
#define NB_BATEAUX 5
static const int TAILLES_BATEAUX[NB_BATEAUX] = {5, 4, 3, 3, 2};
#endif

/* ------------------------------------------------------------------ */
/*  Communication réseau (identique à V0)                              */
/* ------------------------------------------------------------------ */

/*
 * Envoie un message suivi de '\n', en bouclant sur send()
 * car TCP peut n'envoyer qu'une partie des octets.
 * MSG_NOSIGNAL : pas de SIGPIPE (qui tuerait le serveur) si le client est parti.
 * Retour : 0 si tout est envoyé, -1 en cas d'erreur.
 */
int envoyer_message(int socketDialogue, const char *message)
{
    char buffer[LG_MESSAGE];
    int longueur, envoyes, nb;

    longueur = snprintf(buffer, LG_MESSAGE, "%s\n", message);
    if (longueur < 0 || longueur >= LG_MESSAGE) {
        fprintf(stderr, "Message trop long\n");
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

/*
 * Reçoit un message complet (lecture octet par octet jusqu'au '\n').
 * Retour : 1 = message reçu, 0 = client déconnecté, -1 = erreur.
 */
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
        if (lus == 0)
            return 0;
        if (c == '\n')
            break;
        if (c != '\r' && i < tailleMax - 1) {
            message[i] = c;
            i++;
        }
    }
    message[i] = '\0';
    return 1;
}

/*
 * Crée le socket d'écoute du serveur sur le port PORT (identique à V0).
 * Retour : le descripteur du socket d'écoute, ou -1 en cas d'erreur.
 */
int creer_socket_ecoute(void)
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

    /* Relance possible tout de suite sans "Address already in use" */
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
    printf("Serveur en écoute sur le port %d ...\n", PORT);
    return socketEcoute;
}

/* ------------------------------------------------------------------ */
/*  Grilles et bateaux                                                 */
/* ------------------------------------------------------------------ */

/* Remplit toute la grille avec le caractère donné */
void initialiser_grille(char grille[TAILLE][TAILLE], char valeur)
{
    int ligne, colonne;
    for (ligne = 0; ligne < TAILLE; ligne++)
        for (colonne = 0; colonne < TAILLE; colonne++)
            grille[ligne][colonne] = valeur;
}

/* Affiche la grille des bateaux et la grille des tirs du serveur côte à côte */
void afficher_grilles(char bateaux[TAILLE][TAILLE], char tirs[TAILLE][TAILLE])
{
    int ligne, colonne;

    printf("\n    Bateaux du serveur          Tirs du serveur\n    ");
    for (colonne = 0; colonne < TAILLE; colonne++)
        printf("%c ", 'A' + colonne);
    printf("       ");
    for (colonne = 0; colonne < TAILLE; colonne++)
        printf("%c ", 'A' + colonne);
    printf("\n");

    for (ligne = 0; ligne < TAILLE; ligne++) {
        printf("%3d ", ligne + 1);
        for (colonne = 0; colonne < TAILLE; colonne++)
            printf("%c ", bateaux[ligne][colonne]);
        printf("   %3d ", ligne + 1);
        for (colonne = 0; colonne < TAILLE; colonne++)
            printf("%c ", tirs[ligne][colonne]);
        printf("\n");
    }
    printf("\n");
}

/*
 * Convertit un texte du type "B7" en indices (lettre = colonne, nombre = ligne).
 * Retour : 1 si la case est valide, 0 sinon.
 */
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

/*
 * Vérifie qu'un bateau tient dans la grille à partir de (ligne, colonne),
 * horizontalement ('H') ou verticalement ('V'), sans chevaucher un autre bateau.
 */
int peut_placer(char bateaux[TAILLE][TAILLE], int ligne, int colonne, int taille, char sens)
{
    int i, l, c;
    for (i = 0; i < taille; i++) {
        l = (sens == 'V') ? ligne + i : ligne;
        c = (sens == 'H') ? colonne + i : colonne;
        if (l >= TAILLE || c >= TAILLE || bateaux[l][c] != EAU)
            return 0;
    }
    return 1;
}

/* Place toute la flotte au hasard */
void placer_flotte_aleatoire(char bateaux[TAILLE][TAILLE])
{
    int b, i, ligne, colonne;
    char sens;

    for (b = 0; b < NB_BATEAUX; b++) {
        do {
            ligne = rand() % TAILLE;
            colonne = rand() % TAILLE;
            sens = (rand() % 2 == 0) ? 'H' : 'V';
        } while (!peut_placer(bateaux, ligne, colonne, TAILLES_BATEAUX[b], sens));

        for (i = 0; i < TAILLES_BATEAUX[b]; i++) {
            if (sens == 'V')
                bateaux[ligne + i][colonne] = BATEAU;
            else
                bateaux[ligne][colonne + i] = BATEAU;
        }
    }
}

/*
 * Applique le tir du client sur la grille des bateaux.
 * Retour : 1 si un bateau est touché, 0 si le tir tombe dans l'eau.
 */
int recevoir_tir(char bateaux[TAILLE][TAILLE], int ligne, int colonne)
{
    if (bateaux[ligne][colonne] == BATEAU || bateaux[ligne][colonne] == TOUCHE) {
        bateaux[ligne][colonne] = TOUCHE;
        return 1;
    }
    bateaux[ligne][colonne] = RATE;
    return 0;
}

/* Compte les cases de bateau pas encore touchées (0 = flotte coulée) */
int cases_bateau_restantes(char bateaux[TAILLE][TAILLE])
{
    int ligne, colonne, nb = 0;
    for (ligne = 0; ligne < TAILLE; ligne++)
        for (colonne = 0; colonne < TAILLE; colonne++)
            if (bateaux[ligne][colonne] == BATEAU)
                nb++;
    return nb;
}

/*
 * Tire au hasard une case pas encore tirée (grille des tirs),
 * la marque et l'écrit dans caseTiree (ex. "E3").
 * Retour : 1 si une case a été tirée, 0 si toutes l'ont déjà été.
 */
int tirer_case(char tirs[TAILLE][TAILLE], char *caseTiree)
{
    int ligne, colonne, nbLibres = 0, choix;

    for (ligne = 0; ligne < TAILLE; ligne++)
        for (colonne = 0; colonne < TAILLE; colonne++)
            if (tirs[ligne][colonne] == NON_TIRE)
                nbLibres++;
    if (nbLibres == 0)
        return 0;

    choix = rand() % nbLibres;
    for (ligne = 0; ligne < TAILLE; ligne++) {
        for (colonne = 0; colonne < TAILLE; colonne++) {
            if (tirs[ligne][colonne] == NON_TIRE) {
                if (choix == 0) {
                    tirs[ligne][colonne] = TIRE;
                    snprintf(caseTiree, LG_CASE, "%c%d", 'A' + colonne, ligne + 1);
                    return 1;
                }
                choix--;
            }
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/*  Partie avec un client                                              */
/* ------------------------------------------------------------------ */

/*
 * Gère une partie complète avec le client connecté (voir organigramme).
 * Revient en fin de partie, si le client se déconnecte ou en cas d'erreur.
 */
void gerer_client(int socketDialogue)
{
    char bateaux[TAILLE][TAILLE];
    char tirs[TAILLE][TAILLE];
    char messageRecu[LG_MESSAGE];
    char messageAEnvoyer[LG_MESSAGE];
    char caseTiree[LG_CASE];
    int ligne, colonne, retour, tirTouche;

    if (envoyer_message(socketDialogue, "start") == -1)
        return;
    printf("Message \"start\" envoyé.\n");

    /* Nouvelle partie : grilles vides puis placement au hasard */
    initialiser_grille(bateaux, EAU);
    initialiser_grille(tirs, NON_TIRE);
    placer_flotte_aleatoire(bateaux);
    afficher_grilles(bateaux, tirs);

    while (1) {
        /* 1. Attente d'un message du client */
        retour = recevoir_message(socketDialogue, messageRecu, LG_MESSAGE);
        if (retour == 0) {
            printf("Le client s'est déconnecté.\n");
            return;
        }
        if (retour == -1)
            return;

        /* 2. "2wins" : le client annonce que le serveur a gagné */
        if (strcmp(messageRecu, "2wins") == 0) {
            printf("Le client n'a plus de bateaux : le SERVEUR a gagné (2wins).\n");
            return;
        }

        /* 3. Sinon c'est une case : on la coche dans la grille des bateaux */
        if (!convertir_case(messageRecu, &ligne, &colonne)) {
            fprintf(stderr, "Message invalide du client : \"%s\"\n", messageRecu);
            return;
        }
        tirTouche = recevoir_tir(bateaux, ligne, colonne);
        if (tirTouche)
            printf("Le client a tiré en %s : touché.\n", messageRecu);
        else
            printf("Le client a tiré en %s : à l'eau.\n", messageRecu);

        /* Le client met à jour sa grille de tirs avant le prochain message de jeu. */
        if (envoyer_message(socketDialogue, tirTouche ? RESULTAT_TOUCHE : RESULTAT_RATE) == -1)
            return;

        /* 4. Préparation du message : "1wins" ou "continue <case>" */
        if (cases_bateau_restantes(bateaux) == 0) {
            snprintf(messageAEnvoyer, LG_MESSAGE, "1wins");
        } else {
            if (!tirer_case(tirs, caseTiree)) {
                fprintf(stderr, "Plus aucune case à tirer.\n");
                return;
            }
            snprintf(messageAEnvoyer, LG_MESSAGE, "continue %s", caseTiree);
        }

        /* 5. Envoi du message */
        if (envoyer_message(socketDialogue, messageAEnvoyer) == -1)
            return;
        printf("Message envoyé : \"%s\"\n", messageAEnvoyer);
        afficher_grilles(bateaux, tirs);

        /* 6. Si c'était "1wins", la partie est finie */
        if (strcmp(messageAEnvoyer, "1wins") == 0) {
            printf("Toute la flotte du serveur est coulée : le CLIENT a gagné (1wins).\n");
            return;
        }
    }
}

/* ------------------------------------------------------------------ */
/*  Programme principal                                                */
/* ------------------------------------------------------------------ */

int main(void)
{
    int socketEcoute, socketDialogue;
    struct sockaddr_in pointDeRencontreDistant;
    socklen_t longueurAdresse;

    srand(time(NULL));

    socketEcoute = creer_socket_ecoute();
    if (socketEcoute == -1)
        exit(EXIT_FAILURE);

    /* Boucle infinie : le serveur ne s'arrête jamais */
    while (1) {
        printf("Attente d'une demande de connexion (quitter avec Ctrl-C)\n\n");

        longueurAdresse = sizeof(pointDeRencontreDistant);
        socketDialogue = accept(socketEcoute, (struct sockaddr *)&pointDeRencontreDistant,
                                &longueurAdresse);
        if (socketDialogue < 0) {
            perror("accept");
            continue;
        }
        printf("Client connecté : %s:%d\n", inet_ntoa(pointDeRencontreDistant.sin_addr),
               ntohs(pointDeRencontreDistant.sin_port));

        gerer_client(socketDialogue);

        close(socketDialogue);   /* connecteur A de l'organigramme */
        printf("Socket du client fermé.\n\n");
    }

    close(socketEcoute);   /* jamais atteint */
    return 0;
}
