// BNN_serveur_V3.c - Bataille Navale Net, version 3 (Serveur arbitre + spectateurs)
// SAE 3.01 - Groupe : Nolan, Gabin, Kevin, Gabriel
//
// Comme en V2 : les 2 premiers clients connectes jouent ("joueur 1", "joueur 2", "start"),
// le serveur transmet les cases ("continue <case>"), les resultats "hit"/"miss" et "Xwins".
// Nouveau en V3 : les clients qui se connectent pendant la partie sont spectateurs.
// Pendant qu'il attend un joueur, le serveur surveille aussi le socket d'ecoute avec select().
// Un spectateur recoit "spectateur", l'historique de la partie, puis en direct :
//   "tir N B7"           le joueur N tire en B7
//   "resultat N hit"     resultat du tir du joueur N ("hit" ou "miss")
//   "Xwins"              fin de partie, le joueur X gagne
// Au-dela de MAX_SPECTATEURS, le client recoit "complet" et la connexion est fermee.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/select.h>

#define PORT 5000
#define LG_MESSAGE 256
#define TAILLE 10

#define NON_TIRE '.'
#define TIRE 'X'
#define RESULTAT_TOUCHE "hit"
#define RESULTAT_RATE "miss"

#define MAX_SPECTATEURS 10
#define MAX_HISTORIQUE 400   // 2 joueurs x 100 cases x (tir + resultat)
#define LG_EVENEMENT 32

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

// Tout ce qui concerne la partie en cours
typedef struct {
    int joueurs[2];                                     // sockets des 2 joueurs
    int spectateurs[MAX_SPECTATEURS];                   // sockets des spectateurs
    int nbSpectateurs;
    char historique[MAX_HISTORIQUE][LG_EVENEMENT];      // evenements deja diffuses
    int nbHistorique;
} Partie;

// Accepte un client joueur et lui envoie son numero ("joueur 1" ou "joueur 2")
int accepter_joueur(int socketEcoute, int numero)
{
    int socketDialogue;
    struct sockaddr_in pointDeRencontreDistant;
    socklen_t longueurAdresse;
    char message[LG_MESSAGE];

    while (1) {
        longueurAdresse = sizeof(pointDeRencontreDistant);
        socketDialogue = accept(socketEcoute, (struct sockaddr *)&pointDeRencontreDistant, &longueurAdresse);
        if (socketDialogue < 0) {
            perror("accept");
            continue;
        }
        printf("Joueur %d connecte : %s:%d\n", numero, inet_ntoa(pointDeRencontreDistant.sin_addr), ntohs(pointDeRencontreDistant.sin_port));

        snprintf(message, LG_MESSAGE, "joueur %d", numero);
        if (envoyer_message(socketDialogue, message) == 0) {
            return socketDialogue;
        }
        // Le client est deja parti : on en attend un autre
        close(socketDialogue);
    }
}

// Accepte un spectateur pendant la partie : "spectateur" puis tout l'historique
void accepter_spectateur(int socketEcoute, Partie *partie)
{
    int socketDialogue, i;
    struct sockaddr_in pointDeRencontreDistant;
    socklen_t longueurAdresse = sizeof(pointDeRencontreDistant);

    socketDialogue = accept(socketEcoute, (struct sockaddr *)&pointDeRencontreDistant, &longueurAdresse);
    if (socketDialogue < 0) {
        perror("accept");
        return;
    }

    if (partie->nbSpectateurs == MAX_SPECTATEURS) {
        printf("Spectateur refuse (complet) : %s\n", inet_ntoa(pointDeRencontreDistant.sin_addr));
        envoyer_message(socketDialogue, "complet");
        close(socketDialogue);
        return;
    }

    if (envoyer_message(socketDialogue, "spectateur") == -1) {
        close(socketDialogue);
        return;
    }
    // Le spectateur rattrape la partie depuis le debut
    for (i = 0; i < partie->nbHistorique; i++) {
        if (envoyer_message(socketDialogue, partie->historique[i]) == -1) {
            close(socketDialogue);
            return;
        }
    }

    partie->spectateurs[partie->nbSpectateurs] = socketDialogue;
    partie->nbSpectateurs++;
    printf("Spectateur connecte : %s:%d (%d spectateur(s))\n", inet_ntoa(pointDeRencontreDistant.sin_addr), ntohs(pointDeRencontreDistant.sin_port), partie->nbSpectateurs);
}

// Envoie un evenement a tous les spectateurs et le garde dans l'historique
void diffuser(Partie *partie, const char *evenement)
{
    int i = 0;

    if (partie->nbHistorique < MAX_HISTORIQUE) {
        snprintf(partie->historique[partie->nbHistorique], LG_EVENEMENT, "%s", evenement);
        partie->nbHistorique++;
    }

    while (i < partie->nbSpectateurs) {
        if (envoyer_message(partie->spectateurs[i], evenement) == -1) {
            // Spectateur parti : on le remplace par le dernier de la liste
            printf("Spectateur deconnecte.\n");
            close(partie->spectateurs[i]);
            partie->nbSpectateurs--;
            partie->spectateurs[i] = partie->spectateurs[partie->nbSpectateurs];
        } else {
            i++;
        }
    }
}

// Attend un message du joueur d'indice joueur, en acceptant les spectateurs entre-temps
// Retourne comme recevoir_message : 1 = message recu, 0 = deconnexion, -1 = erreur
int attendre_message(int socketEcoute, Partie *partie, int joueur, char *message)
{
    fd_set lecture;
    int socketJoueur = partie->joueurs[joueur];
    int plusGrand = (socketEcoute > socketJoueur) ? socketEcoute : socketJoueur;

    while (1) {
        FD_ZERO(&lecture);
        FD_SET(socketEcoute, &lecture);
        FD_SET(socketJoueur, &lecture);

        // Bloque jusqu'a ce qu'un des deux sockets ait quelque chose a lire
        if (select(plusGrand + 1, &lecture, NULL, NULL, NULL) < 0) {
            perror("select");
            return -1;
        }

        if (FD_ISSET(socketEcoute, &lecture)) {
            accepter_spectateur(socketEcoute, partie);
        }
        if (FD_ISSET(socketJoueur, &lecture)) {
            return recevoir_message(socketJoueur, message, LG_MESSAGE);
        }
    }
}

// Envoie "Xwins" aux deux joueurs et aux spectateurs (gagnant = indice 0 ou 1)
void declarer_victoire(Partie *partie, int gagnant, const char *raison)
{
    char message[LG_MESSAGE];

    snprintf(message, LG_MESSAGE, "%dwins", gagnant + 1);
    printf("%s : le joueur %d gagne (%s).\n", raison, gagnant + 1, message);
    envoyer_message(partie->joueurs[0], message);
    envoyer_message(partie->joueurs[1], message);
    diffuser(partie, message);
}

// Indique si le message est "hit" ou "miss"
int est_resultat(const char *message)
{
    return strcmp(message, RESULTAT_TOUCHE) == 0 || strcmp(message, RESULTAT_RATE) == 0;
}

// Indique si le message est "Xwins" ou X est le numero du joueur d'indice adversaire
int est_victoire_de(const char *message, int adversaire)
{
    char attendu[LG_MESSAGE];

    snprintf(attendu, LG_MESSAGE, "%dwins", adversaire + 1);
    return strcmp(message, attendu) == 0;
}

// Gere une partie entre les deux joueurs connectes, avec ses spectateurs
void gerer_partie(int socketEcoute, Partie *partie)
{
    char casesJouees[2][TAILLE][TAILLE];   // cases deja jouees par chaque joueur
    char resultat[LG_MESSAGE];
    char messageRecu[LG_MESSAGE];
    char messageAEnvoyer[LG_MESSAGE];
    char evenement[LG_MESSAGE];
    int joueur = 0;          // indice (0 ou 1) du joueur dont on attend les messages
    int adversaire, ligne, colonne, retour;
    int premierTour = 1;

    // 1. Les deux joueurs sont la : la partie commence
    if (envoyer_message(partie->joueurs[0], "start") == -1 || envoyer_message(partie->joueurs[1], "start") == -1) {
        declarer_victoire(partie, 0, "Envoi de start impossible");
        return;
    }
    printf("Message \"start\" envoye aux deux joueurs.\n");
    initialiser_grille(casesJouees[0], NON_TIRE);
    initialiser_grille(casesJouees[1], NON_TIRE);

    while (1) {
        adversaire = 1 - joueur;

        // 2. Resultat du dernier tir de l'adversaire ("hit" ou "miss"), sauf au 1er tour,
        //    transmis aussitot a l'adversaire et diffuse aux spectateurs
        if (!premierTour) {
            retour = attendre_message(socketEcoute, partie, joueur, resultat);
            if (retour != 1) {
                declarer_victoire(partie, adversaire, "Joueur deconnecte");
                return;
            }
            if (!est_resultat(resultat)) {
                declarer_victoire(partie, adversaire, "Triche (resultat invalide)");
                return;
            }

            printf("Joueur %d -> joueur %d : \"%s\"\n", joueur + 1, adversaire + 1, resultat);
            if (envoyer_message(partie->joueurs[adversaire], resultat) == -1) {
                declarer_victoire(partie, joueur, "Joueur deconnecte");
                return;
            }
            snprintf(evenement, LG_MESSAGE, "resultat %d %s", adversaire + 1,
                     strcmp(resultat, RESULTAT_TOUCHE) == 0 ? RESULTAT_TOUCHE : RESULTAT_RATE);
            diffuser(partie, evenement);
        }

        // 3. Coup du joueur : une case, ou "Xwins" s'il n'a plus de bateaux
        retour = attendre_message(socketEcoute, partie, joueur, messageRecu);
        if (retour != 1) {
            declarer_victoire(partie, adversaire, "Joueur deconnecte");
            return;
        }

        if (est_victoire_de(messageRecu, adversaire)) {
            snprintf(messageAEnvoyer, LG_MESSAGE, "%s", messageRecu);
        } else if (convertir_case(messageRecu, &ligne, &colonne) && casesJouees[joueur][ligne][colonne] == NON_TIRE) {
            casesJouees[joueur][ligne][colonne] = TIRE;
            snprintf(messageAEnvoyer, LG_MESSAGE, "continue %c%d", 'A' + colonne, ligne + 1);
        } else {
            printf("Message refuse du joueur %d : \"%s\"\n", joueur + 1, messageRecu);
            declarer_victoire(partie, adversaire, "Triche (case invalide, deja jouee ou faux wins)");
            return;
        }

        // 4. Transmission du coup a l'adversaire, puis aux spectateurs
        printf("Joueur %d -> joueur %d : \"%s\"\n", joueur + 1, adversaire + 1, messageAEnvoyer);
        if (envoyer_message(partie->joueurs[adversaire], messageAEnvoyer) == -1) {
            declarer_victoire(partie, joueur, "Joueur deconnecte");
            return;
        }

        // 5. Fin de partie si c'etait "Xwins", sinon c'est a l'adversaire
        if (est_victoire_de(messageAEnvoyer, adversaire)) {
            diffuser(partie, messageAEnvoyer);
            printf("Fin de partie : le joueur %d gagne (%s).\n", adversaire + 1, messageAEnvoyer);
            return;
        }
        snprintf(evenement, LG_MESSAGE, "tir %d %s", joueur + 1, messageAEnvoyer + 9);
        diffuser(partie, evenement);

        joueur = adversaire;
        premierTour = 0;
    }
}

// Ferme les sockets des joueurs et des spectateurs a la fin de la partie
void fermer_partie(Partie *partie)
{
    int i;

    close(partie->joueurs[0]);
    close(partie->joueurs[1]);
    for (i = 0; i < partie->nbSpectateurs; i++) {
        close(partie->spectateurs[i]);
    }
    printf("Connexions fermees (2 joueurs, %d spectateur(s)).\n\n", partie->nbSpectateurs);
}

int main()
{
    int socketEcoute;
    Partie partie;

    socketEcoute = creer_socket_ecoute();
    if (socketEcoute == -1) {
        return 1;
    }

    // Le serveur reste actif en permanence et enchaine les parties
    while (1) {
        printf("En attente de 2 joueurs (Ctrl-C pour quitter)...\n\n");
        partie.nbSpectateurs = 0;
        partie.nbHistorique = 0;
        partie.joueurs[0] = accepter_joueur(socketEcoute, 1);
        partie.joueurs[1] = accepter_joueur(socketEcoute, 2);

        gerer_partie(socketEcoute, &partie);
        fermer_partie(&partie);
    }

    close(socketEcoute);
    return 0;
}
