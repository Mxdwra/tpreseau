#define _POSIX_C_SOURCE 200809L
#include "document.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Format du fichier :
 *     NOTEPAD <rev> <prochain_id>
 *     <id> <texte>
 *     <id> <texte>
 *     ...
 * La premiere ligne garde la revision et le prochain ID, pour que les IDs
 * ne soient jamais reutilises, meme apres un redemarrage du serveur. */
#define MARQUEUR "NOTEPAD"

int doc_trouver(const Document *d, unsigned long id) {
    for (int i = 0; i < d->nb; i++)
        if (d->lignes[i].id == id)
            return i;
    return -1;
}

int doc_sauver(const Document *d) {
    /* On ecrit dans un fichier temporaire puis on le renomme : rename() est
     * atomique, donc un arret brutal ne laisse jamais un fichier a moitie
     * ecrit. */
    char tmp[sizeof d->chemin + 8];
    snprintf(tmp, sizeof tmp, "%s.tmp", d->chemin);
    FILE *f = fopen(tmp, "w");
    if (f == NULL)
        return -1;
    fprintf(f, "%s %lu %lu\n", MARQUEUR, d->rev, d->prochain_id);
    for (int i = 0; i < d->nb; i++)
        fprintf(f, "%lu %s\n", d->lignes[i].id, d->lignes[i].texte);
    if (ferror(f)) {
        fclose(f);
        remove(tmp);
        return -1;
    }
    if (fclose(f) != 0 || rename(tmp, d->chemin) != 0) {
        remove(tmp);
        return -1;
    }
    return 0;
}

int doc_charger(Document *d, const char *chemin) {
    d->nb = 0;
    d->rev = 0;
    d->prochain_id = 1;
    if (strlen(chemin) >= sizeof d->chemin) {
        errno = ENAMETOOLONG;
        return -1;
    }
    strcpy(d->chemin, chemin);

    FILE *f = fopen(chemin, "r");
    if (f == NULL) {
        if (errno != ENOENT)
            return -1;
        /* Le fichier n'existe pas : le serveur le cree, vide. */
        return doc_sauver(d) == 0 ? 1 : -1;
    }

    char ligne[LIGNE_MAX + 32];   /* ID (20 chiffres max) + espace + texte + \n */
    unsigned long rev, prochain;
    if (fgets(ligne, sizeof ligne, f) == NULL
        || sscanf(ligne, MARQUEUR " %lu %lu", &rev, &prochain) != 2
        || prochain == 0)
        goto mal_forme;

    while (fgets(ligne, sizeof ligne, f) != NULL) {
        size_t len = strlen(ligne);
        if (len > 0 && ligne[len - 1] == '\n')
            ligne[--len] = '\0';
        else if (!feof(f))
            goto mal_forme;            /* ligne trop longue */
        if (!isdigit((unsigned char)ligne[0]))
            goto mal_forme;
        char *fin;
        unsigned long id = strtoul(ligne, &fin, 10);
        if (*fin != ' ' || id == 0 || id >= prochain
            || strlen(fin + 1) > LIGNE_MAX
            || d->nb >= DOC_MAX_LIGNES || doc_trouver(d, id) >= 0)
            goto mal_forme;
        d->lignes[d->nb].id = id;
        strcpy(d->lignes[d->nb].texte, fin + 1);
        d->nb++;
    }
    if (ferror(f))
        goto mal_forme;
    fclose(f);
    d->rev = rev;
    d->prochain_id = prochain;
    return 0;

mal_forme:
    fclose(f);
    errno = EINVAL;
    return -1;
}

int doc_ajouter(Document *d, unsigned long id_apres, const char *texte,
                unsigned long *nouvel_id) {
    int pos = 0;                       /* id_apres = 0 : tout au debut */
    if (id_apres != 0) {
        int i = doc_trouver(d, id_apres);
        if (i < 0)
            return DOC_PAS_DE_LIGNE;
        pos = i + 1;
    }
    if (strlen(texte) > LIGNE_MAX)
        return DOC_TROP_LONG;
    if (d->nb >= DOC_MAX_LIGNES)
        return DOC_PLEIN;
    /* decale les lignes suivantes d'une case pour faire de la place */
    memmove(&d->lignes[pos + 1], &d->lignes[pos],
            (size_t)(d->nb - pos) * sizeof(Ligne));
    d->lignes[pos].id = d->prochain_id++;
    strcpy(d->lignes[pos].texte, texte);
    d->nb++;
    d->rev++;
    *nouvel_id = d->lignes[pos].id;
    return DOC_OK;
}

int doc_modifier(Document *d, unsigned long id, const char *texte) {
    int i = doc_trouver(d, id);
    if (i < 0)
        return DOC_PAS_DE_LIGNE;
    if (strlen(texte) > LIGNE_MAX)
        return DOC_TROP_LONG;
    strcpy(d->lignes[i].texte, texte);
    d->rev++;
    return DOC_OK;
}

int doc_supprimer(Document *d, unsigned long id) {
    int i = doc_trouver(d, id);
    if (i < 0)
        return DOC_PAS_DE_LIGNE;
    memmove(&d->lignes[i], &d->lignes[i + 1],
            (size_t)(d->nb - i - 1) * sizeof(Ligne));
    d->nb--;
    d->rev++;
    return DOC_OK;
}
