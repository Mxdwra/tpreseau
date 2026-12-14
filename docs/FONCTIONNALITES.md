# Fonctionnalités du client et du serveur (V1)

L'application est un bloc-notes partagé : le **serveur** garde un document texte, le **client** permet de le lire et de le modifier à distance.

## Le serveur

- **Attend les connexions** sur un port (5050 par défaut).
- **Crée le fichier du document** (`document.txt`) au démarrage s'il n'existe pas. S'il existe, il le recharge.
- **Sert un seul client à la fois** : quand un client part, il passe au suivant.
- **Identifie le client** grâce à son pseudo (commande `LOGIN`). Tant que le client n'est pas identifié, il refuse tout le reste.
- **Envoie le document** au client quand celui-ci le demande (`GET`).
- **Ajoute une ligne** à l'endroit demandé (`ADD`).
- **Modifie une ligne** existante (`EDIT`).
- **Supprime une ligne** (`DEL`).
- **Sauvegarde le fichier** après chaque ajout, modification ou suppression : rien n'est perdu si on l'arrête.
- **Vérifie chaque demande** et la refuse avec un message clair si elle est incorrecte : ligne inexistante, texte trop long (plus de 256 caractères), document plein (200 lignes), commande inconnue.
- **Affiche un journal** de tout ce que le client demande et de ce qu'il lui répond.

## Le client

- **Se connecte au serveur** à partir de son adresse IP (ou de son nom) et du port.
- **Demande un pseudo** à l'utilisateur et l'envoie au serveur.
- **Affiche le document** avec un numéro devant chaque ligne.
- **Propose un menu :**

| Touche | Ce que ça fait |
|---|---|
| `a` | Ajouter une ligne : à la fin, au début, ou après une ligne choisie |
| `m` | Modifier le texte d'une ligne |
| `s` | Supprimer une ligne |
| `r` | Réafficher le document |
| `q` | Quitter |

- **Réaffiche le document après chaque action**, tel qu'il est réellement sur le serveur.
- **Affiche les erreurs** renvoyées par le serveur (par exemple « la ligne 99 n'existe pas »).

## Qui fait quoi

Le client **ne fait que demander**. C'est le serveur qui **possède le document**, décide si une demande est valide et enregistre le fichier.
