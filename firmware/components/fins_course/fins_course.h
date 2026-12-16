/* fins_course.h - interface du module fins_course (cahier des charges V0.6, 2.3.1)
 * Pilote : lecture filtree (anti-rebond) de X/Y/Z_MIN (F2, F24)
 *
 * Role : lire les 3 fins de course et dire, pour chaque axe, s'il est appuye.
 * Un pilote ne connait pas les autres modules : il ne decide de rien (pas d'arret moteur, pas de
 * message a la page). Il previent ses abonnes quand un etat change ; c'est etat_machine qui agit.
 *
 * Utilisation :
 *     fins_course_init();                          // une fois au demarrage
 *     if (fins_course_appuye(FDC_AXE_X)) { ... }   // lecture a tout moment
 *     fins_course_abonner(ma_fonction, NULL);      // etre prevenu des changements
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "driver/gpio.h"

/* ========================================================================================
 * BROCHAGE - schema electrique du 2026-12-15 (ESP32-S3-WROOM-1-N16)
 * Si le PCB change, il suffit de modifier ces lignes.
 * ======================================================================================== */
#define FDC_X_GPIO          GPIO_NUM_18     /* STATE_END_X */
#define FDC_Y_GPIO          GPIO_NUM_8      /* STATE_END_Y */
#define FDC_Z_GPIO          GPIO_NUM_19     /* STATE_END_Z (ligne D- de l'USB natif, non utilise) */

/* 1 : fin de course Z cablee. 0 : mise au point Z manuelle, broche Z non utilisee
 * (fins_course_appuye(FDC_AXE_Z) renvoie alors toujours false). */
#define FDC_Z_PRESENT       1

/* ========================================================================================
 * CABLAGE
 * ======================================================================================== */
/* Niveau lu quand l'interrupteur est APPUYE.
 * Cablage NF (normalement ferme) + pull-up 10 kOhm et filtre RC 10 kOhm / 100 nF (160 Hz) sur la carte :
 *   - au repos, le contact est ferme et relie l'entree a la masse -> niveau 0 ;
 *   - appuye, le contact s'ouvre et la pull-up tire l'entree a 3,3 V -> niveau 1.
 * Avantage du NF : un fil coupe ou debranche se lit aussi "appuye". La machine refuse alors de
 * bouger au lieu de foncer dans la butee. Mettre 0 pour un cablage NO (normalement ouvert). */
#define FDC_NIVEAU_APPUYE   1

/* La carte a des pull-up externes de 10 kOhm (4.5) : pas besoin de celle de l'ESP32.
 * Mettre 1 pour essayer sur une carte de developpement sans resistance. */
#define FDC_PULLUP_INTERNE  0

/* ========================================================================================
 * FILTRAGE ANTI-REBOND
 * Le filtre RC de la carte enleve deja l'essentiel des parasites. En plus, le logiciel lit les
 * entrees toutes les FDC_PERIODE_US et n'accepte un changement que s'il est vu FDC_ANTIREBOND_NB
 * fois de suite. Reaction en 5 ms : a 10 mm/s (prise d'origine), l'axe avance de 0,05 mm.
 * ======================================================================================== */
#define FDC_PERIODE_US      1000    /* une lecture par milliseconde */
#define FDC_ANTIREBOND_NB   5       /* lectures identiques consecutives pour valider un changement */

#define FDC_MAX_ABONNES     4       /* nombre de fonctions qui peuvent etre prevenues */

/* ========================================================================================
 * INTERFACE
 * ======================================================================================== */
typedef enum {
    FDC_AXE_X = 0,
    FDC_AXE_Y,
    FDC_AXE_Z,
    FDC_NB_AXES
} fdc_axe_t;

/* Fonction appelee a chaque changement d'etat filtre.
 * ATTENTION : elle est appelee depuis la tache des minuteries (esp_timer). Elle doit etre courte et
 * ne jamais bloquer : poster un evenement ou remplir une file FreeRTOS, puis rendre la main. */
typedef void (*fins_course_cb_t)(fdc_axe_t axe, bool appuye, void *ctx);

/* Configure les entrees et lance la lecture periodique.
 * L'etat lu au demarrage devient l'etat initial : aucun evenement n'est envoye pour lui.
 * Renvoie ESP_ERR_INVALID_STATE si deja initialise, ou l'erreur de la configuration GPIO. */
esp_err_t fins_course_init(void);

/* Etat filtre d'un axe : true = appuye (ou fil coupe en cablage NF). false si axe invalide. */
bool fins_course_appuye(fdc_axe_t axe);

/* Les 3 etats en un octet : bit 0 = X, bit 1 = Y, bit 2 = Z (1 = appuye). */
uint8_t fins_course_etats(void);

/* Niveau electrique lu a l'instant, sans filtre (0 ou 1, -1 si axe invalide). Pour le diagnostic. */
int fins_course_niveau_brut(fdc_axe_t axe);

/* Ajoute une fonction prevenue a chaque changement. ESP_ERR_NO_MEM si FDC_MAX_ABONNES atteint. */
esp_err_t fins_course_abonner(fins_course_cb_t cb, void *ctx);

/* Nom de l'axe pour les messages : "X", "Y", "Z" (ou "?"). */
const char *fins_course_nom(fdc_axe_t axe);

/* ========================================================================================
 * FILTRE (expose pour le test unitaire, qui le verifie sans materiel)
 * ======================================================================================== */
typedef struct {
    bool    stable;     /* etat valide */
    uint8_t compteur;   /* lectures consecutives differentes de l'etat valide */
} fdc_filtre_t;

/* Donne une nouvelle lecture au filtre. Renvoie true si l'etat valide vient de changer. */
bool fdc_filtrer(fdc_filtre_t *f, bool lu);
