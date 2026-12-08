// BNN_client_V0.c - Bataille Navale Net, version 0 (Client)
// SAE 3.01 - Groupe : Nolan, Gabin, Kevin, Gabriel

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define LG_MESSAGE 256
#define TAILLE 10
#define CASE_VIDE '.'
#define CASE_TIREE 'X'

// Envoie une chaine suivie de '\n' en bouclant tant que tout n'est pas envoye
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
        if (i < tailleMax - 1) {
            message[i] = c;
            i++;
        }
    }
    message[i] = '\0';
    return 1;
}

// Cree le socket TCP et etablit la connexion avec le serveur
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
    printf("Socket cree ! (%d)\n", descripteurSocket);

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

// Remplit toute la grille avec des cases vides '.'
void initialiser_grille(char grille[TAILLE][TAILLE])
{
    int i, j;
    for (i = 0; i < TAILLE; i++) {
        for (j = 0; j < TAILLE; j++) {
            grille[i][j] = CASE_VIDE;
        }
    }
}

// Affiche la grille 10x10 avec les colonnes A-J et les lignes 1-10
void afficher_grille(char grille[TAILLE][TAILLE])
{
    int i, j;

    printf("\n    ");
    for (j = 0; j < TAILLE; j++) {
        printf("%c ", 'A' + j);
    }
    printf("\n");

    for (i = 0; i < TAILLE; i++) {
        printf("%3d ", i + 1);
        for (j = 0; j < TAILLE; j++) {
            printf("%c ", grille[i][j]);
        }
        printf("\n");
    }
    printf("\n");
}

// Verifie et convertit une case (ex: "B7") en indices ligne/colonne (0 a 9)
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

// Demande une case au clavier jusqu'a ce qu'elle soit valide et non deja jouee
int saisir_case(char grille[TAILLE][TAILLE], char *caseChoisie, int *ligne, int *colonne)
{
    char saisie[LG_MESSAGE];

    while (1) {
        printf("Votre tir (ex. B7) : ");
        fflush(stdout);
        if (fgets(saisie, LG_MESSAGE, stdin) == NULL) {
            return 0;
        }
        // Supprime le retour a la ligne lu par fgets
        saisie[strcspn(saisie, "\r\n")] = '\0';

        if (!convertir_case(saisie, ligne, colonne)) {
            printf("Case invalide (A-J puis 1-10).\n");
        } else if (grille[*ligne][*colonne] != CASE_VIDE) {
            printf("Case deja jouee.\n");
        } else {
            // Formate proprement la case (ex: "b7" devient "B7")
            snprintf(caseChoisie, LG_MESSAGE, "%c%d", 'A' + *colonne, *ligne + 1);
            return 1;
        }
    }
}

// Boucle principale : saisie, envoi au serveur, mise a jour grille et reception du tir adverse
void jouer(int descripteurSocket)
{
    char grille[TAILLE][TAILLE];
    char caseChoisie[LG_MESSAGE];
    char messageRecu[LG_MESSAGE];
    int ligne, colonne, retour;

    initialiser_grille(grille);
    afficher_grille(grille);

    while (1) {
        if (!saisir_case(grille, caseChoisie, &ligne, &colonne)) {
            printf("\nFin de la saisie.\n");
            return;
        }

        if (envoyer_message(descripteurSocket, caseChoisie) == -1) {
            return;
        }
        printf("Case %s envoyee au serveur.\n", caseChoisie);

        // Coche la case tiree sur la grille locale
        grille[ligne][colonne] = CASE_TIREE;
        afficher_grille(grille);

        // Attend la case jouee par le serveur
        printf("Attente du tir du serveur...\n");
        retour = recevoir_message(descripteurSocket, messageRecu, LG_MESSAGE);
        if (retour == 0) {
            printf("Le serveur s'est deconnecte.\n");
            return;
        }
        if (retour == -1) {
            return;
        }

        printf("Le serveur a joue la case : %s\n\n", messageRecu);
    }
}

int main(int argc, char *argv[])
{
    int descripteurSocket;
    int port;
    char messageRecu[LG_MESSAGE];

    // Verification des arguments (IP et port)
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

    descripteurSocket = connexion_serveur(argv[1], port);
    if (descripteurSocket == -1) {
        return 1;
    }

    // Attente du top depart "start" envoye par le serveur
    printf("Attente du message \"start\" du serveur...\n");
    if (recevoir_message(descripteurSocket, messageRecu, LG_MESSAGE) != 1 || strcmp(messageRecu, "start") != 0) {
        fprintf(stderr, "Message \"start\" non recu, arret du client.\n");
        close(descripteurSocket);
        return 1;
    }
    printf("La partie commence !\n");

    jouer(descripteurSocket);

    close(descripteurSocket);
    printf("Client termine.\n");
    return 0;
}