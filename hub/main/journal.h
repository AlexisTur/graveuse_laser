/*
 * ============================================================================
 *  Module journal  (cahier des charges V0.6 : F26, page journal)
 * ============================================================================
 *  Role : garder une trace horodatee de tout ce qui se passe dans la machine.
 *
 *  - Chaque ligne a la forme   "12:04:31 [module] message"
 *    (heure reelle si le hub l'a recue par le reseau, sinon "+hh:mm:ss" depuis le demarrage).
 *  - Chaque ligne est aussi ecrite sur la console serie (ESP_LOGI), comme avant.
 *  - Les JOURNAL_LIGNES dernieres lignes sont gardees en memoire : la page journal
 *    les recoit quand elle s'ouvre.
 *  - Un "abonne" (le serveur web) est prevenu a chaque nouvelle ligne pour l'envoyer
 *    en direct aux pages ouvertes.
 *
 *  Regle d'usage (§2.3.1, regle 4) : les modules ecrivent leurs messages avec
 *  journal_ecrire() plutot qu'avec printf/ESP_LOGI, pour qu'ils apparaissent aussi sur la page.
 *
 *  Exemple :
 *      journal_ecrire("moteurs", "X%+g mm -> X = %.1f mm", pas, x);
 *
 *  Utilisable depuis n'importe quelle tache (protege par un verrou).
 *  journal_init() doit etre appele en tout premier.
 */
#pragma once
#include <stddef.h>

#define JOURNAL_LIGNES      200     /* nombre de lignes gardees en memoire */
#define JOURNAL_LONGUEUR    120     /* taille max d'une ligne, 0 final compris : au-dela, la ligne est coupee */

/* Fonction appelee a chaque nouvelle ligne (une seule a la fois peut etre abonnee) */
typedef void (*journal_abonne_t)(const char *ligne);

/* Prepare le module. A appeler avant tout journal_ecrire(). */
void journal_init(void);

/* Ajoute une ligne. module = nom court du module qui ecrit ; format = comme printf. */
void journal_ecrire(const char *module, const char *format, ...) __attribute__((format(printf, 2, 3)));

/* Enregistre la fonction a prevenir a chaque nouvelle ligne (NULL pour arreter). */
void journal_abonner(journal_abonne_t abonne);

/* Appelle fn(ligne, ctx) pour chaque ligne gardee, de la plus ancienne a la plus recente.
 * Attention : fn est appelee sous le verrou du journal, elle ne doit pas appeler journal_ecrire(). */
void journal_parcourir(void (*fn)(const char *ligne, void *ctx), void *ctx);
