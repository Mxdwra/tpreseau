# Bloc-notes partagé — TP Sockets

Application client/serveur en C (sockets TCP). Un **serveur** garde un document texte et l'enregistre dans un fichier. Plusieurs **clients** s'y connectent en même temps pour lire le document et y **ajouter**, **modifier** ou **supprimer** des lignes.

---

## 1. Utiliser le projet

### Compiler

Dans le dossier du projet :

```bash
make
```

Cela crée deux programmes : `serveur` et `client`. (`make clean` les supprime.)
Dans CLion, on peut aussi choisir la cible `serveur` ou `client` et cliquer sur Run.

### Lancer le serveur (toujours en premier)

```bash
./serveur
```

- Il écoute sur le port **5050** et utilise le fichier **`document.txt`**.
- Si `document.txt` n'existe pas, il le crée. Sinon, il le recharge : le document est conservé entre deux lancements.
- Autre port ou autre fichier : `./serveur 6000` ou `./serveur 6000 notes.txt`.
- On l'arrête avec **Ctrl+C**.

Le terminal du serveur affiche ce que font les clients. Le numéro entre crochets identifie chaque client :

```
[4] alice > ADD 0 Bonjour
[4] < OK 1 1
```

### Lancer un ou plusieurs clients (dans d'autres terminaux)

```bash
./client 127.0.0.1
```

- `127.0.0.1` désigne la machine elle-même. Depuis une autre machine, on met l'adresse IP du serveur (obtenue avec `hostname -I` sous Linux, ou `ipconfig getifaddr en0` sous macOS).
- Si le serveur utilise un autre port : `./client 127.0.0.1 6000`.
- On peut ouvrir autant de clients que l'on veut, en même temps.

Le client demande un **pseudo** (lettres, chiffres, `_` ou `-`, 16 caractères au plus), affiche le document, puis le menu :

```
  1  Bonjour
  2  Deuxieme ligne

(a)jouter (m)odifier (s)upprimer (r)afraichir (q)uitter
>
```

| Touche | Action |
|---|---|
| `a` | Ajouter une ligne : demande après quelle ligne (Entrée = à la fin, `0` = au début), puis le texte |
| `m` | Modifier une ligne : demande son numéro, puis le nouveau texte |
| `s` | Supprimer une ligne : demande son numéro |
| `r` | Réafficher le document, pour voir ce que les autres ont fait |
| `q` | Quitter |

Le nombre à gauche de chaque ligne est son **numéro** (identifiant). Il ne change jamais, même si on supprime d'autres lignes.

### Repartir d'un document vide

Arrêter le serveur, supprimer le fichier, relancer :

```bash
rm document.txt
```

### Problèmes fréquents

| Message | Solution |
|---|---|
| `Connexion au serveur: Connection refused` | Le serveur n'est pas lancé, ou l'adresse ou le port est faux. |
| `bind: Address already in use` | Un serveur tourne déjà sur ce port : l'arrêter, ou utiliser un autre port des deux côtés. |
| `Impossible de charger document.txt : Invalid argument` | `document.txt` n'a pas le bon format (modifié à la main) : le supprimer. |

---

## 2. Principe

```
  client Alice ──┐                      ┌── thread Alice ──┐
  client Bob   ──┼─── TCP, port 5050 ──►│   SERVEUR        ├──► document (mémoire) ──► document.txt
  client Carla ──┘                      └── thread Carla ──┘     protégé par un mutex
```

- Le **client ne possède pas le document**. Il envoie des **requêtes** (« ajoute cette ligne ») et le serveur renvoie une **réponse** (`OK` ou `ERR`).
- Le **serveur fait autorité** : il vérifie chaque requête, modifie le document, l'enregistre dans `document.txt`, puis répond.
- Le serveur crée **un thread par client**, donc tous les clients sont servis en même temps.
- Tous les threads partagent **le même document**. Un **mutex** garantit qu'un seul thread à la fois le lit ou le modifie.

---

## 3. Les fichiers

| Fichier | Rôle |
|---|---|
| `server.c` | Le serveur : connexions, threads, traitement des commandes |
| `client.c` | Le client : connexion, menu, affichage |
| `protocole.h` / `protocole.c` | Partagé par les deux : envoi et réception des messages (« trames ») |
| `document.h` / `document.c` | Le document : ses lignes, ajout, modification, suppression, fichier |
| `Makefile` | Compilation avec `make` |
| `CMakeLists.txt` | Compilation avec CLion |
| `document.txt` | Le document enregistré par le serveur (créé automatiquement) |
| `docs/` | Documentation détaillée (voir la section 6) |

### `protocole.h` / `protocole.c` — les messages sur le réseau

TCP transporte un **flux d'octets** et ne sépare pas les messages : deux messages envoyés l'un après l'autre peuvent arriver collés, ou un message peut arriver en deux morceaux. On met donc devant chaque message sa **longueur sur 4 octets** :

```
00 00 00 0B  L O G I N   a l i c e
longueur 11  contenu (11 octets)
```

- `envoyer_trame()` envoie la longueur (convertie avec `htonl`) puis le contenu.
- `recevoir_trame()` lit exactement 4 octets, en déduit la longueur (avec `ntohl`), puis lit exactement ce nombre d'octets, même s'ils arrivent en plusieurs fois.
- Le fichier définit aussi les constantes communes : port 5050, taille maximale d'un message, d'une ligne (256 caractères) et du document (200 lignes).

### `document.h` / `document.c` — le document

- Un document est un tableau de lignes. Chaque ligne a un **identifiant** et un **texte**.
- `doc_ajouter()`, `doc_modifier()` et `doc_supprimer()` changent le document en mémoire et augmentent la **révision** (un compteur de modifications).
- `doc_charger()` lit `document.txt` au démarrage, ou le crée s'il n'existe pas.
- `doc_sauver()` réécrit `document.txt`. Il écrit d'abord dans `document.txt.tmp`, puis renomme ce fichier : un arrêt brutal ne laisse jamais un fichier à moitié écrit.

Format de `document.txt` :

```
NOTEPAD 3 4          <- révision, prochain identifiant
3 Tout au debut
1 Bonjour
```

On enregistre le prochain identifiant pour ne jamais en réutiliser un, même après un redémarrage.

### `server.c` — le serveur

1. **Démarrage** (`main`) : il charge le document, puis prépare le socket d'écoute :
   - `socket()` crée un socket TCP ;
   - `bind()` l'attache au port 5050 ;
   - `listen()` le met en attente de connexions.
2. **Accueil** : une boucle appelle `accept()`, qui attend un client et renvoie un **nouveau socket** réservé à lui. Pour chaque client, `pthread_create()` lance `thread_client()` en parallèle, puis la boucle retourne aussitôt attendre le client suivant.
3. **Dialogue** (`servir_client`, dans le thread du client) : il reçoit une trame, la traite avec `traiter_requete()`, répond, et recommence jusqu'à `QUIT` ou jusqu'à la déconnexion.
4. **Traitement** (`traiter_requete`) : il sépare la commande de ses arguments, vérifie que le client est connecté et que les arguments sont valides, puis exécute la commande.
5. **Document partagé** : chaque lecture ou modification se fait entre `pthread_mutex_lock()` et `pthread_mutex_unlock()`. La réponse est envoyée **après** avoir rendu le verrou, pour qu'un client lent ne bloque pas les autres.

On utilise des **threads** plutôt que `fork()` : avec `fork()`, chaque processus aurait sa propre copie du document, et les clients ne verraient pas les modifications des autres.

### `client.c` — le client

1. `se_connecter()` trouve l'adresse du serveur (`getaddrinfo`) et s'y connecte (`socket` puis `connect`).
2. Il demande le pseudo et envoie `LOGIN`.
3. `afficher_document()` envoie `GET` et affiche les lignes reçues.
4. Le menu appelle `action_ajouter()`, `action_modifier()` ou `action_supprimer()`. Chacune demande les informations à l'utilisateur et envoie la requête (`ADD`, `EDIT` ou `DEL`).
5. Toutes les requêtes passent par `requete()`, qui envoie la trame et attend la réponse.
6. Après chaque action, le client réaffiche le document.

---

## 4. Le protocole (les messages échangés)

| Le client envoie | Le serveur répond | Effet |
|---|---|---|
| `LOGIN alice` | `OK` | se connecte avec le pseudo `alice` |
| `GET` | `OK <rev> <n>` puis une ligne `<id> <texte>` par ligne | envoie tout le document |
| `ADD <id> <texte>` | `OK <nouvel_id> <rev>` | ajoute une ligne après la ligne `<id>` (`0` = au début) |
| `EDIT <id> <texte>` | `OK <rev>` | remplace le texte de la ligne |
| `DEL <id>` | `OK <rev>` | supprime la ligne |
| `QUIT` | `OK` | se déconnecte |

En cas de problème, le serveur répond `ERR CODE message`, par exemple `ERR NO_LINE la ligne 7 n'existe pas`.

| Code | Cause |
|---|---|
| `NOT_LOGGED` | commande envoyée avant `LOGIN` |
| `BAD_CMD` | commande inconnue ou mal écrite, pseudo invalide |
| `NO_LINE` | ce numéro de ligne n'existe pas |
| `TOO_LONG` | texte de plus de 256 caractères |
| `DOC_FULL` | document plein (200 lignes) |
| `SERVER` | le fichier n'a pas pu être enregistré |

Exemple de session :

```
client → LOGIN alice          serveur → OK
client → GET                  serveur → OK 0 0
client → ADD 0 Bonjour        serveur → OK 1 1
client → DEL 7                serveur → ERR NO_LINE la ligne 7 n'existe pas
client → QUIT                 serveur → OK
```

---

## 5. Limites actuelles

- **Pas d'affichage en direct.** Un client voit les modifications des autres quand il fait une action ou tape `r`.
- **Pas de verrou par ligne.** Si deux clients modifient la même ligne, c'est la dernière modification qui reste. (`LOCK` et `UNLOCK` sont prévus dans le protocole mais pas encore codés.)
- **Un même pseudo peut être utilisé** par deux clients.
- **Un seul document par serveur.** Pour en avoir plusieurs, on lance plusieurs serveurs sur des ports différents.

---

## 6. Pour aller plus loin

- `docs/PROTOCOL.md` : spécification complète du protocole, y compris ce qui est prévu pour la suite (notifications, verrous).
- `docs/FONCTIONNALITES.md` : résumé des fonctionnalités du client et du serveur.
- `docs/DOCUMENTATION.md` : explications détaillées et jeux d'essais, écrits pour la version 1 client / 1 serveur.
