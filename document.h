/* Le document partage, tenu par le serveur : une liste ordonnee de lignes,
 * chacune identifiee par un ID qui ne change jamais et n'est jamais reutilise.
 * Le document est sauvegarde dans un fichier texte apres chaque modification.
 */
#ifndef DOCUMENT_H
#define DOCUMENT_H

#include "protocole.h"

typedef struct {
    unsigned long id;
    char texte[LIGNE_MAX + 1];
} Ligne;

typedef struct {
    Ligne lignes[DOC_MAX_LIGNES];   /* dans l'ordre du document */
    int nb;                         /* nombre de lignes */
    unsigned long prochain_id;      /* ID de la prochaine ligne creee */
    unsigned long rev;              /* revision : +1 a chaque modification */
    char chemin[256];               /* fichier de sauvegarde */
} Document;

/* Resultats des operations de modification */
enum {
    DOC_OK = 0,
    DOC_PAS_DE_LIGNE,   /* -> ERR NO_LINE */
    DOC_TROP_LONG,      /* -> ERR TOO_LONG */
    DOC_PLEIN           /* -> ERR DOC_FULL */
};

/* Charge le document depuis chemin. Si le fichier n'existe pas, le cree
 * (document vide). Retourne 1 si le fichier a ete cree, 0 s'il a ete lu,
 * -1 en cas d'erreur (fichier illisible ou mal forme). */
int doc_charger(Document *d, const char *chemin);

/* Ecrit le document dans son fichier. Retourne 0, ou -1 en cas d'erreur. */
int doc_sauver(const Document *d);

/* Position de la ligne id dans le tableau, ou -1 si elle n'existe pas. */
int doc_trouver(const Document *d, unsigned long id);

/* Insere une ligne apres la ligne id_apres (0 = au debut). */
int doc_ajouter(Document *d, unsigned long id_apres, const char *texte,
                unsigned long *nouvel_id);

/* Remplace le texte de la ligne id. */
int doc_modifier(Document *d, unsigned long id, const char *texte);

/* Supprime la ligne id. */
int doc_supprimer(Document *d, unsigned long id);

#endif
