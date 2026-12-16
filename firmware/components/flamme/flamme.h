/* flamme.h - interface du module flamme (cahier des charges V0.6, 2.3.1)
 * Pilote : lecture analogique (ADC1) des 2 capteurs de flamme, detection (F23)
 *
 * Role : mesurer l'intensite infrarouge vue par les 2 capteurs (module YG1006 + LM393, 6.1) et
 * signaler une flamme. IMPORTANT : sur le schema du 2026-12-15, les capteurs ne sont relies qu'a
 * l'ADC (prises 3 broches : 3,3 V, signal analogique, masse) et PAS a la chaine materielle.
 * La detection est donc LOGICIELLE : etat_machine coupe le PWM et arrete le battement du chien de
 * garde (securite_bloquer_laser), ce qui bloque le laser par le materiel en ~1 s.
 *
 * Detection : intensite >= FLAMME_SEUIL_PCT pendant FLAMME_DUREE_MS.
 *
 * Utilisation :
 *     flamme_init();
 *     flamme_abonner(alerte, NULL);
 *     printf("%.0f %%\n", flamme_niveau(0));
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "driver/gpio.h"

/* ========================================================================================
 * BROCHAGE - schema electrique du 2026-12-15 (filtre 100 nF par entree : C11, C13)
 * ======================================================================================== */
#define FLAMME_AO1_GPIO     GPIO_NUM_6      /* ADC_FLAMME_SENSOR1 (CN2) : ADC1_CH5 (l'ADC2 est pris par le Wi-Fi) */
#define FLAMME_AO2_GPIO     GPIO_NUM_7      /* ADC_FLAMME_SENSOR2 (CN3) : ADC1_CH6 */

/* ========================================================================================
 * CAPTEUR (module LM393 du commerce, sortie analogique) [A VERIFIER sur les modules recus]
 * ======================================================================================== */
#define FLAMME_AO_INVERSE   1       /* 1 : plus il y a d'IR, plus la tension baisse (cas habituel) */

/* ========================================================================================
 * REGLAGES [A REGLER par essais : briquet = detection, decoupe normale = rien (6.1)]
 * ======================================================================================== */
#define FLAMME_PERIODE_MS   20      /* 50 mesures/s : suffit pour voir le scintillement (< 20 Hz) */
#define FLAMME_MOYENNE      5       /* moyenne glissante sur 5 mesures (100 ms) */
#define FLAMME_SEUIL_PCT    60.0f   /* intensite consideree comme une flamme */
#define FLAMME_DUREE_MS     500     /* duree minimale au-dessus du seuil (une braise de decoupe est breve) */
#define FLAMME_FIN_MS       2000    /* duree sous le seuil avant de declarer la flamme eteinte */

/* ========================================================================================
 * INTERFACE
 * ======================================================================================== */
#define FLAMME_NB_CAPTEURS  2

/* Fonction appelee quand la detection change (depuis la tache du module : courte, non bloquante).
 * capteur : celui qui a declenche (0 ou 1), -1 a l'extinction. */
typedef void (*flamme_cb_t)(bool detectee, int capteur, void *ctx);

esp_err_t flamme_init(void);
float flamme_niveau(int capteur);           /* intensite IR moyennee, 0 a 100 % */
bool flamme_detectee(void);
esp_err_t flamme_abonner(flamme_cb_t cb, void *ctx);    /* une seule fonction */

/* ========================================================================================
 * CALCULS (exposes pour le test unitaire)
 * ======================================================================================== */
/* Mesure brute de l'ADC (0 a 4095) -> intensite en % */
float flamme_pourcent(int brut);

/* Decision de detection : a appeler a chaque mesure. Renvoie true si l'etat "detectee" change. */
typedef struct {
    bool detectee;
    uint32_t au_dessus_ms, en_dessous_ms;
} flamme_decision_t;
bool flamme_decider(flamme_decision_t *d, float niveau_max, uint32_t dt_ms);
