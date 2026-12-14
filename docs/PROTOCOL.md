# Protocole du bloc-notes collaboratif

Brouillon v0.1, à relire à deux avant de coder. Ce qui est marqué **[à valider]** est une décision encore ouverte (liste complète en section 10).

## 1. Vue d'ensemble

- Transport : TCP, port 5050 par défaut (le port peut être donné en argument).
- Le client envoie des **requêtes**. Le serveur répond à chacune par exactement une **réponse** (`OK` ou `ERR`), dans l'ordre des requêtes.
- Le serveur peut aussi envoyer des **notifications** (`EVT`) que personne n'a demandées. Elles servent à la version multi-clients. La version 1 client / 1 serveur n'en envoie aucune, mais leur format est fixé dès maintenant pour ne pas changer le protocole en cours de route.
- Une connexion = une session. Elle reste ouverte jusqu'à `QUIT` ou jusqu'à une coupure.
- Le client reconnaît le type d'une trame reçue à son premier mot : `OK` ou `ERR` = réponse à sa dernière requête, `EVT` = notification.

## 2. Trame

Chaque message, dans les deux sens, est envoyé ainsi :

```
+------------------------------+-----------------------+
| N : 4 octets, big-endian     | contenu : N octets    |
+------------------------------+-----------------------+
```

- N est un entier non signé en ordre réseau (`htonl` à l'envoi, `ntohl` à la réception). Il ne compte pas ses propres 4 octets.
- Le contenu est du texte UTF-8, sans `\0` final. N est un nombre d'**octets**, pas de caractères (un « è » vaut 2 octets).
- Taille maximale d'une trame : 65 536 octets. N = 0 est invalide.
- Si N est invalide ou trop grand, on ne sait plus où commence la trame suivante. Le serveur répond `ERR TOO_LONG` puis ferme la connexion.

Exemple, `LOGIN alice` (11 octets) :

```
00 00 00 0B   4C 4F 47 49 4E 20 61 6C 69 63 65
longueur = 11  L  O  G  I  N     a  l  i  c  e
```

## 3. Syntaxe du contenu

- Le premier mot est la commande, en majuscules. Les arguments sont séparés par un espace.
- Le texte libre est toujours le **dernier** champ et prend tout le reste de la trame, espaces compris. Il peut être vide.
- Un texte de ligne ne contient pas de retour à la ligne (`\n`).
- Les IDs sont des entiers décimaux. L'ID 0 n'existe pas : il sert à dire « tout au début » dans `ADD`.
- Un pseudo fait 1 à 16 caractères parmi lettres, chiffres, `_` et `-`. Majuscules et minuscules sont distinguées.

## 4. États d'une connexion

| État | Commandes acceptées |
|---|---|
| connecté, pas identifié | `LOGIN`, `QUIT` |
| identifié | toutes |

Toute autre commande avant `LOGIN` donne `ERR NOT_LOGGED`. Un second `LOGIN` donne `ERR ALREADY_LOGGED`. À la fermeture de la connexion, même brutale, le serveur libère les verrous du client.

## 5. Commandes

### LOGIN pseudo
- Effet : associe le pseudo à la connexion.
- Réponse : `OK`
- Erreurs : `BAD_CMD` (pseudo absent ou invalide), `PSEUDO_TAKEN` (déjà utilisé par un client connecté), `ALREADY_LOGGED`

### GET
- Effet : demande le document complet.
- Réponse : une seule trame, `OK <rev> <n>` suivie de n lignes `<id> <texte>`, chacune précédée d'un `\n`, dans l'ordre du document. Il y a toujours un espace après l'ID, même si le texte est vide. Sans ligne : `OK <rev> 0`.
- Erreurs : `NOT_LOGGED`

### ADD id_apres texte
- Effet : insère une nouvelle ligne juste après la ligne `id_apres` (0 = tout au début).
- Réponse : `OK <id> <rev>` (ID de la nouvelle ligne, nouvelle révision)
- Erreurs : `NO_LINE` (id_apres n'existe pas), `TOO_LONG`, `DOC_FULL`, `NOT_LOGGED`
- Un `ADD` après une ligne verrouillée est permis : le verrou protège le texte de la ligne, pas sa position.

### EDIT id texte
- Effet : remplace le texte de la ligne. Si le client avait verrouillé la ligne, le verrou est libéré (c'est la validation). **[à valider]**
- Réponse : `OK <rev>`
- Erreurs : `NO_LINE`, `TOO_LONG`, `LOCKED` (verrouillée par un autre), `NOT_LOGGED`
- Le verrou est facultatif : une ligne non verrouillée peut être modifiée directement. **[à valider]**

### DEL id
- Effet : supprime la ligne. Un éventuel verrou disparaît avec elle.
- Réponse : `OK <rev>`
- Erreurs : `NO_LINE`, `LOCKED` (verrouillée par un autre), `NOT_LOGGED`

### LOCK id
- Effet : réserve la ligne pour ce client. Verrouiller une ligne qu'on possède déjà répond `OK`. Un client peut tenir plusieurs verrous. **[à valider]**
- Réponse : `OK`
- Erreurs : `NO_LINE`, `LOCKED` (le message contient le pseudo du propriétaire), `NOT_LOGGED`

### UNLOCK id
- Effet : libère un verrou sans modifier la ligne (annulation).
- Réponse : `OK`
- Erreurs : `NO_LINE`, `NOT_OWNER` (la ligne n'est pas verrouillée par ce client), `NOT_LOGGED`

### QUIT
- Effet : termine la session.
- Réponse : `OK`, puis le serveur ferme la connexion.

## 6. Réponses et codes d'erreur

Forme : `OK [données]` ou `ERR CODE [message]`. Le client programme sur le CODE ; le message sert à l'affichage.

| Code | Signification |
|---|---|
| `BAD_CMD` | commande inconnue, argument manquant ou invalide |
| `NOT_LOGGED` | commande reçue avant `LOGIN` |
| `ALREADY_LOGGED` | `LOGIN` alors que le client est déjà identifié |
| `PSEUDO_TAKEN` | pseudo déjà utilisé |
| `NO_LINE` | l'ID donné n'existe pas |
| `TOO_LONG` | ligne de plus de 256 octets, ou trame hors limites |
| `DOC_FULL` | le document a déjà 200 lignes |
| `LOCKED` | ligne verrouillée par un autre client (message = son pseudo) |
| `NOT_OWNER` | `UNLOCK` sur une ligne qu'on n'a pas verrouillée |
| `SERVER` | erreur interne du serveur |

## 7. Notifications (version multi-clients)

Format : `EVT <type> <arguments>`. Elles sont envoyées à tous les clients identifiés **sauf l'auteur** de l'action, qui reçoit déjà sa réponse. **[à valider]**

| Notification | Quand |
|---|---|
| `EVT JOIN pseudo` | un client vient de s'identifier |
| `EVT LEAVE pseudo` | un client s'est déconnecté |
| `EVT ADD rev id id_apres pseudo texte` | une ligne a été ajoutée |
| `EVT EDIT rev id pseudo texte` | une ligne a été modifiée (son verrou éventuel est levé) |
| `EVT DEL rev id pseudo` | une ligne a été supprimée |
| `EVT LOCK id pseudo` | une ligne vient d'être verrouillée |
| `EVT UNLOCK id` | un verrou a été libéré par `UNLOCK` ou par une déconnexion |

Règles :
- `rev` augmente de 1 à chaque modification du document (ADD, EDIT, DEL). Les événements sont envoyés dans l'ordre des révisions.
- Un client qui reçoit une révision différente de « précédente + 1 » a raté quelque chose : il refait un `GET`.
- Après un `GET`, le client ignore tout événement dont la révision est inférieure ou égale à celle du `GET`. Ça couvre le cas d'un nouvel arrivant dont les événements arrivent avant la réponse au `GET`.

## 8. Limites

| Élément | Valeur |
|---|---|
| Trame | 65 536 octets |
| Ligne | 256 octets |
| Document | 200 lignes |
| Pseudo | 1 à 16 caractères |

200 lignes de 256 octets avec leur ID font environ 54 Ko : le document entier tient dans la réponse à un `GET`.

## 9. Scénarios

### A. Session simple (version 1 client / 1 serveur)

```
client  → serveur   LOGIN alice
serveur → client    OK
client  → serveur   GET
serveur → client    OK 0 0
client  → serveur   ADD 0 Première ligne
serveur → client    OK 1 1
client  → serveur   ADD 1 Deuxième ligne
serveur → client    OK 2 2
client  → serveur   EDIT 1 Première ligne corrigée
serveur → client    OK 3
client  → serveur   DEL 7
serveur → client    ERR NO_LINE
client  → serveur   QUIT
serveur → client    OK
```

### B. Conflit de verrou (multi-clients, document à la révision 3)

```
alice   → serveur   LOCK 1
serveur → alice     OK
serveur → bob       EVT LOCK 1 alice
bob     → serveur   EDIT 1 coucou
serveur → bob       ERR LOCKED alice
alice   → serveur   EDIT 1 Bonjour tout le monde
serveur → alice     OK 4
serveur → bob       EVT EDIT 4 1 alice Bonjour tout le monde
```

### C. Nouvel arrivant

```
bob     → serveur   LOGIN bob
serveur → bob       OK
serveur → alice     EVT JOIN bob
bob     → serveur   GET
serveur → bob       OK 3 2
                    1 Première ligne corrigée
                    2 Deuxième ligne
```

(Dans la vraie trame, les lignes du document sont séparées par un `\n`.)

## 10. Décisions à valider à deux

| # | Question | Proposition |
|---|---|---|
| D1 | Le verrou est-il obligatoire avant `EDIT` ? | Non, facultatif. La V1 s'en passe ; en V2, le client le prend toujours. |
| D2 | `EDIT` libère-t-il le verrou ? | Oui : `EDIT` = validation, `UNLOCK` = annulation. |
| D3 | L'auteur reçoit-il aussi l'`EVT` ? | Non, il a déjà son `OK` avec la nouvelle révision. |
| D4 | Plusieurs verrous par client ? | Oui, pas de limite. |
| D5 | Pseudos sensibles à la casse ? | Oui, comparaison exacte. |
| D6 | Un seul document ou plusieurs ? | Un seul pour l'instant. Pour plusieurs, on ajoutera `CREATE`, `LIST`, `OPEN` plus tard. |

## 11. Remarques pour l'implémentation (pas contractuelles)

- Ignorer `SIGPIPE` pour que l'écriture sur une connexion fermée renvoie une erreur au lieu de tuer le processus.
- Les IDs ne sont jamais réutilisés, même après un redémarrage : la sauvegarde doit enregistrer le prochain ID et la révision, pas seulement les lignes.
- En version multi-clients : attribuer la révision et mettre les notifications en file sous le mutex du document, pour que l'ordre soit le même pour tous. Prévoir un mutex d'écriture par socket, sinon deux threads peuvent mélanger leurs trames.
- Ajouter un `\0` après le contenu reçu avant de le passer au parser, puisque la trame n'en contient pas.

## 12. État de l'implémentation V1 (1 client / 1 serveur)

- Commandes implémentées : `LOGIN`, `GET`, `ADD`, `EDIT`, `DEL`, `QUIT`. `LOCK` et `UNLOCK` répondent `ERR BAD_CMD` : avec un seul client, il n'y a personne contre qui verrouiller.
- Serveur séquentiel : un client à la fois (`accept` → dialogue → `close` → `accept` suivant).
- Le serveur crée le fichier du document au démarrage s'il n'existe pas (`document.txt` par défaut) et le réécrit après chaque `ADD`, `EDIT` ou `DEL`. Format :

```
NOTEPAD <rev> <prochain_id>
<id> <texte>
...
```

  L'écriture passe par un fichier `.tmp` renommé ensuite, pour ne jamais laisser un fichier à moitié écrit. Si l'écriture échoue, la modification est annulée en mémoire et le client reçoit `ERR SERVER`.
