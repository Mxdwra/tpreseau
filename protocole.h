/* Elements partages par le client et le serveur : constantes du protocole
 * et envoi/reception des trames (voir docs/PROTOCOL.md, section 2).
 *
 * Une trame = 4 octets de longueur (big-endian, ordre reseau) + le contenu.
 * TCP transporte un flux d'octets sans frontieres de messages : c'est cet
 * en-tete de longueur qui permet au recepteur de savoir ou un message finit.
 */
#ifndef PROTOCOLE_H
#define PROTOCOLE_H

#include <stddef.h>
#include <sys/types.h>

#define PORT_DEFAUT     "5050"
#define TRAME_MAX       65536   /* octets de contenu dans une trame */
#define LIGNE_MAX       256     /* octets de texte dans une ligne du document */
#define DOC_MAX_LIGNES  200
#define PSEUDO_MAX      16

/* Valeur renvoyee par recevoir_trame quand l'en-tete annonce une longueur
 * nulle ou superieure a TRAME_MAX. */
#define TRAME_INVALIDE  (-2)

/* Envoie une trame. Retourne 0 si tout est parti, -1 en cas d'erreur. */
int envoyer_trame(int sock, const char *contenu, size_t taille);

/* Envoie une chaine C comme une trame (sans le '\0' final). */
int envoyer_texte(int sock, const char *texte);

/* Recoit une trame dans buffer, qui doit pouvoir contenir TRAME_MAX + 1
 * octets. Le contenu est termine par '\0'.
 * Retourne la taille du contenu (> 0), 0 si l'autre cote a ferme la
 * connexion proprement, -1 en cas d'erreur, TRAME_INVALIDE si l'en-tete
 * est invalide. */
ssize_t recevoir_trame(int sock, char *buffer);

#endif
