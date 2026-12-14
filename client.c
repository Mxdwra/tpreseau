/* Client du bloc-notes partage, version 1 client / 1 serveur.
 *
 * Usage : ./client <adresse-serveur> [port]       (port par defaut : 5050)
 *
 * Le client garde une seule connexion TCP ouverte pendant toute la session.
 * Chaque action de l'utilisateur devient une requete (une trame), et le
 * client attend la reponse du serveur avant de continuer.
 */
#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <errno.h>
#include <netdb.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "protocole.h"

#define SAISIE_MAX 1024   /* plus large que LIGNE_MAX : c'est le serveur qui
                             decide si un texte est trop long */

static int sock = -1;
static char reponse[TRAME_MAX + 1];      /* derniere reponse du serveur */
static unsigned long derniere_ligne = 0; /* ID de la derniere ligne affichee */

/* Envoie une requete puis attend sa reponse (rangee dans `reponse`).
 * Retourne 1 pour OK, 0 pour ERR, -1 si la connexion est perdue. */
static int requete(const char *format, ...) {
    char texte[TRAME_MAX + 1];
    va_list args;
    va_start(args, format);
    int n = vsnprintf(texte, sizeof texte, format, args);
    va_end(args);
    if (n < 0 || n > TRAME_MAX) {
        fprintf(stderr, "Requete trop longue.\n");
        return 0;
    }
    if (envoyer_trame(sock, texte, (size_t)n) < 0) {
        perror("Envoi de la requete");
        return -1;
    }
    for (;;) {
        ssize_t r = recevoir_trame(sock, reponse);
        if (r == 0) {
            fprintf(stderr, "Le serveur a ferme la connexion.\n");
            return -1;
        }
        if (r < 0) {
            if (r == TRAME_INVALIDE)
                fprintf(stderr, "Trame invalide recue du serveur.\n");
            else
                perror("Reception de la reponse");
            return -1;
        }
        /* Les notifications EVT n'existent qu'en version multi-clients :
         * elles ne sont pas la reponse attendue, on les saute. */
        if (strncmp(reponse, "EVT ", 4) == 0)
            continue;
        if (strcmp(reponse, "OK") == 0 || strncmp(reponse, "OK ", 3) == 0)
            return 1;
        if (strncmp(reponse, "ERR ", 4) == 0)
            return 0;
        fprintf(stderr, "Reponse inattendue : %s\n", reponse);
        return -1;
    }
}

/* Affiche le message d'une reponse "ERR CODE message". */
static void afficher_erreur(void) {
    const char *code = reponse + 4;
    const char *message = strchr(code, ' ');
    printf("Erreur : %s\n", message != NULL ? message + 1 : code);
}

/* Lit une ligne au clavier, sans le '\n'. Retourne 0, ou -1 en fin
 * d'entree (Ctrl+D), ou -2 si la saisie depasse la taille du tampon. */
static int lire_saisie(const char *invite, char *buf, size_t taille) {
    printf("%s", invite);
    fflush(stdout);
    if (fgets(buf, (int)taille, stdin) == NULL)
        return -1;
    size_t len = strlen(buf);
    if (len > 0 && buf[len - 1] == '\n') {
        buf[len - 1] = '\0';
        return 0;
    }
    if (feof(stdin))
        return 0;
    int c;
    while ((c = getchar()) != '\n' && c != EOF)
        ;                            /* vide le reste de la ligne */
    printf("Saisie trop longue.\n");
    return -2;
}

/* Lit un numero de ligne. Retourne 0 si un numero a ete lu, 1 si la saisie
 * est vide, -1 en fin d'entree, -2 si la saisie n'est pas un nombre. */
static int lire_numero(const char *invite, unsigned long *id) {
    char buf[64];
    int r = lire_saisie(invite, buf, sizeof buf);
    if (r != 0)
        return r;
    if (buf[0] == '\0')
        return 1;
    char *fin;
    errno = 0;
    *id = strtoul(buf, &fin, 10);
    if (!isdigit((unsigned char)buf[0]) || *fin != '\0' || errno == ERANGE) {
        printf("Numero invalide.\n");
        return -2;
    }
    return 0;
}

/* GET : demande le document au serveur et l'affiche. */
static int afficher_document(void) {
    int r = requete("GET");
    if (r <= 0) {
        if (r == 0)
            afficher_erreur();
        return r;
    }
    unsigned long rev, nb;
    if (sscanf(reponse, "OK %lu %lu", &rev, &nb) != 2) {
        fprintf(stderr, "Reponse GET mal formee.\n");
        return -1;
    }
    printf("\n");
    if (nb == 0)
        printf("(document vide)\n");
    derniere_ligne = 0;
    /* chaque ligne du document est "\n<id> <texte>" */
    char *p = strchr(reponse, '\n');
    while (p != NULL) {
        p++;
        char *suivante = strchr(p, '\n');
        if (suivante != NULL)
            *suivante = '\0';
        char *texte;
        unsigned long id = strtoul(p, &texte, 10);
        if (*texte == ' ')
            texte++;
        printf("%3lu  %s\n", id, texte);
        derniere_ligne = id;
        p = suivante;
    }
    return 1;
}

static int action_ajouter(void) {
    unsigned long apres;
    char texte[SAISIE_MAX];
    int r = lire_numero("Apres la ligne (Entree = a la fin, 0 = au debut) : ", &apres);
    if (r == -1)
        return -1;
    if (r == -2)
        return 0;
    if (r == 1)
        apres = derniere_ligne;
    r = lire_saisie("Texte : ", texte, sizeof texte);
    if (r != 0)
        return r == -1 ? -1 : 0;
    r = requete("ADD %lu %s", apres, texte);
    if (r == 0)
        afficher_erreur();
    return r < 0 ? -1 : 0;
}

static int action_modifier(void) {
    unsigned long id;
    char texte[SAISIE_MAX];
    int r = lire_numero("Ligne : ", &id);
    if (r == -1)
        return -1;
    if (r != 0)
        return 0;
    r = lire_saisie("Texte : ", texte, sizeof texte);
    if (r != 0)
        return r == -1 ? -1 : 0;
    r = requete("EDIT %lu %s", id, texte);
    if (r == 0)
        afficher_erreur();
    return r < 0 ? -1 : 0;
}

static int action_supprimer(void) {
    unsigned long id;
    int r = lire_numero("Ligne : ", &id);
    if (r == -1)
        return -1;
    if (r != 0)
        return 0;
    r = requete("DEL %lu", id);
    if (r == 0)
        afficher_erreur();
    return r < 0 ? -1 : 0;
}

/* Etablit la connexion TCP avec le serveur. Retourne la socket ou -1. */
static int se_connecter(const char *hote, const char *port) {
    /* getaddrinfo traduit le nom de la machine (ou l'adresse IP ecrite en
     * texte) et le port en une structure d'adresse prete pour connect(). */
    struct addrinfo criteres, *adresses;
    memset(&criteres, 0, sizeof criteres);
    criteres.ai_family = AF_INET;        /* IPv4 */
    criteres.ai_socktype = SOCK_STREAM;  /* TCP */
    int e = getaddrinfo(hote, port, &criteres, &adresses);
    if (e != 0) {
        fprintf(stderr, "Adresse du serveur %s : %s\n", hote, gai_strerror(e));
        return -1;
    }
    int s = -1;
    int erreur = 0;
    for (struct addrinfo *a = adresses; a != NULL; a = a->ai_next) {
        s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (s < 0) {
            erreur = errno;
            continue;
        }
        /* connect() envoie le SYN et bloque jusqu'a la fin de la poignee de
         * main en trois temps (SYN, SYN-ACK, ACK) ou jusqu'a l'echec. */
        if (connect(s, a->ai_addr, a->ai_addrlen) == 0)
            break;
        erreur = errno;
        close(s);
        s = -1;
    }
    freeaddrinfo(adresses);
    if (s < 0) {
        errno = erreur;
        perror("Connexion au serveur");
    }
    return s;
}

int main(int argc, char **argv) {
    if (argc < 2 || argc > 3) {
        fprintf(stderr, "Usage : %s <adresse-serveur> [port]\n", argv[0]);
        return EXIT_FAILURE;
    }
    const char *port = argc == 3 ? argv[2] : PORT_DEFAUT;
    signal(SIGPIPE, SIG_IGN);   /* une ecriture sur une connexion coupee
                                   doit donner une erreur, pas tuer le client */

    sock = se_connecter(argv[1], port);
    if (sock < 0)
        return EXIT_FAILURE;
    printf("Connecte a %s:%s\n", argv[1], port);

    /* Identification */
    char pseudo[64];
    for (;;) {
        int r = lire_saisie("Pseudo : ", pseudo, sizeof pseudo);
        if (r == -1)
            goto quitter;
        if (r == -2)
            continue;
        r = requete("LOGIN %s", pseudo);
        if (r < 0)
            goto coupure;
        if (r == 1)
            break;
        afficher_erreur();
    }

    if (afficher_document() < 0)
        goto coupure;

    for (;;) {
        char choix[16];
        printf("\n(a)jouter (m)odifier (s)upprimer (r)afraichir (q)uitter\n");
        int r = lire_saisie("> ", choix, sizeof choix);
        if (r == -1)
            goto quitter;
        if (r == -2)
            continue;
        switch (tolower((unsigned char)choix[0])) {
        case 'a': r = action_ajouter();   break;
        case 'm': r = action_modifier();  break;
        case 's': r = action_supprimer(); break;
        case 'r': r = 0;                  break;
        case 'q': goto quitter;
        default:
            printf("Choix inconnu.\n");
            continue;
        }
        if (r < 0) {
            if (feof(stdin))
                goto quitter;
            goto coupure;
        }
        /* on redemande le document au serveur pour voir son etat reel */
        if (afficher_document() < 0)
            goto coupure;
    }

quitter:
    /* QUIT : le serveur repond OK puis ferme ; on ferme aussi de notre cote */
    if (requete("QUIT") == 1)
        printf("Deconnecte.\n");
    close(sock);
    return EXIT_SUCCESS;

coupure:
    close(sock);
    return EXIT_FAILURE;
}
