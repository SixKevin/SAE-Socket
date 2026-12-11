// BNN_serveur_V4.c - Bataille Navale Net, version 4 (Serveur arbitre, parties simultanees)
// SAE 3.01 - Groupe : Nolan, Gabin, Kevin, Gabriel
//
// Chaque partie se deroule comme en V2 : le serveur ne joue pas, il relaie entre deux clients
// "joueur 1" / "joueur 2", "start", les cases ("continue <case>"), "hit" / "miss" et "Xwins".
// Nouveau en V4 : plusieurs parties en meme temps grace a fork().
// Le pere accepte 2 joueurs, cree un processus fils qui gere leur partie, puis attend
// aussitot les 2 joueurs suivants. Le fils se termine par exit() a la fin de sa partie,
// le pere recupere les fils termines avec waitpid() sur le signal SIGCHLD (pas de zombie).

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/wait.h>
#include <signal.h>

#define PORT 5000
#define LG_MESSAGE 256
#define TAILLE 10

#define NON_TIRE '.'
#define TIRE 'X'
#define RESULTAT_TOUCHE "hit"
#define RESULTAT_RATE "miss"

// Numero de la partie geree par ce processus (chaque fils a sa propre copie apres fork())
int numeroPartie = 0;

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

// Accepte un client et lui envoie son numero ("joueur 1" ou "joueur 2")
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
        printf("[Partie %d] Joueur %d connecte : %s:%d\n", numeroPartie, numero, inet_ntoa(pointDeRencontreDistant.sin_addr), ntohs(pointDeRencontreDistant.sin_port));

        snprintf(message, LG_MESSAGE, "joueur %d", numero);
        if (envoyer_message(socketDialogue, message) == 0) {
            return socketDialogue;
        }
        // Le client est deja parti : on en attend un autre
        close(socketDialogue);
    }
}

// Envoie "Xwins" aux deux joueurs (X = numero du gagnant, indice 0 ou 1)
void declarer_victoire(int sockets[2], int gagnant, const char *raison)
{
    char message[LG_MESSAGE];

    snprintf(message, LG_MESSAGE, "%dwins", gagnant + 1);
    printf("[Partie %d] %s : le joueur %d gagne (%s).\n", numeroPartie, raison, gagnant + 1, message);
    envoyer_message(sockets[0], message);
    envoyer_message(sockets[1], message);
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

// Gere une partie entre les deux joueurs connectes
void gerer_partie(int sockets[2])
{
    char casesJouees[2][TAILLE][TAILLE];   // cases deja jouees par chaque joueur
    char resultat[LG_MESSAGE];
    char messageRecu[LG_MESSAGE];
    char messageAEnvoyer[LG_MESSAGE];
    int joueur = 0;          // indice (0 ou 1) du joueur dont on attend les messages
    int adversaire, ligne, colonne, retour;
    int premierTour = 1;

    // 1. Les deux joueurs sont la : la partie commence
    if (envoyer_message(sockets[0], "start") == -1 || envoyer_message(sockets[1], "start") == -1) {
        declarer_victoire(sockets, 0, "Envoi de start impossible");
        return;
    }
    printf("[Partie %d] Message \"start\" envoye aux deux joueurs.\n", numeroPartie);
    initialiser_grille(casesJouees[0], NON_TIRE);
    initialiser_grille(casesJouees[1], NON_TIRE);

    while (1) {
        adversaire = 1 - joueur;

        // 2. Resultat du dernier tir de l'adversaire ("hit" ou "miss"), sauf au 1er tour,
        //    transmis aussitot a l'adversaire
        if (!premierTour) {
            retour = recevoir_message(sockets[joueur], resultat, LG_MESSAGE);
            if (retour != 1) {
                declarer_victoire(sockets, adversaire, "Joueur deconnecte");
                return;
            }
            if (!est_resultat(resultat)) {
                declarer_victoire(sockets, adversaire, "Triche (resultat invalide)");
                return;
            }

            // Transmis tout de suite : le tireur connait son resultat sans attendre le coup suivant
            printf("[Partie %d] Joueur %d -> joueur %d : \"%s\"\n", numeroPartie, joueur + 1, adversaire + 1, resultat);
            if (envoyer_message(sockets[adversaire], resultat) == -1) {
                declarer_victoire(sockets, joueur, "Joueur deconnecte");
                return;
            }
        }

        // 3. Coup du joueur : une case, ou "Xwins" s'il n'a plus de bateaux
        retour = recevoir_message(sockets[joueur], messageRecu, LG_MESSAGE);
        if (retour != 1) {
            declarer_victoire(sockets, adversaire, "Joueur deconnecte");
            return;
        }

        if (est_victoire_de(messageRecu, adversaire)) {
            snprintf(messageAEnvoyer, LG_MESSAGE, "%s", messageRecu);
        } else if (convertir_case(messageRecu, &ligne, &colonne) && casesJouees[joueur][ligne][colonne] == NON_TIRE) {
            casesJouees[joueur][ligne][colonne] = TIRE;
            snprintf(messageAEnvoyer, LG_MESSAGE, "continue %c%d", 'A' + colonne, ligne + 1);
        } else {
            printf("[Partie %d] Message refuse du joueur %d : \"%s\"\n", numeroPartie, joueur + 1, messageRecu);
            declarer_victoire(sockets, adversaire, "Triche (case invalide, deja jouee ou faux wins)");
            return;
        }

        // 4. Transmission du coup a l'adversaire
        printf("[Partie %d] Joueur %d -> joueur %d : \"%s\"\n", numeroPartie, joueur + 1, adversaire + 1, messageAEnvoyer);
        if (envoyer_message(sockets[adversaire], messageAEnvoyer) == -1) {
            declarer_victoire(sockets, joueur, "Joueur deconnecte");
            return;
        }

        // 5. Fin de partie si c'etait "Xwins", sinon c'est a l'adversaire
        if (est_victoire_de(messageAEnvoyer, adversaire)) {
            printf("[Partie %d] Fin de partie : le joueur %d gagne (%s).\n", numeroPartie, adversaire + 1, messageAEnvoyer);
            return;
        }
        joueur = adversaire;
        premierTour = 0;
    }
}

// Appelee automatiquement (signal SIGCHLD) quand un fils se termine :
// on le recupere avec waitpid() pour qu'il ne reste pas en processus zombie
void recuperer_fils_termines(int signal)
{
    (void)signal;
    while (waitpid(-1, NULL, WNOHANG) > 0) {
        // rien d'autre a faire : le fils est recupere
    }
}

// Installe le gestionnaire de SIGCHLD (SA_RESTART : accept() reprend apres le signal)
void installer_gestion_fils()
{
    struct sigaction action;

    memset(&action, 0, sizeof(action));
    action.sa_handler = recuperer_fils_termines;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESTART;
    if (sigaction(SIGCHLD, &action, NULL) < 0) {
        perror("sigaction");
    }
}

// Cree un processus fils qui gere la partie, le pere retourne aussitot
void lancer_partie(int socketEcoute, int sockets[2])
{
    pid_t pid;

    fflush(stdout);   // sinon le fils recopierait ce qui n'est pas encore affiche
    pid = fork();
    if (pid < 0) {
        perror("fork");
        declarer_victoire(sockets, 0, "Impossible de lancer la partie");
    } else if (pid == 0) {
        // Fils : il n'accepte pas de clients, il gere seulement sa partie
        close(socketEcoute);
        gerer_partie(sockets);
        close(sockets[0]);
        close(sockets[1]);
        printf("[Partie %d] Connexions fermees, fin du processus fils.\n", numeroPartie);
        exit(0);
    } else {
        printf("[Partie %d] Lancee dans le processus fils %d.\n\n", numeroPartie, (int)pid);
    }

    // Pere (ou echec du fork) : il n'utilise pas les sockets des joueurs
    close(sockets[0]);
    close(sockets[1]);
}

int main()
{
    int socketEcoute;
    int sockets[2];

    socketEcoute = creer_socket_ecoute();
    if (socketEcoute == -1) {
        return 1;
    }
    installer_gestion_fils();

    // Le pere reste actif en permanence et lance une partie tous les 2 joueurs
    while (1) {
        numeroPartie++;
        printf("En attente de 2 joueurs pour la partie %d (Ctrl-C pour quitter)...\n\n", numeroPartie);
        sockets[0] = accepter_joueur(socketEcoute, 1);
        sockets[1] = accepter_joueur(socketEcoute, 2);

        lancer_partie(socketEcoute, sockets);
    }

    close(socketEcoute);
    return 0;
}
