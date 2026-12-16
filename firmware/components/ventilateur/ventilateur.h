/* ventilateur.h - interface du module ventilateur (cahier des charges V0.6, 2.3.1)
 * Pilote : sortie AUX1 allumee/eteinte, PWM possible (F4, F20)
 *
 * Role : commander le ventilateur d'extraction des fumees, branche sur la sortie AUX1
 * (MOSFET avec pull-down de grille : arrete au demarrage).
 *
 * Utilisation :
 *     ventilateur_init();
 *     ventilateur_allumer(true);       // 100 %
 *     ventilateur_vitesse(60.0f);      // 60 %, si le ventilateur accepte le PWM
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "driver/gpio.h"
#include "driver/ledc.h"

/* ========================================================================================
 * BROCHAGE - schema electrique du 2026-12-15
 * ======================================================================================== */
#define VENTILO_GPIO        GPIO_NUM_45     /* CMD_FAN -> MOSFET AO3400 (U9). Broche de strapping (tension de la
                                             * flash) : DOIT etre basse au demarrage, garanti par R19 (10 kOhm) */

/* ========================================================================================
 * REGLAGES
 * ======================================================================================== */
#define VENTILO_FREQ_HZ     25000           /* 25 kHz : au-dessus de l'audible, pas de sifflement */
#define VENTILO_RESOLUTION  LEDC_TIMER_10_BIT
#define VENTILO_MIN_PCT     30.0f           /* en dessous, un ventilateur 12 V cale souvent : 0 ou >= 30 %
                                             * [A REGLER selon le ventilateur] */
#define VENTILO_LEDC_TIMER  LEDC_TIMER_1
#define VENTILO_LEDC_CANAL  LEDC_CHANNEL_1

/* ========================================================================================
 * INTERFACE
 * ======================================================================================== */
esp_err_t ventilateur_init(void);                   /* arrete au depart */
esp_err_t ventilateur_allumer(bool allume);         /* 100 % ou 0 % */
esp_err_t ventilateur_vitesse(float pourcent);      /* 0 %, ou entre VENTILO_MIN_PCT et 100 % */
float ventilateur_vitesse_actuelle(void);           /* en % */
bool ventilateur_allume(void);                      /* vitesse > 0 */

/* Calcul (expose pour le test) : vitesse effective appliquee pour une demande en % */
float ventilateur_borner(float pourcent);
