// BNN_serveur_V0.c - Bataille Navale Net, version 0 (Serveur)
// SAE 3.01 - Groupe : Nolan, Gabin, Kevin, Gabriel

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define PORT 5000
#define LG_MESSAGE 256
#define TAILLE 10

// Envoie une chaine suivie de '\n' en s'assurant que tout le buffer part bien sur le reseau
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
        // MSG_NOSIGNAL evite que le serveur crash si le client coupe brutalement la connexion
        nb = send(socketDialogue, buffer + envoyes, longueur - envoyes, MSG_NOSIGNAL);
        if (nb == -1) {
            perror("send");
            return -1;
        }
        envoyes += nb;
    }
    return 0;
}

// Lit un message octet par octet jusqu'a rencontrer '\n' (retourne 0 si deconnexion)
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
        // On ignore le '\r' au cas ou on teste avec netcat ou Windows
        if (c != '\r' && i < tailleMax - 1) {
            message[i] = c;
            i++;
        }
    }
    message[i] = '\0';
    return 1;
}

// Initialise le socket TCP du serveur, l'attache au port 5000 et le passe en ecoute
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
    printf("Socket cree avec succes ! (%d)\n", socketEcoute);

    // Permet de relancer le serveur immediatement sans attendre la liberation du port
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
    printf("Socket attachee avec succes au port %d !\n", PORT);

    if (listen(socketEcoute, 5) < 0) {
        perror("listen");
        close(socketEcoute);
        return -1;
    }
    printf("Socket placee en ecoute passive...\n");
    return socketEcoute;
}

// Tire au hasard une case pas encore jouee (ex: "E3") et la marque dans dejaTire
int tirer_case(int dejaTire[TAILLE][TAILLE], char *caseTiree)
{
    int i, j, nbLibres = 0, choix;

    // On compte d'abord les cases libres pour tirer un index valide
    for (i = 0; i < TAILLE; i++) {
        for (j = 0; j < TAILLE; j++) {
            if (!dejaTire[i][j]) {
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
            if (!dejaTire[i][j]) {
                if (choix == 0) {
                    dejaTire[i][j] = 1;
                    snprintf(caseTiree, LG_MESSAGE, "%c%d", 'A' + j, i + 1);
                    return 1;
                }
                choix--;
            }
        }
    }
    return 0;
}

// Gere les echanges avec un client jusqu'a sa deconnexion
void gerer_client(int socketDialogue)
{
    int dejaTire[TAILLE][TAILLE];
    char messageRecu[LG_MESSAGE];
    char caseTiree[LG_MESSAGE];
    int retour;

    memset(dejaTire, 0, sizeof(dejaTire));

    // Envoi du signal de depart au client
    if (envoyer_message(socketDialogue, "start") == -1) {
        return;
    }
    printf("Message \"start\" envoye.\n");

    while (1) {
        // Reception de la case jouee par le client
        retour = recevoir_message(socketDialogue, messageRecu, LG_MESSAGE);
        if (retour == 0) {
            printf("Client deconnecte.\n");
            return;
        }
        if (retour == -1) {
            return;
        }

        printf("Le client a joue la case : %s\n", messageRecu);

        // Tirage et envoi de la case du serveur
        if (!tirer_case(dejaTire, caseTiree)) {
            printf("Toutes les cases ont ete tirees.\n");
            return;
        }

        if (envoyer_message(socketDialogue, caseTiree) == -1) {
            return;
        }
        printf("Le serveur joue la case : %s\n\n", caseTiree);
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

    // Boucle infinie pour accepter les clients les uns apres les autres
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