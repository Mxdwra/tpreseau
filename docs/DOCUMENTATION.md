# Bloc-notes partagé en client/serveur TCP — Documentation V1

Master 1 MIAGE — Ingénierie des réseaux — Nantes Université — 2026/2027
Version 1 : **1 client / 1 serveur**. Langage C, sockets POSIX, TCP/IPv4, port 5050 par défaut.

## Sommaire

1. [Présentation](#1-présentation)
2. [Faire fonctionner l'application](#2-faire-fonctionner-lapplication)
3. [Architecture du code](#3-architecture-du-code)
4. [Les sockets et le choix de TCP](#4-les-sockets-et-le-choix-de-tcp)
5. [Séquence des appels système](#5-séquence-des-appels-système)
6. [Le tramage des messages](#6-le-tramage-des-messages)
7. [Le protocole applicatif](#7-le-protocole-applicatif)
8. [Fonctionnement du serveur](#8-fonctionnement-du-serveur)
9. [Fonctionnement du client](#9-fonctionnement-du-client)
10. [Robustesse](#10-robustesse)
11. [Jeux d'essais](#11-jeux-dessais)
12. [Limites et version multi-clients](#12-limites-et-version-multi-clients)

---

## 1. Présentation

Un **serveur** détient un document texte composé de lignes et le sauvegarde dans un fichier sur son disque. Un **client** se connecte par le réseau, s'identifie avec un pseudo, puis peut **ajouter**, **modifier** et **supprimer** des lignes.

Le client ne possède jamais le document : il envoie des *requêtes*, le serveur les exécute, met à jour le fichier et renvoie une *réponse*. Le serveur est la seule autorité : il vérifie chaque demande et peut la refuser.

```
 Machine A                      connexion TCP, port 5050                Machine B
+-------------+   requêtes (trames)  --------------------->   +----------------+    +--------------+
|  ./client   |                                               |   ./serveur    |--->| document.txt |
|  menu       |   <---------------------  réponses (trames)   |                |    +--------------+
+-------------+                                               +----------------+
```

---

## 2. Faire fonctionner l'application

### Étape 0 — Prérequis

Linux ou macOS avec un compilateur C et `make` (Linux : paquet `build-essential` ; macOS : `xcode-select --install`).

```bash
cc --version
make --version
```

### Étape 1 — Compiler

Dans le dossier du projet (celui qui contient `Makefile`) :

```bash
make
```

Cela produit deux exécutables : `serveur` et `client`. `make clean` les supprime.

Sans `make`, compilation à la main (les deux programmes partagent `protocole.c`) :

```bash
cc -std=c11 -Wall -o serveur server.c document.c protocole.c
```

```bash
cc -std=c11 -Wall -o client client.c protocole.c
```

Sous CLion, `CMakeLists.txt` définit les cibles `serveur` et `client`.

### Étape 2 — Lancer le serveur (toujours en premier)

```bash
./serveur
```

Variantes : `./serveur 6000` (autre port), `./serveur 6000 notes.txt` (autre port et autre fichier).

- Premier lancement : `Fichier document.txt cree`
- Lancements suivants : `Fichier document.txt charge (n lignes)`
- Puis : `En ecoute sur le port 5050` (arrêt : Ctrl+C)

Ce terminal reste occupé par le serveur ; il affiche le journal des échanges.

### Étape 3 — Lancer le client (dans un autre terminal)

**Sur la même machine :**

```bash
./client 127.0.0.1
```

(ou `./client 127.0.0.1 6000` si le serveur utilise un autre port)

**Sur deux machines de la salle :** sur la machine du serveur, récupérer son IP (`hostname -I` sous Linux, `ipconfig getifaddr en0` sous macOS), lancer `./serveur`, puis sur l'autre machine :

```bash
./client 172.20.3.14
```

(remplacer par l'IP ou le nom réel de la machine du serveur)

Le client demande un pseudo (1 à 16 caractères : lettres, chiffres, `_` ou `-`), affiche le document, puis propose le menu :

| Touche | Action | Ce que le client demande |
|---|---|---|
| `a` | Ajouter | Après quelle ligne insérer (Entrée = à la fin, `0` = au début), puis le texte |
| `m` | Modifier | Le numéro de la ligne, puis le nouveau texte |
| `s` | Supprimer | Le numéro de la ligne |
| `r` | Rafraîchir | Rien : redemande le document au serveur |
| `q` | Quitter | Rien : envoie `QUIT` et ferme (Ctrl+D fait pareil) |

Le nombre à gauche de chaque ligne affichée est son **identifiant** : c'est lui qu'on donne pour modifier ou supprimer.

Exemple de session :

```
Connecte a 127.0.0.1:5050
Pseudo : alice

(document vide)

(a)jouter (m)odifier (s)upprimer (r)afraichir (q)uitter
> a
Apres la ligne (Entree = a la fin, 0 = au debut) :
Texte : Premiere ligne

  1  Premiere ligne

(a)jouter (m)odifier (s)upprimer (r)afraichir (q)uitter
> s
Ligne : 99
Erreur : la ligne 99 n'existe pas
```

Journal correspondant côté serveur (`>` = requête reçue, `<` = réponse envoyée) :

```
Connexion de 127.0.0.1:49777
? > LOGIN alice
  < OK
alice > ADD 0 Premiere ligne
  < OK 1 1
alice > DEL 99
  < ERR NO_LINE la ligne 99 n'existe pas
```

### Étape 4 — Vérifier, arrêter, recommencer

- **Voir le fichier créé par le serveur :** `cat document.txt` dans le dossier où le serveur a été lancé. Il change après chaque ajout, modification ou suppression.
- **Persistance :** arrêter le serveur, le relancer, reconnecter un client : le document est toujours là.
- **Arrêter le serveur :** Ctrl+C. Rien n'est perdu, le fichier est déjà à jour.
- **Repartir de zéro :** arrêter le serveur, `rm document.txt`, relancer.
- **Montrer la limite de la V1 :** ouvrir un deuxième client pendant que le premier est connecté : il reste bloqué sur `Pseudo :` jusqu'à ce que le premier quitte.

### Problèmes fréquents

| Message | Cause et solution |
|---|---|
| `Connexion au serveur: Connection refused` | Aucun serveur n'écoute à cette adresse/ce port : lancer le serveur d'abord, vérifier l'adresse et le port. |
| `bind: Address already in use` | Le port est déjà pris (souvent un serveur lancé dans un autre terminal) : l'arrêter, ou utiliser un autre port des deux côtés. |
| Le client reste bloqué sur la connexion (deux machines) | Mauvaise IP ou pare-feu : vérifier l'IP avec `hostname -I`, essayer un autre port. |
| `Impossible de charger document.txt : Invalid argument` | Le fichier a été modifié à la main et n'a plus le bon format : le corriger ou le supprimer. |
| `Adresse du serveur … : Name or service not known` (Linux) / `nodename nor servname provided` (macOS) | Nom de machine inconnu : utiliser l'adresse IP. |
| Le client reste sur `Pseudo :` sans réponse | Le serveur sert déjà un autre client (V1 séquentielle) : attendre qu'il quitte. |

---

## 3. Architecture du code

| Fichier | Rôle |
|---|---|
| `protocole.h/.c` | Partagé client/serveur : constantes (port, tailles max) et envoi/réception des **trames** (`envoyer_trame`, `recevoir_trame`). |
| `server.c` | Socket d'écoute, boucle `accept`, lecture des requêtes, analyse des commandes, réponses. |
| `document.h/.c` | Le document en mémoire (tableau de lignes), ajout/modification/suppression, chargement et sauvegarde du fichier. |
| `client.c` | Connexion, identification, menu, envoi des requêtes, affichage. |
| `docs/PROTOCOL.md` | Spécification complète du protocole, y compris la partie multi-clients. |

Le tramage et le document sont séparés du code réseau pour être réutilisés tels quels en version multi-clients, où seule la gestion des connexions change.

---

## 4. Les sockets et le choix de TCP

Un **socket** est un mécanisme de communication entre processus fourni par le système. Pour le programme, c'est un **descripteur** (un entier, comme un fichier ouvert) sur lequel on écrit et lit des octets ; le noyau gère TCP, IP et la carte réseau.

```c
int sock = socket(AF_INET, SOCK_STREAM, 0);
```

- `AF_INET` : domaine Internet, adresses IPv4.
- `SOCK_STREAM` : mode connecté, donc **TCP**.
- `0` : protocole par défaut pour ce type.

### Pourquoi TCP plutôt qu'UDP

| Propriété | TCP (`SOCK_STREAM`) | UDP (`SOCK_DGRAM`) |
|---|---|---|
| Connexion | Oui (`connect`/`accept`) | Non |
| Fiabilité | Pertes retransmises | Datagrammes perdables |
| Ordre | Garanti | Non garanti |
| Doublons | Éliminés | Possibles |
| Frontières des messages | **Non** : flux d'octets | Oui : 1 datagramme = 1 message |

On modifie un document : perdre un `DEL`, ou recevoir un `EDIT` avant l'`ADD` de la ligne concernée, le rendrait incohérent. TCP apporte exactement ces garanties. Son seul inconvénient pour nous (pas de frontières entre messages) se règle par le tramage (section 6).

---

## 5. Séquence des appels système

```
        CLIENT                                          SERVEUR
                                                 socket()
                                                 bind(port 5050)
                                                 listen(5)
                                                 accept()   ... bloque
   socket()
   connect() ------------- SYN ---------------------->
             <------------ SYN-ACK -------------------     poignée de main
             ------------- ACK ---------------------->     en 3 temps (noyau)
                                                 accept() rend un NOUVEAU socket
   send()    ===== "LOGIN alice" ================>  recv()
   recv()    <==== "OK" ==========================  send()
   send()    ===== "ADD 0 Bonjour" ==============>  recv()   -> écrit document.txt
   recv()    <==== "OK 1 1" ======================  send()
   send()    ===== "QUIT" =======================>  recv()
   recv()    <==== "OK" ==========================  send()
   close()                                         close()
                                                 accept()   ... client suivant
```

**Serveur :**
1. `socket()` crée le socket TCP.
2. `bind()` l'attache au port 5050 sur `INADDR_ANY` (toutes les interfaces de la machine).
3. `listen(5)` le rend **passif** : il ne sert plus qu'à recevoir des connexions ; 5 demandes peuvent attendre dans la file.
4. `accept()` bloque jusqu'à l'arrivée d'un client, puis renvoie un **nouveau socket** dédié à ce client. Le socket d'écoute reste intact pour les clients suivants. `accept` fournit aussi l'adresse du client (affichée avec `inet_ntop`/`ntohs`).
5. `recv()`/`send()` sur le socket du client pendant la session.
6. `close()` du socket du client, puis retour à `accept()`.

**Client :**
1. `getaddrinfo()` traduit le nom/l'IP du serveur et le port en structure d'adresse (version moderne de `gethostbyname`).
2. `socket()` ; pas de `bind`, le système choisit un port local libre.
3. `connect()` déclenche la poignée de main TCP et bloque jusqu'au succès ou à l'échec.
4. `send()`/`recv()` pour chaque requête, puis `close()`.

### Ordre des octets : `htons`, `htonl`, `ntohl`

Selon le processeur, un entier multi-octets n'est pas rangé pareil en mémoire (x86 et ARM sont *little-endian*). Le réseau impose le *big-endian* (« ordre réseau »). On convertit le port avec `htons` (16 bits) et la longueur des trames avec `htonl`/`ntohl` (32 bits). Sans ça, deux machines d'architectures différentes ne se comprendraient pas.

---

## 6. Le tramage des messages

### Le problème : TCP est un flux, pas des messages

TCP garantit l'ordre des octets mais **pas les frontières** entre les envois. Si le client envoie `ADD 0 Bonjour` puis `GET`, le serveur peut recevoir :

- `ADD 0 BonjourGET` en un seul `recv` (messages collés) ;
- `ADD 0 Bon` puis `jourGET` (message coupé).

Un `recv` ne correspond donc pas à un message. L'exemple du TP contournait le problème en n'envoyant qu'un message par connexion ; nous en échangeons beaucoup sur la même connexion.

### La solution : un en-tête de longueur

Chaque message, dans les deux sens, est précédé de sa longueur sur 4 octets en ordre réseau. Exemple pour `LOGIN alice` (11 octets) :

```
00 00 00 0B   4C 4F 47 49 4E 20 61 6C 69 63 65
longueur=11    L  O  G  I  N     a  l  i  c  e
```

Le récepteur lit exactement 4 octets, en déduit N avec `ntohl`, puis lit exactement N octets.

### Lire et écrire « exactement N octets »

`recv` rend ce qui est déjà arrivé (parfois moins que demandé) ; `send` peut n'envoyer qu'une partie si le tampon est plein. D'où des boucles dans `protocole.c` :

```c
static int recevoir_tout(int sock, char *data, size_t taille) {
    size_t recus = 0;
    while (recus < taille) {
        ssize_t n = recv(sock, data + recus, taille - recus, 0);
        if (n < 0) { if (errno == EINTR) continue; return -1; }
        if (n == 0) return recus == 0 ? 0 : -1;   /* l'autre cote a ferme */
        recus += (size_t)n;
    }
    return 1;
}

ssize_t recevoir_trame(int sock, char *buffer) {
    uint32_t longueur;
    int r = recevoir_tout(sock, (char *)&longueur, 4);
    if (r <= 0) return r;
    uint32_t taille = ntohl(longueur);           /* ordre reseau -> hote */
    if (taille == 0 || taille > TRAME_MAX) return TRAME_INVALIDE;
    if (recevoir_tout(sock, buffer, taille) != 1) return -1;
    buffer[taille] = '\0';
    return (ssize_t)taille;
}
```

> **Trame invalide.** Si l'en-tête annonce 0 octet ou plus de 65 536, on ne sait plus où commence la trame suivante : le serveur répond `ERR TOO_LONG` puis ferme la connexion. La limite empêche aussi un client de faire allouer une mémoire arbitraire au serveur.

---

## 7. Le protocole applicatif

Au-dessus de TCP, l'application définit son propre protocole (comme HTTP ou FTP) : **requête/réponse en texte**. Le client envoie une requête, le serveur répond par exactement une réponse, dans l'ordre. Spécification complète : `docs/PROTOCOL.md`.

- Premier mot = commande en majuscules ; arguments séparés par un espace.
- Le texte d'une ligne est toujours le dernier argument et prend tout le reste (espaces compris).
- Réponse : `OK [données]` ou `ERR CODE message`. Le client se fonde sur le code ; le message sert à l'affichage.

### Commandes V1

| Requête | Réponse si succès | Erreurs possibles |
|---|---|---|
| `LOGIN pseudo` | `OK` | `BAD_CMD`, `ALREADY_LOGGED` |
| `GET` | `OK rev n` puis n lignes `id texte` séparées par `\n` | `NOT_LOGGED` |
| `ADD id_après texte` | `OK nouvel_id rev` | `NO_LINE`, `TOO_LONG`, `DOC_FULL` |
| `EDIT id texte` | `OK rev` | `NO_LINE`, `TOO_LONG` |
| `DEL id` | `OK rev` | `NO_LINE` |
| `QUIT` | `OK`, puis fermeture | — |

Avant `LOGIN`, toute autre commande que `LOGIN`/`QUIT` reçoit `ERR NOT_LOGGED`. Commande inconnue ou mal formée : `ERR BAD_CMD`. `ADD 0 …` insère tout au début.

### Codes d'erreur

| Code | Signification |
|---|---|
| `BAD_CMD` | Commande inconnue, argument manquant/invalide, pseudo invalide |
| `NOT_LOGGED` | Commande reçue avant `LOGIN` |
| `ALREADY_LOGGED` | Second `LOGIN` sur la même connexion |
| `NO_LINE` | L'identifiant n'existe pas |
| `TOO_LONG` | Ligne de plus de 256 octets, ou trame invalide |
| `DOC_FULL` | Le document a déjà 200 lignes |
| `SERVER` | Erreur interne (ex. écriture du fichier impossible) |

### Choix de conception

- **Identifiants stables plutôt que numéros de position.** Chaque ligne reçoit à sa création un ID qui ne change jamais et n'est jamais réutilisé. Si on supprime la ligne 2, la ligne 3 garde l'ID 3. En multi-clients, si Alice modifie « la ligne 3 » pendant que Bob supprime une ligne au-dessus, l'ID désigne toujours la bonne ligne, alors qu'une position aurait changé.
- **Numéro de révision.** `rev` augmente de 1 à chaque `ADD`/`EDIT`/`DEL` et est renvoyé dans les réponses. Il servira en multi-clients à détecter une modification manquée.

---

## 8. Fonctionnement du serveur

### Boucle principale (serveur séquentiel)

```c
for (;;) {
    int sock = accept(ecoute, (struct sockaddr *)&client, &taille);
    servir_client(sock);      /* dialogue jusqu'a QUIT ou coupure */
    close(sock);
}
```

### Traitement d'un client

`servir_client` reçoit les trames une à une. Pour chacune, `traiter_requete` sépare la commande des arguments, vérifie l'état de la session (identifié ou non), contrôle les arguments, exécute l'opération sur le document et envoie la réponse. Une requête contenant un caractère nul ou un retour à la ligne est rejetée (elle casserait l'analyse ou le format du fichier).

### Le document et le fichier

En mémoire : tableau d'au plus 200 lignes dans l'ordre d'affichage (ID + texte de 256 octets max), plus le prochain ID et la révision.

Au démarrage, `doc_charger` ouvre le fichier ; s'il n'existe pas (`errno == ENOENT`), le serveur le **crée** vide. S'il est mal formé, le serveur refuse de démarrer plutôt que d'écraser des données. Après chaque modification réussie, le fichier est réécrit :

```
NOTEPAD 5 4               <- revision, prochain identifiant
3 Tout au debut
1 Premiere ligne corrigee
```

- Le prochain ID est sauvegardé pour qu'un ID ne soit **jamais réutilisé**, même après redémarrage.
- Écriture dans `document.txt.tmp` puis `rename()` vers `document.txt` : `rename` est atomique, un arrêt brutal ne laisse jamais un fichier à moitié écrit.
- Le serveur copie le document avant chaque modification ; si l'écriture échoue, il restaure la copie et répond `ERR SERVER` (mémoire et disque restent identiques).

---

## 9. Fonctionnement du client

- **Une seule connexion** pour toute la session : pseudo → `LOGIN` (répété jusqu'à acceptation) → affichage → menu.
- Chaque action devient une requête (`ADD`, `EDIT`, `DEL`). `requete()` envoie la trame et attend la réponse : 1 = `OK`, 0 = `ERR`, -1 = connexion perdue.
- Après chaque action, le client renvoie `GET` et réaffiche : on voit toujours l'état **réel** du document sur le serveur.
- Ajout : Entrée = après la dernière ligne affichée ; `0` = au début.
- Le client ne vérifie presque rien : il accepte des textes de plus de 256 octets et laisse le serveur les refuser (`TOO_LONG`). Le serveur fait autorité.
- Les notifications `EVT` (prévues pour la V2) sont déjà reconnues et ignorées.
- `q` ou Ctrl+D envoient `QUIT`, attendent `OK`, puis ferment le socket.

---

## 10. Robustesse

| Mécanisme | Problème évité |
|---|---|
| `signal(SIGPIPE, SIG_IGN)` | Écrire sur une connexion fermée envoie SIGPIPE, qui **tue** le processus par défaut. Ignoré, `send` renvoie juste -1 et le serveur survit à un client qui disparaît. |
| `SO_REUSEADDR` | Après l'arrêt du serveur, le port reste un moment en `TIME_WAIT` ; sans cette option, relancer aussitôt donnerait « Address already in use ». |
| Boucles `send`/`recv` | Envois et réceptions partiels (section 6). |
| Relance sur `EINTR` | Un appel bloquant interrompu par un signal n'est pas une erreur. |
| `recv` qui renvoie 0 | Fin de flux : l'autre côté a fermé proprement ; le serveur retourne à `accept`. |
| Un seul `send` par trame | En-tête et contenu partent ensemble ; deux petits envois successifs peuvent être retardés (~40 ms) par Nagle + acquittement différé. |
| Limites de taille | Trame 64 Ko, ligne 256 octets, document 200 lignes : mémoire bornée, et le document entier tient toujours dans une réponse `GET`. |

---

## 11. Jeux d'essais

Essais en local (`127.0.0.1`). 1 à 10 : via le client interactif et redémarrage. 11 à 19 : trames construites à la main par un script, pour tester le serveur sur des requêtes que le client n'enverrait jamais.

| # | Action | Résultat obtenu | Statut |
|---|---|---|---|
| 1 | Démarrage sans fichier | « Fichier … cree » | ✅ |
| 2 | `LOGIN alice` puis affichage | `OK`, document vide | ✅ |
| 3 | Ajout à la fin (×2) | Lignes 1 et 2, révisions 1 et 2 | ✅ |
| 4 | Ajout après la ligne 0 | Ligne 3 insérée en tête | ✅ |
| 5 | Modification de la ligne 1 | Texte remplacé, révision 4 | ✅ |
| 6 | Suppression de la ligne 2 | Ligne retirée, révision 5 | ✅ |
| 7 | Suppression de la ligne 99 | `ERR NO_LINE la ligne 99 n'existe pas`, document inchangé | ✅ |
| 8 | Modification avec un texte de 300 octets | `ERR TOO_LONG`, document inchangé | ✅ |
| 9 | Quitter | `QUIT` → `OK` ; fichier : `NOTEPAD 5 4` + 2 lignes | ✅ |
| 10 | Redémarrage du serveur | « Fichier … charge (2 lignes) » | ✅ |
| 11 | `GET` avant `LOGIN` | `ERR NOT_LOGGED` | ✅ |
| 12 | `LOGIN bad pseudo!` | `ERR BAD_CMD pseudo invalide` | ✅ |
| 13 | Second `LOGIN bob` | `ERR ALREADY_LOGGED` | ✅ |
| 14 | `ADD 42 x` | `ERR NO_LINE` | ✅ |
| 15 | `ADD 1` (texte vide) | `OK 4 6` : ID 4 neuf, non réutilisé | ✅ |
| 16 | `DEL 1x`, `EDIT abc t` | `ERR BAD_CMD usage : …` | ✅ |
| 17 | `LOCK 1`, `FOO` | `ERR BAD_CMD` (réservé V2 / inconnue) | ✅ |
| 18 | Trame envoyée en 2 morceaux à 200 ms d'écart | Requête reconstituée : `OK 5 7` | ✅ |
| 19 | En-tête annonçant 10 Mo | `ERR TOO_LONG trame invalide`, puis fermeture | ✅ |

---

## 12. Limites et version multi-clients

### Limite de la V1

Le serveur traite **un client à la fois**. Un second client qui se connecte pendant une session voit son `connect` **réussir** (le noyau fait la poignée de main et le met dans la file de `listen`), mais le serveur ne lit pas son socket tant que le premier n'est pas parti : il reste bloqué sans réponse. Facile à montrer en démo, et c'est ce qui justifie la V2.

`LOCK` et `UNLOCK` sont spécifiés mais répondent `ERR BAD_CMD` en V1 : avec un seul client, il n'y a personne contre qui verrouiller.

### Évolutions prévues (V2)

- Un processus (`fork`) ou un thread par client, à la place de l'appel direct à `servir_client`.
- Un mutex sur le document partagé, et un mutex d'écriture par socket pour que deux threads ne mélangent pas leurs trames.
- Envoi aux autres clients des notifications `EVT` déjà définies (`JOIN`, `LEAVE`, `ADD`, `EDIT`, `DEL`, `LOCK`, `UNLOCK`).
- Verrous de ligne et unicité des pseudos (`PSEUDO_TAKEN`).
