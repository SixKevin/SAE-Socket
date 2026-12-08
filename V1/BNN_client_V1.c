/*
 * BNN_client_V1.c — Bataille Navale Net, version 1, programme CLIENT (joueur 1)
 *
 * SAÉ 3.01 C3 — Communications client/serveur par sockets TCP/IP
 * Groupe : Nolan, Gabin, Kevin, Gabriel
 *
 * Rôle du client (voir organigramme_V1.pdf) :
 *   1. se connecte au serveur et attend "start" ;
 *   2. place ses bateaux (manuellement ou au hasard) ;
 *   3. boucle de jeu :
 *        - si tous ses bateaux sont coulés : envoie "2wins" (le serveur a gagné) et s'arrête,
 *        - sinon saisit une case, l'envoie et attend le résultat "hit" ou "miss",
 *        - met à jour sa grille des tirs, puis attend la réponse du serveur :
 *            "1wins"       -> le client a gagné, fin ;
 *            "continue E3" -> le serveur a tiré en E3 : on met à jour la grille des bateaux.
 *
 * Deux grilles :
 *   grille des bateaux : . = eau, B = bateau, X = bateau touché, o = tir adverse dans l'eau
 *   grille des tirs    : . = pas encore tiré, X = bateau touché, o = tir dans l'eau
 *
 * Protocole : messages texte terminés par '\n'
 *   S -> C : "start", puis pour chaque tir du client "hit" ou "miss",
 *            puis "continue E3" ou "1wins"
 *   C -> S : une case, ex. "B7"   ou   "2wins"
 *
 * Compilation : gcc -Wall -Wextra -g BNN_client_V1.c -o client_V1
 *   mode démo (2 petits bateaux) : gcc -Wall -Wextra -g -DMODE_DEMO=1 BNN_client_V1.c -o client_V1
 *   (le serveur doit être compilé avec le même mode)
 * Lancement   : ./client_V1 <ip_serveur> <port>     ex. ./client_V1 127.0.0.1 5000
 */

#include <stdio.h>
#include <stdlib.h>      /* exit, atoi, rand, srand, strtol */
#include <string.h>      /* memset, strcmp, strncmp, strlen, strcspn */
#include <ctype.h>       /* toupper, isdigit */
#include <time.h>        /* time */
#include <unistd.h>      /* close */
#include <sys/types.h>
#include <sys/socket.h>  /* socket, connect, send, recv */
#include <netinet/in.h>  /* struct sockaddr_in */
#include <arpa/inet.h>   /* htons, inet_pton */

#define LG_MESSAGE 256   /* taille maximale d'un message */
#define TAILLE     10    /* grille TAILLE x TAILLE */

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
static const int   TAILLES_BATEAUX[NB_BATEAUX] = {3, 2};
static const char *NOMS_BATEAUX[NB_BATEAUX]    = {"Contre-torpilleur", "Torpilleur"};
#else
#define NB_BATEAUX 5
static const int   TAILLES_BATEAUX[NB_BATEAUX] = {5, 4, 3, 3, 2};
static const char *NOMS_BATEAUX[NB_BATEAUX]    = {"Porte-avions", "Croiseur",
                                                  "Contre-torpilleur", "Sous-marin", "Torpilleur"};
#endif

/* ------------------------------------------------------------------ */
/*  Communication réseau (identique à V0)                              */
/* ------------------------------------------------------------------ */

/*
 * Envoie un message suivi de '\n', en bouclant sur send()
 * car TCP peut n'envoyer qu'une partie des octets.
 * Retour : 0 si tout est envoyé, -1 en cas d'erreur.
 */
int envoyer_message(int descripteurSocket, const char *message)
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
        nb = send(descripteurSocket, buffer + envoyes, longueur - envoyes, MSG_NOSIGNAL);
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
 * Retour : 1 = message reçu, 0 = serveur déconnecté, -1 = erreur.
 */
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
 * Crée le socket et se connecte au serveur ip:port.
 * Retour : le descripteur du socket, ou -1 en cas d'erreur.
 */
int connexion_serveur(const char *ip, int port)
{
    int descripteurSocket;
    struct sockaddr_in sockaddrDistant;
    socklen_t longueurAdresse;

    descripteurSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (descripteurSocket == -1) {
        perror("Erreur en créant le socket");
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
        perror("Erreur de connexion avec le serveur");
        close(descripteurSocket);
        return -1;
    }
    printf("Connexion au serveur %s:%d réussie !\n", ip, port);
    return descripteurSocket;
}

/* ------------------------------------------------------------------ */
/*  Grilles                                                            */
/* ------------------------------------------------------------------ */

/* Remplit toute la grille avec le caractère donné */
void initialiser_grille(char grille[TAILLE][TAILLE], char valeur)
{
    int ligne, colonne;
    for (ligne = 0; ligne < TAILLE; ligne++)
        for (colonne = 0; colonne < TAILLE; colonne++)
            grille[ligne][colonne] = valeur;
}

/* Affiche la grille des bateaux et la grille des tirs côte à côte */
void afficher_grilles(char bateaux[TAILLE][TAILLE], char tirs[TAILLE][TAILLE])
{
    int ligne, colonne;

    printf("\n       Mes bateaux                 Mes tirs\n    ");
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
    printf("\nMes tirs : X = bateau touché, o = tir dans l'eau.\n\n");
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

/* ------------------------------------------------------------------ */
/*  Bateaux                                                            */
/* ------------------------------------------------------------------ */

/*
 * Vérifie qu'un bateau de taille donnée tient dans la grille
 * à partir de (ligne, colonne), horizontalement (sens 'H', vers la droite)
 * ou verticalement (sens 'V', vers le bas), sans chevaucher un autre bateau.
 * Retour : 1 si c'est possible, 0 sinon.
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

/* Place le bateau (sans vérification : appeler peut_placer avant) */
void placer_bateau(char bateaux[TAILLE][TAILLE], int ligne, int colonne, int taille, char sens)
{
    int i;
    for (i = 0; i < taille; i++) {
        if (sens == 'V')
            bateaux[ligne + i][colonne] = BATEAU;
        else
            bateaux[ligne][colonne + i] = BATEAU;
    }
}

/* Place toute la flotte au hasard */
void placer_flotte_aleatoire(char bateaux[TAILLE][TAILLE])
{
    int b, ligne, colonne;
    char sens;

    for (b = 0; b < NB_BATEAUX; b++) {
        do {
            ligne = rand() % TAILLE;
            colonne = rand() % TAILLE;
            sens = (rand() % 2 == 0) ? 'H' : 'V';
        } while (!peut_placer(bateaux, ligne, colonne, TAILLES_BATEAUX[b], sens));
        placer_bateau(bateaux, ligne, colonne, TAILLES_BATEAUX[b], sens);
    }
}

/*
 * Lit une ligne au clavier (sans le '\n').
 * Retour : 1 si une ligne a été lue, 0 si l'entrée est fermée (Ctrl+D).
 */
int lire_ligne(char *saisie, int taille)
{
    if (fgets(saisie, taille, stdin) == NULL)
        return 0;
    saisie[strcspn(saisie, "\r\n")] = '\0';
    return 1;
}

/*
 * Placement manuel : pour chaque bateau, l'utilisateur donne
 * la case de départ et le sens, ex. "B2 H" ou "B2 V".
 * Retour : 1 si toute la flotte est placée, 0 si l'entrée est fermée.
 */
int placer_flotte_manuelle(char bateaux[TAILLE][TAILLE], char tirs[TAILLE][TAILLE])
{
    char saisie[LG_MESSAGE], texteCase[LG_MESSAGE], sens;
    int b, ligne, colonne;

    for (b = 0; b < NB_BATEAUX; b++) {
        afficher_grilles(bateaux, tirs);
        while (1) {
            printf("%s (%d cases) : case de départ et sens H/V (ex. B2 H) : ",
                   NOMS_BATEAUX[b], TAILLES_BATEAUX[b]);
            fflush(stdout);
            if (!lire_ligne(saisie, LG_MESSAGE))
                return 0;
            if (sscanf(saisie, "%3s %c", texteCase, &sens) != 2
                || !convertir_case(texteCase, &ligne, &colonne)) {
                printf("Saisie invalide.\n");
                continue;
            }
            sens = toupper((unsigned char)sens);
            if (sens != 'H' && sens != 'V') {
                printf("Le sens doit être H (horizontal) ou V (vertical).\n");
            } else if (!peut_placer(bateaux, ligne, colonne, TAILLES_BATEAUX[b], sens)) {
                printf("Le bateau sort de la grille ou touche un autre bateau.\n");
            } else {
                placer_bateau(bateaux, ligne, colonne, TAILLES_BATEAUX[b], sens);
                break;
            }
        }
    }
    return 1;
}

/*
 * Demande le mode de placement puis place la flotte.
 * Retour : 1 si la flotte est placée, 0 si l'entrée est fermée.
 */
int placer_flotte(char bateaux[TAILLE][TAILLE], char tirs[TAILLE][TAILLE])
{
    char saisie[LG_MESSAGE];

    while (1) {
        printf("Placement des bateaux : (m)anuel ou (a)léatoire ? ");
        fflush(stdout);
        if (!lire_ligne(saisie, LG_MESSAGE))
            return 0;
        if (saisie[0] == 'a' || saisie[0] == 'A') {
            placer_flotte_aleatoire(bateaux);
            return 1;
        }
        if (saisie[0] == 'm' || saisie[0] == 'M')
            return placer_flotte_manuelle(bateaux, tirs);
        printf("Répondez m ou a.\n");
    }
}

/*
 * Applique un tir adverse sur la grille des bateaux.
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

/* ------------------------------------------------------------------ */
/*  Boucle de jeu                                                      */
/* ------------------------------------------------------------------ */

/*
 * Demande une case valide et pas encore tirée (grille des tirs).
 * Retour : 1 si une case a été saisie, 0 si l'entrée est fermée.
 */
int saisir_case(char tirs[TAILLE][TAILLE], char *caseChoisie, int *ligne, int *colonne)
{
    char saisie[LG_MESSAGE];

    while (1) {
        printf("Votre tir (ex. B7) : ");
        fflush(stdout);
        if (!lire_ligne(saisie, LG_MESSAGE))
            return 0;
        if (!convertir_case(saisie, ligne, colonne)) {
            printf("Case invalide : lettre de A à J puis nombre de 1 à 10.\n");
        } else if (tirs[*ligne][*colonne] != NON_TIRE) {
            printf("Case déjà jouée, choisissez-en une autre.\n");
        } else {
            snprintf(caseChoisie, LG_MESSAGE, "%c%d", 'A' + *colonne, *ligne + 1);
            return 1;
        }
    }
}

/*
 * Boucle de jeu (voir organigramme). Revient quand la partie est finie,
 * si le serveur se déconnecte ou en cas d'erreur.
 */
void jouer(int descripteurSocket, char bateaux[TAILLE][TAILLE], char tirs[TAILLE][TAILLE])
{
    char caseChoisie[LG_MESSAGE];
    char messageRecu[LG_MESSAGE];
    int ligne, colonne, retour;

    while (1) {
        /* 1. Tous mes bateaux sont coulés ? -> le serveur a gagné */
        if (cases_bateau_restantes(bateaux) == 0) {
            envoyer_message(descripteurSocket, "2wins");
            printf("Tous vos bateaux sont coulés : vous avez PERDU (2wins).\n");
            return;
        }

        /* 2. Saisie et envoi de la case */
        if (!saisir_case(tirs, caseChoisie, &ligne, &colonne)) {
            printf("\nFin de la saisie.\n");
            return;
        }
        if (envoyer_message(descripteurSocket, caseChoisie) == -1)
            return;

        /* 3. Résultat du tir sur la flotte du serveur */
        printf("Attente du résultat du tir...\n");
        retour = recevoir_message(descripteurSocket, messageRecu, LG_MESSAGE);
        if (retour == 0) {
            printf("Le serveur s'est déconnecté.\n");
            return;
        }
        if (retour == -1)
            return;

        if (strcmp(messageRecu, RESULTAT_TOUCHE) == 0) {
            tirs[ligne][colonne] = TIRE;
            printf("Votre tir en %s : TOUCHÉ !\n", caseChoisie);
        } else if (strcmp(messageRecu, RESULTAT_RATE) == 0) {
            tirs[ligne][colonne] = RATE;
            printf("Votre tir en %s : à l'eau.\n", caseChoisie);
        } else {
            fprintf(stderr, "Résultat de tir inattendu du serveur : \"%s\"\n", messageRecu);
            return;
        }
        afficher_grilles(bateaux, tirs);

        /* 4. Réponse de jeu du serveur */
        printf("Attente de la réponse du serveur...\n");
        retour = recevoir_message(descripteurSocket, messageRecu, LG_MESSAGE);
        if (retour == 0) {
            printf("Le serveur s'est déconnecté.\n");
            return;
        }
        if (retour == -1)
            return;

        if (strcmp(messageRecu, "1wins") == 0) {
            printf("Vous avez coulé toute la flotte du serveur : vous avez GAGNÉ (1wins) !\n");
            return;
        }

        /* "continue E3" : le serveur a tiré en E3 */
        if (strncmp(messageRecu, "continue ", 9) != 0
            || !convertir_case(messageRecu + 9, &ligne, &colonne)) {
            fprintf(stderr, "Message inattendu du serveur : \"%s\"\n", messageRecu);
            return;
        }
        if (recevoir_tir(bateaux, ligne, colonne))
            printf("Le serveur a tiré en %s : TOUCHÉ !\n", messageRecu + 9);
        else
            printf("Le serveur a tiré en %s : à l'eau.\n", messageRecu + 9);
        afficher_grilles(bateaux, tirs);
    }
}

/* ------------------------------------------------------------------ */
/*  Programme principal                                                */
/* ------------------------------------------------------------------ */

int main(int argc, char *argv[])
{
    int descripteurSocket, port;
    char messageRecu[LG_MESSAGE];
    char bateaux[TAILLE][TAILLE];
    char tirs[TAILLE][TAILLE];

    if (argc != 3) {
        printf("USAGE : %s ip port\n", argv[0]);
        printf("Exemple en local : %s 127.0.0.1 5000\n", argv[0]);
        exit(EXIT_FAILURE);
    }
    port = atoi(argv[2]);
    if (port <= 0 || port > 65535) {
        fprintf(stderr, "Port invalide : %s\n", argv[2]);
        exit(EXIT_FAILURE);
    }
    srand(time(NULL));

    descripteurSocket = connexion_serveur(argv[1], port);
    if (descripteurSocket == -1)
        exit(EXIT_FAILURE);

    /* Attente du message "start" */
    printf("Attente du message \"start\" du serveur...\n");
    if (recevoir_message(descripteurSocket, messageRecu, LG_MESSAGE) != 1
        || strcmp(messageRecu, "start") != 0) {
        fprintf(stderr, "Message \"start\" non reçu, arrêt du client.\n");
        close(descripteurSocket);
        exit(EXIT_FAILURE);
    }
    printf("La partie commence !\n");

    /* Placement des bateaux */
    initialiser_grille(bateaux, EAU);
    initialiser_grille(tirs, NON_TIRE);
    if (placer_flotte(bateaux, tirs)) {
        afficher_grilles(bateaux, tirs);
        jouer(descripteurSocket, bateaux, tirs);
    }

    close(descripteurSocket);
    printf("Client terminé.\n");
    return 0;
}
