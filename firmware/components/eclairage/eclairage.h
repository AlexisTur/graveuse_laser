/* eclairage.h - interface du module eclairage (cahier des charges V0.6, 2.3.1)
 * Pilote : LED de tete / caisson, gradation (F5)
 *
 * Role : regler l'eclairage du caisson (utile pour la camera), de 0 a 100 %.
 * Le passage d'une luminosite a l'autre est progressif (fondu materiel du LEDC).
 *
 * Utilisation :
 *     eclairage_init();
 *     eclairage_regler(80.0f);     // 80 %
 */
#pragma once

#include <stdint.h>
#include "esp_err.h"
#include "driver/gpio.h"
#include "driver/ledc.h"

/* ========================================================================================
 * BROCHAGE - schema electrique du 2026-12-15
 * ======================================================================================== */
#define ECLAIRAGE_GPIO          GPIO_NUM_20     /* CMD_LED_LASER -> MOSFET AO3400 (U8), pull-down R18.
                                                 * Ligne D+ de l'USB natif : l'eclairage peut s'allumer un
                                                 * instant au reset, avant eclairage_init() */

/* ========================================================================================
 * REGLAGES
 * ======================================================================================== */
#define ECLAIRAGE_FREQ_HZ       25000           /* >= 20 kHz (4.5) : pas de scintillement sur la camera */
#define ECLAIRAGE_RESOLUTION    LEDC_TIMER_10_BIT
#define ECLAIRAGE_FONDU_MS      300             /* duree du fondu entre deux luminosites (0 = immediat) */
#define ECLAIRAGE_GAMMA         1               /* 1 : correction de luminosite (l'oeil percoit 50 % comme ~22 %) */
#define ECLAIRAGE_LEDC_TIMER    LEDC_TIMER_2
#define ECLAIRAGE_LEDC_CANAL    LEDC_CHANNEL_2

/* ========================================================================================
 * INTERFACE
 * ======================================================================================== */
esp_err_t eclairage_init(void);                 /* eteint au depart */
esp_err_t eclairage_regler(float pourcent);     /* 0 a 100 % (luminosite percue) */
float eclairage_niveau(void);                   /* derniere valeur demandee, en % */

/* Calcul (expose pour le test) : rapport cyclique LEDC pour une luminosite percue en % */
uint32_t eclairage_rapport(float pourcent);
