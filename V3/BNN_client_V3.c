// BNN_client_V3.c - Bataille Navale Net, version 3 (Client joueur ou spectateur)
// SAE 3.01 - Groupe : Nolan, Gabin, Kevin, Gabriel
//
// Le meme programme sert aux joueurs et aux spectateurs : c'est le serveur qui decide.
// Joueur (comme en V2) : le serveur envoie "joueur 1" ou "joueur 2" puis "start". Le joueur 1 commence.
//   Mon tour     : j'envoie une case, je recois "hit" ou "miss",
//                  puis "continue <case>" (tir adverse) ou "Xwins" (fin de partie).
//   Tour adverse : apres "continue <case>", j'envoie "hit" ou "miss",
//                  puis ma case, ou "Xwins" (X = numero de l'adversaire) si j'ai perdu.
// Spectateur (nouveau en V3) : le serveur envoie "spectateur", puis "tir N B7",
//   "resultat N hit" ou "resultat N miss", et "Xwins" a la fin. Il ne joue pas.
//   S'il y a deja trop de spectateurs, le serveur envoie "complet".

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

// Affiche deux grilles cote a cote sous leurs titres
void afficher_deux_grilles(const char *titres, char gauche[TAILLE][TAILLE], char droite[TAILLE][TAILLE])
{
    int i, j;

    printf("\n%s\n    ", titres);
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
            printf("%c ", gauche[i][j]);
        }
        printf("   %3d ", i + 1);
        for (j = 0; j < TAILLE; j++) {
            printf("%c ", droite[i][j]);
        }
        printf("\n");
    }
}

// Affiche cote a cote la grille des bateaux du joueur et sa grille de tirs
void afficher_grilles(char bateaux[TAILLE][TAILLE], char tirs[TAILLE][TAILLE])
{
    afficher_deux_grilles("       Mes bateaux                 Mes tirs", bateaux, tirs);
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

// Applique le tir adverse sur notre grille des bateaux (1 = touche, 0 = eau)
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

// Indique si le message est une fin de partie ("1wins" ou "2wins")
int est_victoire(const char *message)
{
    return strcmp(message, "1wins") == 0 || strcmp(message, "2wins") == 0;
}

// Affiche le resultat de la partie a partir du message "Xwins"
void afficher_fin(const char *message, int numero)
{
    char monMessage[LG_MESSAGE];

    snprintf(monMessage, LG_MESSAGE, "%dwins", numero);
    if (strcmp(message, monMessage) == 0) {
        printf("Vous avez GAGNE (%s) !\n", message);
    } else {
        printf("Vous avez PERDU (%s).\n", message);
    }
}

// Mon tour : verifie la defaite, envoie une case et recoit "hit" ou "miss"
// Retourne 1 si la partie continue, 0 si elle est finie
int jouer_mon_tir(int descripteurSocket, char bateaux[TAILLE][TAILLE], char tirs[TAILLE][TAILLE], int numero)
{
    char caseChoisie[LG_MESSAGE];
    char messageRecu[LG_MESSAGE];
    int ligne, colonne, retour;

    // 1. Si tous mes bateaux sont coules, j'annonce la victoire de l'adversaire
    if (cases_bateau_restantes(bateaux) == 0) {
        snprintf(caseChoisie, LG_MESSAGE, "%dwins", 3 - numero);
        envoyer_message(descripteurSocket, caseChoisie);
        printf("Tous vos bateaux sont coules : vous avez PERDU (%s).\n", caseChoisie);
        return 0;
    }

    // 2. Saisie et envoi de la case visee
    if (!saisir_case(tirs, caseChoisie, &ligne, &colonne)) {
        printf("\nFin de la saisie.\n");
        return 0;
    }
    if (envoyer_message(descripteurSocket, caseChoisie) == -1) {
        return 0;
    }

    // 3. Reception du resultat du tir ("hit" ou "miss"), ou d'une fin de partie
    printf("Attente du resultat du tir...\n");
    retour = recevoir_message(descripteurSocket, messageRecu, LG_MESSAGE);
    if (retour == 0) {
        printf("Le serveur s'est deconnecte.\n");
        return 0;
    }
    if (retour == -1) {
        return 0;
    }

    if (strcmp(messageRecu, RESULTAT_TOUCHE) == 0) {
        tirs[ligne][colonne] = TIRE;
        printf("Votre tir en %s : TOUCHE !\n", caseChoisie);
    } else if (strcmp(messageRecu, RESULTAT_RATE) == 0) {
        tirs[ligne][colonne] = RATE;
        printf("Votre tir en %s : a l'eau.\n", caseChoisie);
    } else if (est_victoire(messageRecu)) {
        afficher_fin(messageRecu, numero);
        return 0;
    } else {
        fprintf(stderr, "Resultat inattendu : \"%s\"\n", messageRecu);
        return 0;
    }
    afficher_grilles(bateaux, tirs);
    return 1;
}

// Tour adverse : attend "continue <case>" et prepare le resultat a renvoyer
// Retourne 1 si la partie continue, 0 si elle est finie
int attendre_tir_adverse(int descripteurSocket, char bateaux[TAILLE][TAILLE], char tirs[TAILLE][TAILLE], int numero, char *resultat)
{
    char messageRecu[LG_MESSAGE];
    int ligne, colonne, retour;

    printf("Attente du tir de l'adversaire...\n");
    retour = recevoir_message(descripteurSocket, messageRecu, LG_MESSAGE);
    if (retour == 0) {
        printf("Le serveur s'est deconnecte.\n");
        return 0;
    }
    if (retour == -1) {
        return 0;
    }

    if (est_victoire(messageRecu)) {
        afficher_fin(messageRecu, numero);
        return 0;
    }

    if (strncmp(messageRecu, "continue ", 9) != 0 || !convertir_case(messageRecu + 9, &ligne, &colonne)) {
        fprintf(stderr, "Message inattendu : \"%s\"\n", messageRecu);
        return 0;
    }

    if (recevoir_tir(bateaux, ligne, colonne)) {
        strcpy(resultat, RESULTAT_TOUCHE);
        printf("L'adversaire a tire en %s : TOUCHE !\n", messageRecu + 9);
    } else {
        strcpy(resultat, RESULTAT_RATE);
        printf("L'adversaire a tire en %s : a l'eau.\n", messageRecu + 9);
    }
    afficher_grilles(bateaux, tirs);
    return 1;
}

// Boucle principale : le joueur 1 tire en premier, le joueur 2 commence par attendre
void jouer(int descripteurSocket, char bateaux[TAILLE][TAILLE], char tirs[TAILLE][TAILLE], int numero)
{
    char resultat[LG_MESSAGE];
    int doitTirer = (numero == 1);
    int resultatAEnvoyer = 0;

    while (1) {
        if (doitTirer) {
            // Je renvoie d'abord le resultat du dernier tir adverse (sauf au 1er tour)
            if (resultatAEnvoyer && envoyer_message(descripteurSocket, resultat) == -1) {
                return;
            }
            if (!jouer_mon_tir(descripteurSocket, bateaux, tirs, numero)) {
                return;
            }
        }
        doitTirer = 1;

        if (!attendre_tir_adverse(descripteurSocket, bateaux, tirs, numero, resultat)) {
            return;
        }
        resultatAEnvoyer = 1;
    }
}

// Spectateur : affiche les tirs des deux joueurs jusqu'a la fin de la partie
void regarder_partie(int descripteurSocket)
{
    char tirs[2][TAILLE][TAILLE];      // tirs[0] : tirs du joueur 1, tirs[1] : tirs du joueur 2
    int dernierTir[2][2];              // derniere case visee par chaque joueur (ligne, colonne)
    char messageRecu[LG_MESSAGE];
    char texteCase[LG_MESSAGE];
    char texteResultat[LG_MESSAGE];
    int n, ligne, colonne, retour;

    initialiser_grille(tirs[0], NON_TIRE);
    initialiser_grille(tirs[1], NON_TIRE);
    dernierTir[0][0] = -1;
    dernierTir[1][0] = -1;
    printf("Vous etes spectateur : vous voyez les tirs des deux joueurs.\n");

    while (1) {
        retour = recevoir_message(descripteurSocket, messageRecu, LG_MESSAGE);
        if (retour == 0) {
            printf("Le serveur s'est deconnecte.\n");
            return;
        }
        if (retour == -1) {
            return;
        }

        if (est_victoire(messageRecu)) {
            printf("Fin de la partie : le joueur %c a gagne (%s).\n", messageRecu[0], messageRecu);
            return;
        }

        if (sscanf(messageRecu, "tir %d %3s", &n, texteCase) == 2 && (n == 1 || n == 2)
            && convertir_case(texteCase, &ligne, &colonne)) {
            // On retient la case visee, le resultat arrive juste apres
            dernierTir[n - 1][0] = ligne;
            dernierTir[n - 1][1] = colonne;
            printf("Le joueur %d tire en %s.\n", n, texteCase);
        } else if (sscanf(messageRecu, "resultat %d %4s", &n, texteResultat) == 2 && (n == 1 || n == 2)
                   && dernierTir[n - 1][0] != -1) {
            ligne = dernierTir[n - 1][0];
            colonne = dernierTir[n - 1][1];
            if (strcmp(texteResultat, RESULTAT_TOUCHE) == 0) {
                tirs[n - 1][ligne][colonne] = TIRE;
                printf("Tir du joueur %d en %c%d : TOUCHE !\n", n, 'A' + colonne, ligne + 1);
            } else {
                tirs[n - 1][ligne][colonne] = RATE;
                printf("Tir du joueur %d en %c%d : a l'eau.\n", n, 'A' + colonne, ligne + 1);
            }
            afficher_deux_grilles("    Tirs du joueur 1 (sur J2)   Tirs du joueur 2 (sur J1)", tirs[0], tirs[1]);
            printf("\n");
        } else {
            fprintf(stderr, "Message inattendu : \"%s\"\n", messageRecu);
        }
    }
}

int main(int argc, char *argv[])
{
    int descripteurSocket, port, numero;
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

    // getpid() : deux clients lances dans la meme seconde n'ont pas la meme flotte
    srand(time(NULL) ^ getpid());

    descripteurSocket = connexion_serveur(argv[1], port);
    if (descripteurSocket == -1) {
        return 1;
    }

    // Le serveur nous indique si l'on joue ("joueur N") ou si l'on regarde ("spectateur")
    printf("Attente du role donne par le serveur...\n");
    if (recevoir_message(descripteurSocket, messageRecu, LG_MESSAGE) != 1) {
        fprintf(stderr, "Aucun role recu, arret du client.\n");
        close(descripteurSocket);
        return 1;
    }
    if (strcmp(messageRecu, "complet") == 0) {
        printf("Le serveur n'accepte plus de spectateurs, reessayez plus tard.\n");
        close(descripteurSocket);
        return 0;
    }
    if (strcmp(messageRecu, "spectateur") == 0) {
        regarder_partie(descripteurSocket);
        close(descripteurSocket);
        printf("Client termine.\n");
        return 0;
    }
    if (sscanf(messageRecu, "joueur %d", &numero) != 1 || (numero != 1 && numero != 2)) {
        fprintf(stderr, "Role inconnu : \"%s\", arret du client.\n", messageRecu);
        close(descripteurSocket);
        return 1;
    }
    printf("Vous etes le joueur %d.\n", numero);

    // Attente du deuxieme joueur : le serveur envoie "start" quand les deux sont connectes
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
        jouer(descripteurSocket, bateaux, tirs, numero);
    }

    close(descripteurSocket);
    printf("Client termine.\n");
    return 0;
}
