/* laser.h - interface du module laser (cahier des charges V0.6, 2.3.1)
 * Pilote : PWM 0-100 %, <= 5 kHz, eteint par defaut (F3)
 *
 * Role : produire le signal de commande TTL du module laser (Laser Tree LT-20W-A, 2.5).
 * Le signal passe par le buffer 74AHCT1G125, bloque par la chaine de securite (6.1) : ce module
 * ne peut donc jamais allumer le laser si la chaine est declenchee. Il ne connait pas la securite :
 * c'est etat_machine qui l'eteint quand la chaine se declenche.
 *
 * REGLE : laser_init() doit etre appelee AVANT le demarrage du Wi-Fi (6.1, "PWM a 0 avant tout").
 *
 * Utilisation :
 *     laser_init();                 // sortie a 0 %
 *     laser_puissance(25.0f);       // 25 %
 *     laser_eteindre();             // 0 %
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
#define LASER_PWM_GPIO      GPIO_NUM_46     /* CMD_LASER -> entree A du 74AHCT1G125 (sortie PWM_LASER en 5 V).
                                             * Broche de strapping : la pull-down R47 la garde basse au demarrage. */

/* ========================================================================================
 * REGLAGES
 * ======================================================================================== */
#define LASER_FREQ_HZ       1000            /* 1 kHz par defaut (manuel du module) */
#define LASER_FREQ_MAX_HZ   5000            /* limite du module : 0-5 kHz */
#define LASER_RESOLUTION    LEDC_TIMER_12_BIT   /* 4096 pas : 0,025 % */
#define LASER_PUISSANCE_MAX 100.0f          /* plafond logiciel en % (ex. 80 pour menager la diode) */

/* Ressources LEDC utilisees (une minuterie et un canal par sortie PWM de la carte) */
#define LASER_LEDC_TIMER    LEDC_TIMER_0
#define LASER_LEDC_CANAL    LEDC_CHANNEL_0

/* ========================================================================================
 * INTERFACE
 * ======================================================================================== */
/* Configure la sortie PWM a 0 %. ESP_ERR_INVALID_STATE si deja fait. */
esp_err_t laser_init(void);

/* Regle la puissance en % (bornee entre 0 et LASER_PUISSANCE_MAX). */
esp_err_t laser_puissance(float pourcent);

/* Met la sortie a 0 %. Utilisable a tout moment, meme avant laser_init(). */
void laser_eteindre(void);

/* Puissance actuellement demandee, en %. */
float laser_puissance_actuelle(void);

/* Change la frequence (1 a LASER_FREQ_MAX_HZ). La puissance est conservee. */
esp_err_t laser_frequence(uint32_t hz);

/* ========================================================================================
 * CALCUL (expose pour le test unitaire)
 * ======================================================================================== */
/* Rapport cyclique LEDC correspondant a un pourcentage (borne entre 0 et LASER_PUISSANCE_MAX). */
uint32_t laser_rapport(float pourcent);
