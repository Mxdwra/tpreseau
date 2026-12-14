/* Serveur du bloc-notes partage, version 1 client / 1 serveur.
 *
 * Usage : ./serveur [port] [fichier]      (par defaut : 5050 document.txt)
 *
 * Le serveur est sequentiel : il accepte un client, le sert jusqu'a sa
 * deconnexion, puis accepte le suivant. Pendant ce temps, un autre client
 * peut se connecter (le noyau termine la poignee de main TCP et le met dans
 * la file de listen), mais il n'aura aucune reponse avant son tour.
 * La version N clients remplacera l'appel a servir_client() par un fork()
 * ou un thread.
 */
#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "document.h"
#include "protocole.h"

static Document doc;      /* le document partage */
static Document copie;    /* pour revenir en arriere si la sauvegarde echoue */

typedef struct {
    char pseudo[PSEUDO_MAX + 1];
    int identifie;            /* 1 apres un LOGIN reussi */
} Session;

/* Formate une reponse, l'affiche dans le journal du serveur et l'envoie. */
static int repondre(int sock, const char *format, ...) {
    char reponse[TRAME_MAX + 1];
    va_list args;
    va_start(args, format);
    int n = vsnprintf(reponse, sizeof reponse, format, args);
    va_end(args);
    if (n < 0 || n > TRAME_MAX)
        n = snprintf(reponse, sizeof reponse, "ERR SERVER reponse trop longue");
    printf("  < %s\n", reponse);
    return envoyer_trame(sock, reponse, (size_t)n);
}

/* Traduit un resultat d'operation sur le document en reponse ERR. */
static int repondre_erreur_doc(int sock, int resultat, unsigned long id) {
    switch (resultat) {
    case DOC_PAS_DE_LIGNE:
        return repondre(sock, "ERR NO_LINE la ligne %lu n'existe pas", id);
    case DOC_TROP_LONG:
        return repondre(sock, "ERR TOO_LONG texte trop long (%d max)", LIGNE_MAX);
    case DOC_PLEIN:
        return repondre(sock, "ERR DOC_FULL document plein");
    default:
        return repondre(sock, "ERR SERVER erreur interne");
    }
}

/* Lit un ID decimal au debut de s. Retourne un pointeur sur le caractere
 * qui suit, ou NULL si s ne commence pas par un nombre valide. */
static const char *lire_id(const char *s, unsigned long *id) {
    if (!isdigit((unsigned char)*s))
        return NULL;
    char *fin;
    errno = 0;
    *id = strtoul(s, &fin, 10);
    if (errno == ERANGE)
        return NULL;
    return fin;
}

/* Lit "<id> <texte>" (le texte peut etre vide). Retourne 0 ou -1. */
static int lire_id_et_texte(const char *args, unsigned long *id, const char **texte) {
    const char *fin = lire_id(args, id);
    if (fin == NULL)
        return -1;
    if (*fin == '\0')
        *texte = "";
    else if (*fin == ' ')
        *texte = fin + 1;
    else
        return -1;
    return 0;
}

static int pseudo_valide(const char *p) {
    size_t n = strlen(p);
    if (n == 0 || n > PSEUDO_MAX)
        return 0;
    for (size_t i = 0; i < n; i++)
        if (!isalnum((unsigned char)p[i]) && p[i] != '_' && p[i] != '-')
            return 0;
    return 1;
}

/* Le document vient d'etre modifie : on l'ecrit sur disque. Si l'ecriture
 * echoue, on remet le document dans son etat precedent, pour que la memoire
 * et le fichier restent identiques. Retourne 0 si la sauvegarde a reussi. */
static int valider_modification(int sock) {
    if (doc_sauver(&doc) == 0)
        return 0;
    perror("Sauvegarde du document");
    doc = copie;
    repondre(sock, "ERR SERVER erreur d'ecriture du fichier");
    return -1;
}

static int envoyer_document(int sock) {
    /* OK <rev> <n>, puis une ligne "<id> <texte>" par ligne du document */
    char reponse[TRAME_MAX + 1];
    int pos = snprintf(reponse, sizeof reponse, "OK %lu %d", doc.rev, doc.nb);
    for (int i = 0; i < doc.nb; i++)
        pos += snprintf(reponse + pos, sizeof reponse - (size_t)pos, "\n%lu %s",
                        doc.lignes[i].id, doc.lignes[i].texte);
    /* 200 lignes de 256 octets tiennent toujours dans une trame */
    printf("  < OK %lu %d\n", doc.rev, doc.nb);
    return envoyer_trame(sock, reponse, (size_t)pos);
}

/* Traite une requete. Retourne 1 si le client a demande QUIT, -1 si
 * l'envoi de la reponse a echoue, 0 sinon. */
static int traiter_requete(int sock, Session *s, char *requete) {
    /* separe la commande (premier mot) de ses arguments */
    const char *args = "";
    char *espace = strchr(requete, ' ');
    if (espace != NULL) {
        *espace = '\0';
        args = espace + 1;
    }
    const char *cmd = requete;
    int r;

    if (strcmp(cmd, "QUIT") == 0) {
        r = repondre(sock, "OK");
        return r < 0 ? -1 : 1;
    }

    if (strcmp(cmd, "LOGIN") == 0) {
        if (s->identifie)
            r = repondre(sock, "ERR ALREADY_LOGGED deja connecte");
        else if (!pseudo_valide(args))
            r = repondre(sock, "ERR BAD_CMD pseudo invalide");
        else {
            strcpy(s->pseudo, args);
            s->identifie = 1;
            r = repondre(sock, "OK");
        }
        return r < 0 ? -1 : 0;
    }

    if (!s->identifie) {
        r = repondre(sock, "ERR NOT_LOGGED pas connecte");
        return r < 0 ? -1 : 0;
    }

    if (strcmp(cmd, "GET") == 0) {
        r = *args == '\0' ? envoyer_document(sock)
                          : repondre(sock, "ERR BAD_CMD GET ne prend pas d'argument");

    } else if (strcmp(cmd, "ADD") == 0) {
        unsigned long apres, nouvel_id;
        const char *texte;
        if (lire_id_et_texte(args, &apres, &texte) < 0) {
            r = repondre(sock, "ERR BAD_CMD usage : ADD <id_apres> <texte>");
        } else {
            copie = doc;
            int res = doc_ajouter(&doc, apres, texte, &nouvel_id);
            if (res != DOC_OK)
                r = repondre_erreur_doc(sock, res, apres);
            else if (valider_modification(sock) < 0)
                r = 0;
            else
                r = repondre(sock, "OK %lu %lu", nouvel_id, doc.rev);
        }

    } else if (strcmp(cmd, "EDIT") == 0) {
        unsigned long id;
        const char *texte;
        if (lire_id_et_texte(args, &id, &texte) < 0) {
            r = repondre(sock, "ERR BAD_CMD usage : EDIT <id> <texte>");
        } else {
            copie = doc;
            int res = doc_modifier(&doc, id, texte);
            if (res != DOC_OK)
                r = repondre_erreur_doc(sock, res, id);
            else if (valider_modification(sock) < 0)
                r = 0;
            else
                r = repondre(sock, "OK %lu", doc.rev);
        }

    } else if (strcmp(cmd, "DEL") == 0) {
        unsigned long id;
        const char *fin = lire_id(args, &id);
        if (fin == NULL || *fin != '\0') {
            r = repondre(sock, "ERR BAD_CMD usage : DEL <id>");
        } else {
            copie = doc;
            int res = doc_supprimer(&doc, id);
            if (res != DOC_OK)
                r = repondre_erreur_doc(sock, res, id);
            else if (valider_modification(sock) < 0)
                r = 0;
            else
                r = repondre(sock, "OK %lu", doc.rev);
        }

    } else if (strcmp(cmd, "LOCK") == 0 || strcmp(cmd, "UNLOCK") == 0) {
        r = repondre(sock, "ERR BAD_CMD commande non disponible");

    } else {
        r = repondre(sock, "ERR BAD_CMD commande inconnue");
    }
    return r < 0 ? -1 : 0;
}

/* Dialogue avec un client jusqu'a QUIT ou jusqu'a la coupure. */
static void servir_client(int sock) {
    static char requete[TRAME_MAX + 1];
    Session s = { "", 0 };

    for (;;) {
        ssize_t n = recevoir_trame(sock, requete);
        if (n == 0)
            return;               /* le client a ferme la connexion */
        if (n == TRAME_INVALIDE) {
            /* longueur absurde : on ne sait plus ou commence la trame
             * suivante, la seule issue est de couper */
            repondre(sock, "ERR TOO_LONG trame invalide");
            return;
        }
        if (n < 0) {
            perror("Reception d'une requete");
            return;
        }
        printf("%s > %s\n", s.identifie ? s.pseudo : "?", requete);

        /* une requete ne contient ni '\0' ni retour a la ligne */
        if ((size_t)n != strlen(requete) || strchr(requete, '\n') != NULL) {
            if (repondre(sock, "ERR BAD_CMD caractere interdit") < 0)
                return;
            continue;
        }
        int r = traiter_requete(sock, &s, requete);
        if (r < 0) {
            perror("Envoi d'une reponse");
            return;
        }
        if (r == 1)
            return;               /* QUIT */
    }
}

int main(int argc, char **argv) {
    if (argc > 3) {
        fprintf(stderr, "Usage : %s [port] [fichier]\n", argv[0]);
        return EXIT_FAILURE;
    }
    /* journal affiche ligne par ligne, meme redirige vers un fichier */
    setvbuf(stdout, NULL, _IOLBF, 0);
    const char *texte_port = argc >= 2 ? argv[1] : PORT_DEFAUT;
    const char *fichier = argc >= 3 ? argv[2] : "document.txt";
    char *fin;
    long port = strtol(texte_port, &fin, 10);
    if (*texte_port == '\0' || *fin != '\0' || port < 1 || port > 65535) {
        fprintf(stderr, "Port invalide : %s\n", texte_port);
        return EXIT_FAILURE;
    }

    /* Chargement du document, ou creation du fichier s'il n'existe pas */
    int etat = doc_charger(&doc, fichier);
    if (etat < 0) {
        fprintf(stderr, "Impossible de charger %s : %s\n", fichier, strerror(errno));
        return EXIT_FAILURE;
    }
    if (etat == 1)
        printf("Fichier %s cree\n", fichier);
    else
        printf("Fichier %s charge (%d lignes)\n", fichier, doc.nb);

    /* Ecrire sur une connexion que le client a fermee envoie SIGPIPE, qui
     * tuerait le serveur. On l'ignore : send() renverra -1 (EPIPE). */
    signal(SIGPIPE, SIG_IGN);

    /* 1. socket() : point de communication TCP (SOCK_STREAM) sur IPv4 */
    int ecoute = socket(AF_INET, SOCK_STREAM, 0);
    if (ecoute < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }
    /* Permet de relancer le serveur aussitot apres l'avoir arrete, sans
     * attendre la fin de l'etat TIME_WAIT des anciennes connexions. */
    int oui = 1;
    setsockopt(ecoute, SOL_SOCKET, SO_REUSEADDR, &oui, sizeof oui);

    /* 2. bind() : attache la socket au port, sur toutes les interfaces */
    struct sockaddr_in adresse;
    memset(&adresse, 0, sizeof adresse);
    adresse.sin_family = AF_INET;
    adresse.sin_addr.s_addr = htonl(INADDR_ANY);
    adresse.sin_port = htons((unsigned short)port);
    if (bind(ecoute, (struct sockaddr *)&adresse, sizeof adresse) < 0) {
        perror("bind");
        close(ecoute);
        return EXIT_FAILURE;
    }

    /* 3. listen() : la socket devient passive ; jusqu'a 5 connexions peuvent
     * attendre d'etre acceptees */
    if (listen(ecoute, 5) < 0) {
        perror("listen");
        close(ecoute);
        return EXIT_FAILURE;
    }
    printf("En ecoute sur le port %ld\n", port);

    for (;;) {
        /* 4. accept() : bloque jusqu'a l'arrivee d'un client, puis renvoie
         * une NOUVELLE socket dediee a ce client. La socket d'ecoute reste
         * disponible pour les clients suivants. */
        struct sockaddr_in client;
        socklen_t taille = sizeof client;
        int sock = accept(ecoute, (struct sockaddr *)&client, &taille);
        if (sock < 0) {
            if (errno == EINTR)
                continue;
            perror("accept");
            break;
        }
        char ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &client.sin_addr, ip, sizeof ip);
        printf("Connexion de %s:%u\n", ip, ntohs(client.sin_port));

        servir_client(sock);

        /* 5. close() : fin de la connexion avec ce client */
        close(sock);
        printf("Deconnexion de %s:%u\n", ip, ntohs(client.sin_port));
    }
    close(ecoute);
    return EXIT_FAILURE;
}
