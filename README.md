# BNN — Bataille Navale Net

SAÉ 3.01 C3 — Communications client/serveur par sockets TCP/IP
BUT Informatique, semestre 3 — IUTLCO

**Groupe :** Nolan, Gabin, Kevin, Gabriel

## Présentation

Jeu de bataille navale en réseau, développé en **langage C** sous Linux, avec
l'API sockets (TCP, `AF_INET`, `SOCK_STREAM`), sans bibliothèque réseau de haut niveau.
Le projet est découpé en versions successives (V0 → V4, puis V34).

## Organisation du dépôt

```
SAE-Socket/
├── V0/    BNN_client_V0.c   BNN_serveur_V0.c   organigramme_V0.drawio / .pdf
├── V1/    BNN_client_V1.c   BNN_serveur_V1.c   organigramme_V1.drawio / .pdf
├── V2/    BNN_client_V2.c   BNN_serveur_V2.c   organigramme_V2.drawio / .pdf
├── V3/    BNN_client_V3.c   BNN_serveur_V3.c   organigramme_V3.drawio / .pdf
├── V4/    BNN_client_V4.c   BNN_serveur_V4.c   organigramme_V4.drawio / .pdf
├── V34/   BNN_client_V34.c  BNN_serveur_V34.c  organigramme_V34.drawio / .pdf
├── docs/  documents de référence (énoncé, cours)
├── README.md
└── .gitignore
```

- Chaque version est dans son propre dossier ; les fichiers d'une version
  précédente ne sont jamais modifiés (on duplique pour commencer la suivante).
- Le `.drawio` est la source de l'organigramme (app.diagrams.net), le `.pdf` le livrable.
- Les exécutables ne sont pas versionnés (voir `.gitignore`).

## Prérequis

- Ubuntu (22.04 ou 24.04)
- gcc, make (paquet `build-essential`), gdb, git, valgrind,
  netcat, pages de manuel (`manpages-dev`, `manpages-posix-dev`)

## Installation

```bash
sudo apt update
sudo apt install -y build-essential gdb git valgrind netcat-openbsd manpages-dev manpages-posix-dev
git clone https://github.com/SixKevin/SAE-Socket.git
cd SAE-Socket
```

## Compilation (exemple V0)

```bash
cd V0
gcc -Wall -Wextra -g BNN_serveur_V0.c -o serveur_V0
gcc -Wall -Wextra -g BNN_client_V0.c  -o client_V0
```

Remplacer `V0` par la version voulue (`V1`, `V2`, `V3`, `V4`, `V34`).

À partir de la V1, le **mode démo** (`-DMODE_DEMO=1`) remplace la flotte complète
(5, 4, 3, 3, 2) par 2 petits bateaux (3, 2) pour des parties courtes.
Le client et le serveur doivent être compilés dans le même mode.

```bash
gcc -Wall -Wextra -g -DMODE_DEMO=1 BNN_serveur_V1.c -o serveur_V1
gcc -Wall -Wextra -g -DMODE_DEMO=1 BNN_client_V1.c  -o client_V1
```

## Lancement

Ouvrir un terminal par programme (serveur d'abord).

```bash
# Terminal 1 : serveur (écoute sur le port 5000, défini par PORT dans le code)
./serveur_V0

# Terminal 2 : client (adresse IP du serveur, port)
./client_V0 127.0.0.1 5000
```

À partir de la V2, il faut **deux clients** : le 1er connecté est le joueur 1
(il commence), le 2e est le joueur 2. Le serveur V2 ne connaît pas les bateaux,
il se compile donc sans `-DMODE_DEMO` ; seuls les deux clients doivent être
compilés dans le même mode.

```bash
# Terminal 1 : serveur arbitre
./serveur_V2

# Terminaux 2 et 3 : joueur 1 puis joueur 2
./client_V2 127.0.0.1 5000
./client_V2 127.0.0.1 5000
```

En V3, tout client qui se connecte en plus des deux joueurs devient **spectateur**
(même programme `client_V3`) : il peut arriver à tout moment de la partie.

```bash
./serveur_V3                    # terminal 1
./client_V3 127.0.0.1 5000      # terminaux 2 et 3 : joueur 1 puis joueur 2
./client_V3 127.0.0.1 5000      # terminal 4 (et plus) : spectateur
```

En V4, le serveur accepte plusieurs parties en même temps : les clients sont associés
deux par deux dans l'ordre d'arrivée (1er + 2e = partie 1, 3e + 4e = partie 2…).

```bash
./serveur_V4                    # terminal 1
./client_V4 127.0.0.1 5000      # terminaux 2 et 3 : partie 1
./client_V4 127.0.0.1 5000      # terminaux 4 et 5 : partie 2
ps -ef | grep serveur_V4        # 1 processus père + 1 processus fils par partie en cours
```

Après chaque `git pull`, recompiler avant de relancer (sinon l'ancien exécutable tourne encore).

## Organigrammes

Réalisés avant le code sur https://app.diagrams.net (fichier `.drawio`),
puis exportés en PDF : Fichier > Exporter en > PDF.
Client à gauche, serveur à droite, messages réseau en flèches bleues pointillées.

## Vérification mémoire

```bash
valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes ./client_V0 127.0.0.1 5000
```

## Protocole de communication

- Connexion TCP (AF_INET, SOCK_STREAM), sur le modèle des exemples Moodle (docs/).
Le serveur écoute sur le port 5000 (#define PORT 5000) ; le client reçoit l'adresse IP et le port en arguments.
Chaque message est une chaîne de texte terminée par \n (256 octets maximum, LG_MESSAGE).
Envoi : boucle sur send() jusqu'à ce que tous les octets soient envoyés (option MSG_NOSIGNAL pour que le serveur ne s'arrête pas si un client se déconnecte).
Réception : lecture octet par octet jusqu'au \n. Si recv() renvoie 0, l'autre programme s'est déconnecté ; s'il renvoie -1, c'est une erreur.
Les messages de chaque version sont détaillés dans son organigramme.

| Version | Serveur → client | Client → serveur |
|---------|------------------|------------------|
| V0 | `start`, puis une case (`E3`) | une case (`B7`) |
| V1 | `start`, puis `hit`/`miss`, puis `continue E3` ou `1wins` | une case (`B7`) ou `2wins` |
| V2 | `joueur 1` ou `joueur 2`, `start`, puis `hit`/`miss` et `continue B7` ou `Xwins` relayés depuis l'adversaire | `hit`/`miss` (résultat du tir adverse), puis une case (`B7`) ou `Xwins` |
| V3 | joueurs : comme en V2 ; spectateurs : `spectateur` (ou `complet`), l'historique, puis `tir N B7`, `resultat N hit`/`resultat N miss`, `Xwins` | joueurs : comme en V2 ; spectateurs : rien |
| V4 | comme en V2 (le client ne sait pas que d'autres parties tournent en même temps) | comme en V2 |

En V1, après chaque tir du client, le serveur indique `hit` ou `miss` pour
mettre à jour sa grille des tirs. Il envoie ensuite `continue E3` avec son
propre tir, ou `1wins` si la flotte du serveur est coulée. Le client envoie
`2wins` quand tous ses bateaux sont coulés.

En V2, les deux joueurs sont des clients identiques et le serveur est l'arbitre :
- le tireur envoie une case ; le serveur la transmet à l'autre sous la forme `continue B7` ;
- le défenseur renvoie `hit` ou `miss`, que le serveur transmet **aussitôt** au tireur ;
- le défenseur joue ensuite sa case, ou envoie `Xwins` (X = numéro de l'adversaire)
  s'il n'a plus de bateaux ; le serveur relaie ce message au gagnant.

Le serveur contrôle le tour (il n'écoute que le joueur attendu) et le format des
messages. Une case invalide ou déjà jouée, un résultat autre que `hit`/`miss` ou un
faux `wins` est une triche : le serveur envoie la victoire de l'adversaire aux deux
joueurs. Si un joueur se déconnecte, l'autre gagne. Le serveur ne connaît pas les
bateaux : il ne peut pas vérifier qu'un `hit`/`miss` est vrai.

En V3, les deux premiers clients jouent comme en V2 et les suivants sont spectateurs
(10 au maximum, au-delà le serveur répond `complet` et ferme la connexion).
Pendant qu'il attend un joueur, le serveur surveille aussi le socket d'écoute avec
`select()` : un spectateur peut donc arriver à tout moment. Il reçoit `spectateur`,
puis tout l'historique de la partie pour la rattraper, puis les événements en direct
(`tir N B7` = le joueur N tire en B7, `resultat N hit` ou `resultat N miss`, et `Xwins`
à la fin). Le spectateur n'envoie rien ; il affiche les grilles de tirs des deux joueurs.
En fin de partie, le serveur ferme les sockets des joueurs et des spectateurs.

En V4, chaque partie se déroule comme en V2, mais le serveur en gère plusieurs à la fois
grâce à `fork()`. Le processus père accepte deux joueurs, leur envoie `joueur 1` et
`joueur 2`, puis crée un processus fils. Le fils ferme le socket d'écoute, gère la partie
et se termine par `exit(0)`. Le père ferme ses copies des deux sockets et attend aussitôt
les deux joueurs suivants. Quand un fils se termine, le père reçoit le signal `SIGCHLD`
et le récupère avec `waitpid()` : il ne reste pas de processus zombie. Chaque fils a sa
propre copie des variables (grilles, numéro de partie), donc les parties ne se mélangent pas.

## Fonctionnement des versions

| Version | Description | État |
|---------|-------------|------|
| V0  | Le client (joueur 1) joue contre le serveur (joueur 2). Grille de tir seule, pas de règles ni de fin de partie. Le serveur ne s'arrête jamais. | Terminée |
| V1  | Règles de la bataille navale : grille des bateaux + grille des tirs, fin de partie, messages `continue`, `1wins`, `2wins`. Placement manuel ou aléatoire côté client, aléatoire côté serveur. | Terminée |
| V2  | Deux clients joueurs, le serveur est l'arbitre (1er connecté = joueur 1, 2e = joueur 2). Résultats `hit`/`miss` relayés, triche et déconnexion détectées. | Terminée |
| V3  | V2 + clients supplémentaires spectateurs (observent sans jouer), acceptés à tout moment grâce à `select()`, avec historique de la partie. | Terminée |
| V4  | V2 + plusieurs parties simultanées sur le même serveur, un processus fils (`fork()`) par partie, fils récupérés avec `waitpid()` sur `SIGCHLD`. | Terminée |
| V34 | Fusion V3 + V4. | À faire |

## Travail en équipe (rotation par jalons)

| Version | Jalon 1 : organigramme | Jalon 2 : client | Jalon 3 : serveur | Jalon 4 : tests |
|---------|------------------------|------------------|-------------------|-----------------|
| V0  | Nolan | Gabin | Kevin | Gabriel |
| V1  | Gabin | Kevin | Gabriel | Nolan |
| V2  | Kevin | Gabriel | Nolan | Gabin |
| V3  | Gabriel | Nolan | Gabin | Kevin |
| V4  | Nolan | Gabin | Kevin | Gabriel |
| V34 | Gabin | Kevin | Gabriel | Nolan |

## Livrables (par version)

- `organigramme_Vx.pdf` : organigramme des communications client/serveur
- `BNN_client_Vx.c` et `BNN_serveur_Vx.c`, commentés

## Tests réalisés

### V0
- Compilation sans avertissement (`-Wall -Wextra`) du client et du serveur.
- Partie normale : envoi de cases, affichage des grilles, réponse aléatoire du serveur.
- Saisies invalides (`Z9`, `A11`) et cases déjà jouées refusées.
- Déconnexion du client : le serveur ferme `socketDialogue` et attend un nouveau client.
- Déconnexion du serveur : le client l'indique et se termine proprement.
- Deuxième client pendant une partie : mis en attente jusqu'à la fin de la première.
- Tests avec netcat en faux client et en faux serveur.
- Cas d'erreur : arguments manquants, port ou IP invalides, serveur absent.
- Valgrind : 0 erreur, aucune fuite mémoire.

### V1
- Compilation sans avertissement (`-Wall -Wextra`) du client et du serveur, en mode normal et en mode démo.
- Parties complètes en mode démo et en mode normal : victoires du client (`1wins`) et du serveur (`2wins`).
- Plusieurs parties d'affilée sur le même serveur : il ferme `socketDialogue` et attend le client suivant.
- Placement manuel : case invalide, sens autre que H/V, bateau hors grille ou qui chevauche un autre refusés.
- Placement aléatoire : flotte toujours complète, sans chevauchement.
- Tirs invalides (`zz`, `K3`, `A11`) et cases déjà jouées redemandés.
- Déconnexion du client (Ctrl+D ou arrêt en cours de partie) : le serveur l'indique et attend un nouveau client.
- Déconnexion du serveur ou message inattendu : le client l'indique et se termine proprement.
- Deuxième client pendant une partie : mis en attente, il joue quand la première partie est finie.
- Tests avec netcat en faux client : case invalide (`Z9`) refusée, `2wins` envoyé directement accepté.
- Résultat des tirs du client (`hit`/`miss`) envoyé par le serveur et affiché sur la grille des tirs.
- Valgrind (client et serveur) : 0 erreur, aucune fuite mémoire (seul le tampon de `printf` reste « still reachable » côté serveur, arrêté par Ctrl+C).

### V2
- Compilation sans avertissement (`-Wall -Wextra`) des deux programmes ; clients en mode normal et en mode démo.
- Parties complètes entre deux clients, en mode démo et en mode normal : victoires du joueur 1 (`1wins`) et du joueur 2 (`2wins`).
- Cohérence des résultats : en mode normal, le gagnant reçoit 17 `hit` (toute la flotte adverse).
- Le résultat `hit`/`miss` arrive au tireur immédiatement, sans attendre que l'adversaire ait joué.
- Plusieurs parties d'affilée : le serveur ferme les 2 sockets et attend 2 nouveaux joueurs.
- 3e client pendant une partie : mis en attente, il devient le joueur 1 de la partie suivante.
- Triche (faux client Python) : case invalide (`Z9`, `K42`), case déjà jouée, faux `1wins`, résultat invalide (`bof`) → l'adversaire gagne, les deux joueurs reçoivent `Xwins`.
- Abandon honnête (`2wins` envoyé par le joueur 1) relayé au joueur 2.
- Déconnexion d'un joueur (avant ou après son résultat) : l'autre reçoit sa victoire.
- Valgrind (deux clients et serveur) : 0 erreur, aucune fuite mémoire (seul le tampon de `printf` reste « still reachable » côté serveur, arrêté par Ctrl+C).

### V3
- Compilation sans avertissement (`-Wall -Wextra`) des deux programmes ; client en mode normal et en mode démo.
- Partie complète avec 2 joueurs et 3 spectateurs (dont un arrivé en cours de partie) : les spectateurs voient les mêmes résultats que les joueurs (17 `hit` sur 17 en mode normal) et le même gagnant.
- Spectateur arrivé en cours de partie : reçoit `spectateur`, l'historique exact (`tir 1 A1`, `resultat 1 miss`, `tir 2 B2`…), puis la suite en direct (scénario vérifié message par message).
- 10 spectateurs acceptés, le 11e reçoit `complet`.
- Spectateur qui part en cours de partie : détecté et retiré de la liste, la partie continue.
- Triche d'un joueur : `Xwins` envoyé aux deux joueurs et à tous les spectateurs.
- Plusieurs parties d'affilée : en fin de partie, tous les sockets sont fermés et le serveur attend 2 nouveaux joueurs.
- Deux clients lancés dans la même seconde n'ont plus la même flotte (`srand(time(NULL) ^ getpid())`).
- Valgrind (serveur et client spectateur) : 0 erreur, aucune fuite mémoire.

### V4
- Compilation sans avertissement (`-Wall -Wextra`) des deux programmes ; client en mode normal et en mode démo.
- 3 parties lancées en même temps : pendant le jeu, `ps` montre 1 processus père et 3 processus fils.
- Indépendance des parties : la partie 1 reste en pause 8 s au milieu d'un échange pendant que les parties 2 et 3 se jouent et se terminent avant elle.
- Chaque partie se termine normalement (victoire `1wins` ou `2wins`) ; une triche ou une déconnexion n'arrête que la partie concernée.
- Pas de processus zombie : après la fin des parties, plus aucun fils n'apparaît dans `ps`.
- Le père continue d'accepter de nouvelles paires de joueurs après la fin des parties.
- Valgrind (`--trace-children=yes`, père et 3 fils) : 0 erreur, aucune fuite mémoire.
