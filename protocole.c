#define _POSIX_C_SOURCE 200809L
#include "protocole.h"

#include <arpa/inet.h>   /* htonl, ntohl */
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>

/* send() peut n'envoyer qu'une partie des octets demandes (tampon d'emission
 * plein) : on boucle jusqu'a ce que tout soit parti. */
static int envoyer_tout(int sock, const char *data, size_t taille) {
    while (taille > 0) {
        ssize_t n = send(sock, data, taille, 0);
        if (n < 0) {
            if (errno == EINTR)   /* interrompu par un signal : on recommence */
                continue;
            return -1;
        }
        data += n;
        taille -= (size_t)n;
    }
    return 0;
}

/* recv() rend ce qui est arrive, pas forcement tout ce qu'on attend : une
 * trame peut arriver en plusieurs morceaux. On boucle jusqu'a avoir taille
 * octets. Retourne 1 si tout est recu, 0 si la connexion est fermee avant le
 * premier octet, -1 en cas d'erreur ou de fermeture au milieu. */
static int recevoir_tout(int sock, char *data, size_t taille) {
    size_t recus = 0;
    while (recus < taille) {
        ssize_t n = recv(sock, data + recus, taille - recus, 0);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (n == 0) {             /* fin de flux : l'autre cote a ferme */
            if (recus == 0)
                return 0;
            errno = ECONNRESET;
            return -1;
        }
        recus += (size_t)n;
    }
    return 1;
}

int envoyer_trame(int sock, const char *contenu, size_t taille) {
    if (taille == 0 || taille > TRAME_MAX) {
        errno = EMSGSIZE;
        return -1;
    }
    /* En-tete et contenu sont copies dans un seul tampon et partent en un
     * seul send(). Deux petits send() a la suite peuvent etre retardes par
     * l'algorithme de Nagle combine a l'acquittement differe de TCP. */
    char paquet[4 + TRAME_MAX];
    uint32_t longueur = htonl((uint32_t)taille);   /* ordre de l'hote -> ordre reseau */
    memcpy(paquet, &longueur, 4);
    memcpy(paquet + 4, contenu, taille);
    return envoyer_tout(sock, paquet, 4 + taille);
}

int envoyer_texte(int sock, const char *texte) {
    return envoyer_trame(sock, texte, strlen(texte));
}

ssize_t recevoir_trame(int sock, char *buffer) {
    uint32_t longueur;
    int r = recevoir_tout(sock, (char *)&longueur, 4);
    if (r <= 0)
        return r;
    uint32_t taille = ntohl(longueur);             /* ordre reseau -> ordre de l'hote */
    if (taille == 0 || taille > TRAME_MAX)
        return TRAME_INVALIDE;
    if (recevoir_tout(sock, buffer, taille) != 1)
        return -1;
    buffer[taille] = '\0';
    return (ssize_t)taille;
}
