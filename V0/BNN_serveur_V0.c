/*
 * BNN_serveur_V0.c — Bataille Navale Net, version 0, programme SERVEUR (joueur 2)
 *
 * SAÉ 3.01 C3 — Communications client/serveur par sockets TCP/IP
 * Groupe : Nolan, Gabin, Kevin, Gabriel
 *
 * Rôle du serveur (voir organigramme_V0.pdf) :
 *   1. crée le socket d'écoute (socket + setsockopt + bind + listen) sur le port 5000 ;
 *   2. boucle infinie : attend un client (accept) ;
 *   3. envoie "start" au client ;
 *   4. boucle de jeu :
 *        - attend la case jouée par le client et l'affiche,
 *        - tire une case au hasard (jamais deux fois la même) et l'envoie au client ;
 *   5. si le client se déconnecte : ferme socketDialogue et retourne à l'étape 2.
 *   Le serveur ne s'arrête jamais (Ctrl+C pour l'arrêter).
 *
 * Protocole : chaque message est une chaîne de texte terminée par '\n'.
 *   serveur -> client : "start\n"
 *   client  -> serveur : la case jouée, ex. "B7\n"
 *   serveur -> client : la case jouée par le serveur, ex. "E3\n"
 *
 * Compilation : gcc -Wall -Wextra -g BNN_serveur_V0.c -o serveur_V0
 * Lancement   : ./serveur_V0
 */

#include <stdio.h>
#include <stdlib.h>      /* exit, rand, srand */
#include <string.h>      /* memset */
#include <time.h>        /* time (pour srand) */
#include <unistd.h>      /* close */
#include <sys/types.h>
#include <sys/socket.h>  /* socket, setsockopt, bind, listen, accept, send, recv */
#include <netinet/in.h>  /* struct sockaddr_in, INADDR_ANY */
#include <arpa/inet.h>   /* htons, htonl, inet_ntoa */

#define PORT       5000  /* port d'écoute du serveur */
#define LG_MESSAGE 256   /* taille maximale d'un message */
#define TAILLE     10    /* la grille fait TAILLE x TAILLE cases */

/* ------------------------------------------------------------------ */
/*  Communication réseau                                               */
/* ------------------------------------------------------------------ */

/*
 * Envoie un message suivi de '\n'.
 * TCP est un flux : send() peut n'envoyer qu'une partie des octets,
 * on boucle donc jusqu'à ce que tout soit parti.
 * Retour : 0 si tout est envoyé, -1 en cas d'erreur.
 */
int envoyer_message(int socketDialogue, const char *message)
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
        /* MSG_NOSIGNAL : si le client est parti, send renvoie -1
           au lieu de tuer le serveur avec le signal SIGPIPE */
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
 * Reçoit un message complet : lit octet par octet jusqu'au '\n'.
 * Le '\n' n'est pas copié dans message, qui est terminé par '\0'.
 * Retour : 1 si un message a été reçu,
 *          0 si le client s'est déconnecté,
 *         -1 en cas d'erreur.
 */
int recevoir_message(int socketDialogue, char *message, int tailleMax)
{
    int i = 0, lus;
    char c;

    while (1) {
        lus = recv(socketDialogue, &c, 1, 0);   /* appel bloquant */
        if (lus == -1) {
            perror("recv");
            return -1;
        }
        if (lus == 0) {          /* connexion fermée par le client */
            return 0;
        }
        if (c == '\n') {         /* fin du message */
            break;
        }
        if (c != '\r' && i < tailleMax - 1) {   /* '\r' ignoré (tests avec nc) */
            message[i] = c;
            i++;
        }
    }
    message[i] = '\0';
    return 1;
}

/*
 * Crée le socket d'écoute du serveur sur le port PORT.
 * Retour : le descripteur du socket d'écoute, ou -1 en cas d'erreur.
 */
int creer_socket_ecoute(void)
{
    int socketEcoute;
    int option = 1;
    struct sockaddr_in pointDeRencontreLocal;
    socklen_t longueurAdresse;

    /* Crée un socket de communication TCP/IPv4 */
    socketEcoute = socket(AF_INET, SOCK_STREAM, 0);
    if (socketEcoute < 0) {
        perror("socket");
        return -1;
    }
    printf("Socket créé avec succès ! (%d)\n", socketEcoute);

    /* SO_REUSEADDR : permet de relancer le serveur tout de suite
       sans l'erreur "Address already in use" */
    if (setsockopt(socketEcoute, SOL_SOCKET, SO_REUSEADDR, &option, sizeof(option)) < 0) {
        perror("setsockopt");
        close(socketEcoute);
        return -1;
    }

    /* Adresse locale : toutes les interfaces, port PORT */
    longueurAdresse = sizeof(pointDeRencontreLocal);
    memset(&pointDeRencontreLocal, 0x00, longueurAdresse);
    pointDeRencontreLocal.sin_family = AF_INET;
    pointDeRencontreLocal.sin_addr.s_addr = htonl(INADDR_ANY);
    pointDeRencontreLocal.sin_port = htons(PORT);

    /* Attache le socket à l'adresse locale */
    if (bind(socketEcoute, (struct sockaddr *)&pointDeRencontreLocal, longueurAdresse) < 0) {
        perror("bind");
        close(socketEcoute);
        return -1;
    }
    printf("Socket attachée avec succès au port %d !\n", PORT);

    /* File d'attente de 5 demandes de connexion */
    if (listen(socketEcoute, 5) < 0) {
        perror("listen");
        close(socketEcoute);
        return -1;
    }
    printf("Socket placée en écoute passive ...\n");
    return socketEcoute;
}

/* ------------------------------------------------------------------ */
/*  Jeu                                                                */
/* ------------------------------------------------------------------ */

/*
 * Tire au hasard une case pas encore tirée, la marque dans dejaTire
 * et l'écrit dans caseTiree (ex. "E3").
 * On compte les cases libres puis on en choisit une au hasard :
 * pas de boucle infinie même si presque tout est déjà tiré.
 * Retour : 1 si une case a été tirée, 0 si toutes les cases sont déjà tirées.
 */
int tirer_case(int dejaTire[TAILLE][TAILLE], char *caseTiree)
{
    int ligne, colonne, nbLibres = 0, choix;

    for (ligne = 0; ligne < TAILLE; ligne++)
        for (colonne = 0; colonne < TAILLE; colonne++)
            if (!dejaTire[ligne][colonne])
                nbLibres++;

    if (nbLibres == 0)
        return 0;

    choix = rand() % nbLibres;   /* numéro de la case libre choisie */
    for (ligne = 0; ligne < TAILLE; ligne++) {
        for (colonne = 0; colonne < TAILLE; colonne++) {
            if (!dejaTire[ligne][colonne]) {
                if (choix == 0) {
                    dejaTire[ligne][colonne] = 1;
                    /* lettre = colonne (A à J), nombre = ligne (1 à 10) */
                    snprintf(caseTiree, LG_MESSAGE, "%c%d", 'A' + colonne, ligne + 1);
                    return 1;
                }
                choix--;
            }
        }
    }
    return 0;
}

/*
 * Gère la partie avec un client connecté : envoie "start" puis
 * boucle (recevoir la case du client, l'afficher, tirer une case, l'envoyer).
 * Revient quand le client se déconnecte ou en cas d'erreur.
 */
void gerer_client(int socketDialogue)
{
    int dejaTire[TAILLE][TAILLE];
    char messageRecu[LG_MESSAGE];
    char caseTiree[LG_MESSAGE];
    int retour;

    /* Nouvelle partie : aucune case n'a encore été tirée */
    memset(dejaTire, 0, sizeof(dejaTire));

    /* Le serveur indique que la partie peut commencer */
    if (envoyer_message(socketDialogue, "start") == -1)
        return;
    printf("Message \"start\" envoyé.\n");

    while (1) {
        /* 1. Attente de la case jouée par le client */
        retour = recevoir_message(socketDialogue, messageRecu, LG_MESSAGE);
        if (retour == 0) {
            printf("Le client s'est déconnecté.\n");
            return;
        }
        if (retour == -1)
            return;

        /* 2. Affichage de la case reçue */
        printf("Le client a joué la case : %s\n", messageRecu);

        /* 3. Tirage d'une case au hasard */
        if (!tirer_case(dejaTire, caseTiree)) {
            printf("Toutes les cases ont été tirées.\n");
            return;
        }

        /* 4. Envoi de la case au client, puis on boucle */
        if (envoyer_message(socketDialogue, caseTiree) == -1)
            return;
        printf("Le serveur joue la case : %s\n\n", caseTiree);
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

    srand(time(NULL));   /* initialise le générateur de nombres aléatoires */

    socketEcoute = creer_socket_ecoute();
    if (socketEcoute == -1)
        exit(EXIT_FAILURE);

    /* Boucle d'attente de connexion : un serveur ne s'arrête jamais */
    while (1) {
        printf("Attente d'une demande de connexion (quitter avec Ctrl-C)\n\n");

        longueurAdresse = sizeof(pointDeRencontreDistant);
        socketDialogue = accept(socketEcoute, (struct sockaddr *)&pointDeRencontreDistant,
                                &longueurAdresse);   /* appel bloquant */
        if (socketDialogue < 0) {
            perror("accept");
            continue;       /* on ne quitte pas : on attend le client suivant */
        }
        printf("Client connecté : %s:%d\n", inet_ntoa(pointDeRencontreDistant.sin_addr),
               ntohs(pointDeRencontreDistant.sin_port));

        gerer_client(socketDialogue);

        /* Fin de la partie avec ce client : on ferme son socket */
        close(socketDialogue);
        printf("Socket du client fermé.\n\n");
    }

    /* Jamais atteint (boucle infinie), mais on ferme proprement par principe */
    close(socketEcoute);
    return 0;
}
