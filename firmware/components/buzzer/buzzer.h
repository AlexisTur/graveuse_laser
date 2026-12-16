/* buzzer.h - interface du module buzzer (cahier des charges V0.6, 2.3.1)
 * Pilote : bips et motifs d'alarme : incendie, securite, fin de travail (F17, F23)
 *
 * Role : jouer des motifs sonores sur le buzzer actif (il sonne des qu'il est alimente).
 * Le module ne sait pas POURQUOI il sonne : etat_machine choisit le motif.
 * Un motif plus important remplace un motif moins important, jamais l'inverse
 * (un bip de touche ne coupe pas l'alarme incendie).
 *
 * Utilisation :
 *     buzzer_init();
 *     buzzer_jouer(BUZZER_INCENDIE);       // repete jusqu'a buzzer_arreter()
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "driver/gpio.h"

/* ========================================================================================
 * BROCHAGE - schema electrique du 2026-12-15
 * ======================================================================================== */
#define BUZZER_GPIO         GPIO_NUM_1  /* CMD_BUZZER -> MOSFET AO3400 (U13), pull-down R27 : muet au demarrage */
#define BUZZER_NIVEAU_SONNE 1           /* niveau qui fait sonner */

/* ========================================================================================
 * REGLAGES
 * ======================================================================================== */
#define BUZZER_PERIODE_MS   10      /* resolution des motifs */

/* ========================================================================================
 * INTERFACE
 * ======================================================================================== */
/* Motifs, du moins important au plus important (l'ordre sert de priorite) */
typedef enum {
    BUZZER_SILENCE = 0,
    BUZZER_BIP,             /* 1 bip court : commande acceptee */
    BUZZER_REFUS,           /* 2 bips courts : commande refusee */
    BUZZER_FIN_TRAVAIL,     /* 3 bips : gravure terminee */
    BUZZER_DEFAUT,          /* bip long toutes les 3 s, repete */
    BUZZER_SECURITE,        /* 0,5 s / 0,5 s, repete : chaine declenchee */
    BUZZER_INCENDIE,        /* 0,15 s / 0,15 s, repete : flamme */
    BUZZER_NB_MOTIFS
} buzzer_motif_t;

esp_err_t buzzer_init(void);

/* Joue un motif s'il est au moins aussi important que celui en cours. */
void buzzer_jouer(buzzer_motif_t motif);

/* Arrete tout motif (y compris les alarmes). */
void buzzer_arreter(void);

buzzer_motif_t buzzer_motif_en_cours(void);

/* Calcul (expose pour le test) : le buzzer doit-il sonner t ms apres le debut du motif ?
 * *fini passe a true quand un motif non repete est termine. */
bool buzzer_motif_sonne(buzzer_motif_t motif, uint32_t t_ms, bool *fini);
