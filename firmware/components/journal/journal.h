/* journal.h - interface du module journal (cahier des charges V0.6, 2.3.1)
 * Application : lignes horodatees, 200 dernieres, diffusion vers la page journal, ecriture sur la SD (F26)
 *
 * Role : garder une trace horodatee de ce qui se passe dans la machine.
 *   - Chaque ligne a la forme "12:04:31 [module] message" (heure reseau, sinon "+hh:mm:ss" depuis le demarrage).
 *   - Les JOURNAL_LIGNES dernieres lignes restent en memoire : la page journal les recoit a l'ouverture.
 *   - Les abonnes (serveur web) recoivent chaque nouvelle ligne en direct.
 *   - Si une carte SD est presente, chaque ligne est ajoutee au fichier JOURNAL_FICHIER_SD.
 *
 * Regle 4 du 2.3.1 ("tout passe par le journal") SANS que les pilotes connaissent ce module :
 * le journal s'accroche a la console d'ESP-IDF (esp_log). Tout message ESP_LOGI/W/E d'un module de
 * la graveuse arrive donc aussi dans le journal. Les pilotes gardent leurs ESP_LOGx habituels ;
 * les modules d'application peuvent utiliser journal_ecrire(), qui revient au meme.
 *
 * Utilisation :
 *     journal_init();                                   // en tout premier dans app_main
 *     journal_ecrire("etat_machine", "etat : %s", "pret");
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

/* ========================================================================================
 * REGLAGES
 * ======================================================================================== */
#define JOURNAL_LIGNES      200             /* lignes gardees en memoire */
#define JOURNAL_LONGUEUR    120             /* taille max d'une ligne (0 final compris) */
#define JOURNAL_FICHIER_SD  "journal.txt"   /* fichier sur la carte SD ; "" pour ne pas ecrire */
#define JOURNAL_FILE        32              /* lignes en attente de traitement */
#define JOURNAL_MAX_ABONNES 4

/* Modules dont les messages d'information (I) sont gardes. Les avertissements (W) et erreurs (E)
 * sont gardes pour TOUS les modules, ESP-IDF compris. Ajouter ici le nom (TAG) d'un nouveau module. */
#define JOURNAL_MODULES     "main", "fins_course", "moteurs", "laser", "ventilateur", "eclairage", \
                            "buzzer", "leds_etat", "flamme", "securite", "carte_sd", "camera", "wifi", \
                            "serveur_web", "etat_machine", "journal", "veille"

/* ========================================================================================
 * INTERFACE
 * ======================================================================================== */
typedef void (*journal_abonne_t)(const char *ligne);

/* Prepare le tampon, la tache et l'accroche a la console. A appeler en tout premier. */
esp_err_t journal_init(void);

/* Ecrit une ligne (format comme printf). Utilisable depuis n'importe quelle tache. */
void journal_ecrire(const char *module, const char *format, ...) __attribute__((format(printf, 2, 3)));

/* Ajoute une fonction prevenue a chaque nouvelle ligne (depuis la tache journal). */
esp_err_t journal_abonner(journal_abonne_t abonne);

/* Appelle fn pour chaque ligne gardee, de la plus ancienne a la plus recente.
 * fn est appelee sous le verrou du journal : elle ne doit pas ecrire dans le journal. */
void journal_parcourir(void (*fn)(const char *ligne, void *ctx), void *ctx);

/* ========================================================================================
 * MISE EN FORME (exposee pour le test unitaire)
 * ======================================================================================== */
/* Transforme une ligne de la console ESP-IDF ("I (1234) moteurs: X+10 mm\n") en
 * "[moteurs] X+10 mm" (sans l'heure). Renvoie false si la ligne n'est pas a garder. */
bool journal_filtrer(const char *console, char *sortie, size_t taille);
