/*
 * BNN_client_V0.c — Bataille Navale Net, version 0, programme CLIENT (joueur 1)
 *
 * SAÉ 3.01 C3 — Communications client/serveur par sockets TCP/IP
 * Groupe : Nolan, Gabin, Kevin, Gabriel
 *
 * Rôle du client (voir organigramme_V0.pdf) :
 *   1. se connecte au serveur (socket + connect) ;
 *   2. attend le message "start" ;
 *   3. affiche la grille de tir vide (10 x 10, cases A1 à J10) ;
 *   4. boucle de jeu :
 *        - l'utilisateur saisit une case, le client l'envoie au serveur,
 *        - le client coche la case et affiche la grille,
 *        - le client attend la case jouée par le serveur et l'affiche.
 *   Pas de règles ni de fin de partie en V0 : on quitte avec Ctrl+C,
 *   ou automatiquement si le serveur se déconnecte.
 *
 * Protocole : chaque message est une chaîne de texte terminée par '\n'.
 *   serveur -> client : "start\n"
 *   client  -> serveur : la case jouée, ex. "B7\n"
 *   serveur -> client : la case jouée par le serveur, ex. "E3\n"
 *
 * Compilation : gcc -Wall -Wextra -g BNN_client_V0.c -o client_V0
 * Lancement   : ./client_V0 <ip_serveur> <port>     ex. ./client_V0 127.0.0.1 5000
 */

#include <stdio.h>
#include <stdlib.h>      /* exit, strtol */
#include <string.h>      /* memset, strcmp, strlen, strcspn */
#include <ctype.h>       /* toupper, isdigit */
#include <unistd.h>      /* close */
#include <sys/types.h>
#include <sys/socket.h>  /* socket, connect, send, recv */
#include <netinet/in.h>  /* struct sockaddr_in */
#include <arpa/inet.h>   /* htons, inet_pton */

#define LG_MESSAGE 256   /* taille maximale d'un message */
#define TAILLE     10    /* la grille fait TAILLE x TAILLE cases */
#define CASE_VIDE  '.'
#define CASE_TIREE 'X'

/* ------------------------------------------------------------------ */
/*  Communication réseau                                               */
/* ------------------------------------------------------------------ */

/*
 * Envoie un message suivi de '\n'.
 * TCP est un flux : send() peut n'envoyer qu'une partie des octets,
 * on boucle donc jusqu'à ce que tout soit parti.
 * Retour : 0 si tout est envoyé, -1 en cas d'erreur.
 */
int envoyer_message(int descripteurSocket, const char *message)
{
    char buffer[LG_MESSAGE];
    int longueur, envoyes, nb;

    /* On ajoute le '\n' qui marque la fin du message */
    longueur = snprintf(buffer, LG_MESSAGE, "%s\n", message);
    if (longueur < 0 || longueur >= LG_MESSAGE) {
        fprintf(stderr, "Message trop long\n");
        return -1;
    }

    envoyes = 0;
    while (envoyes < longueur) {
        /* MSG_NOSIGNAL : pas de signal SIGPIPE si l'autre côté est fermé */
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
 * Reçoit un message complet : lit octet par octet jusqu'au '\n'.
 * Le '\n' n'est pas copié dans message, qui est terminé par '\0'.
 * Retour : 1 si un message a été reçu,
 *          0 si l'autre programme s'est déconnecté,
 *         -1 en cas d'erreur.
 */
int recevoir_message(int descripteurSocket, char *message, int tailleMax)
{
    int i = 0, lus;
    char c;

    while (1) {
        lus = recv(descripteurSocket, &c, 1, 0);   /* appel bloquant */
        if (lus == -1) {
            perror("recv");
            return -1;
        }
        if (lus == 0) {          /* connexion fermée par le serveur */
            return 0;
        }
        if (c == '\n') {         /* fin du message */
            break;
        }
        if (i < tailleMax - 1) { /* on ignore ce qui dépasse la taille */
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

    /* Crée un socket de communication TCP/IPv4 */
    descripteurSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (descripteurSocket == -1) {
        perror("Erreur en créant le socket");
        return -1;
    }
    printf("Socket créé ! (%d)\n", descripteurSocket);

    /* Remplit la structure qui identifie le serveur distant */
    longueurAdresse = sizeof(sockaddrDistant);
    memset(&sockaddrDistant, 0x00, longueurAdresse);
    sockaddrDistant.sin_family = AF_INET;
    sockaddrDistant.sin_port = htons(port);            /* ordre réseau */
    if (inet_pton(AF_INET, ip, &sockaddrDistant.sin_addr) != 1) {
        fprintf(stderr, "Adresse IP invalide : %s\n", ip);
        close(descripteurSocket);
        return -1;
    }

    /* Demande de connexion au serveur */
    if (connect(descripteurSocket, (struct sockaddr *)&sockaddrDistant, longueurAdresse) == -1) {
        perror("Erreur de connexion avec le serveur");
        close(descripteurSocket);
        return -1;
    }
    printf("Connexion au serveur %s:%d réussie !\n", ip, port);
    return descripteurSocket;
}

/* ------------------------------------------------------------------ */
/*  Grille de tir                                                      */
/* ------------------------------------------------------------------ */

/* Met toutes les cases de la grille à CASE_VIDE */
void initialiser_grille(char grille[TAILLE][TAILLE])
{
    int ligne, colonne;
    for (ligne = 0; ligne < TAILLE; ligne++)
        for (colonne = 0; colonne < TAILLE; colonne++)
            grille[ligne][colonne] = CASE_VIDE;
}

/* Affiche la grille : colonnes A à J, lignes 1 à 10 */
void afficher_grille(char grille[TAILLE][TAILLE])
{
    int ligne, colonne;

    printf("\n    ");
    for (colonne = 0; colonne < TAILLE; colonne++)
        printf("%c ", 'A' + colonne);
    printf("\n");

    for (ligne = 0; ligne < TAILLE; ligne++) {
        printf("%3d ", ligne + 1);
        for (colonne = 0; colonne < TAILLE; colonne++)
            printf("%c ", grille[ligne][colonne]);
        printf("\n");
    }
    printf("\n");
}

/*
 * Convertit un texte du type "B7" en indices de la grille.
 * La lettre (A à J, minuscule acceptée) donne la colonne,
 * le nombre (1 à 10) donne la ligne.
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
        return 0;     /* caractères en trop ou numéro hors grille */

    *colonne = lettre - 'A';
    *ligne = (int)numero - 1;
    return 1;
}

/*
 * Demande une case au clavier jusqu'à obtenir une case valide
 * et pas encore jouée. La case est recopiée dans caseChoisie (ex. "B7").
 * Retour : 1 si une case a été saisie, 0 si l'entrée clavier est fermée (Ctrl+D).
 */
int saisir_case(char grille[TAILLE][TAILLE], char *caseChoisie, int *ligne, int *colonne)
{
    char saisie[LG_MESSAGE];

    while (1) {
        printf("Votre tir (ex. B7) : ");
        fflush(stdout);
        if (fgets(saisie, LG_MESSAGE, stdin) == NULL)
            return 0;
        saisie[strcspn(saisie, "\r\n")] = '\0';   /* enlève le retour à la ligne */

        if (!convertir_case(saisie, ligne, colonne)) {
            printf("Case invalide : lettre de A à J puis nombre de 1 à 10.\n");
        } else if (grille[*ligne][*colonne] != CASE_VIDE) {
            printf("Case déjà jouée, choisissez-en une autre.\n");
        } else {
            /* On renvoie la case écrite proprement (lettre en majuscule) */
            snprintf(caseChoisie, LG_MESSAGE, "%c%d", 'A' + *colonne, *ligne + 1);
            return 1;
        }
    }
}

/* ------------------------------------------------------------------ */
/*  Boucle de jeu                                                      */
/* ------------------------------------------------------------------ */

/*
 * Boucle de jeu : saisir, envoyer, cocher, attendre la case du serveur.
 * S'arrête si le serveur se déconnecte ou en cas d'erreur.
 */
void jouer(int descripteurSocket)
{
    char grille[TAILLE][TAILLE];
    char caseChoisie[LG_MESSAGE];
    char messageRecu[LG_MESSAGE];
    int ligne, colonne, retour;

    initialiser_grille(grille);
    afficher_grille(grille);

    while (1) {
        /* 1. Saisie d'une case valide */
        if (!saisir_case(grille, caseChoisie, &ligne, &colonne)) {
            printf("\nFin de la saisie.\n");
            return;
        }

        /* 2. Envoi de la case au serveur */
        if (envoyer_message(descripteurSocket, caseChoisie) == -1)
            return;
        printf("Case %s envoyée au serveur.\n", caseChoisie);

        /* 3. Mise à jour et affichage de la grille */
        grille[ligne][colonne] = CASE_TIREE;
        afficher_grille(grille);

        /* 4. Attente de la case jouée par le serveur */
        printf("Attente du tir du serveur...\n");
        retour = recevoir_message(descripteurSocket, messageRecu, LG_MESSAGE);
        if (retour == 0) {
            printf("Le serveur s'est déconnecté.\n");
            return;
        }
        if (retour == -1)
            return;

        /* 5. Affichage de la case du serveur, puis on boucle */
        printf("Le serveur a joué la case : %s\n\n", messageRecu);
    }
}

/* ------------------------------------------------------------------ */
/*  Programme principal                                                */
/* ------------------------------------------------------------------ */

int main(int argc, char *argv[])
{
    int descripteurSocket;
    int port;
    char messageRecu[LG_MESSAGE];

    /* Le client doit connaître l'IP et le port du serveur */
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

    /* Connexion au serveur */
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

    jouer(descripteurSocket);

    /* On ferme le socket avant de quitter */
    close(descripteurSocket);
    printf("Client terminé.\n");
    return 0;
}