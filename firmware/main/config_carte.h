/* config_carte.h - brochage et constantes de la carte (equivalent du fichier machine, 2.2)
 *
 * Les broches sont definies DANS CHAQUE MODULE (en tete de nom.h), au plus pres du code qui les
 * utilise : c'est la que l'on modifie le brochage lors du routage du PCB.
 * Ce fichier rassemble toutes ces definitions dans un seul tableau, pour :
 *   - avoir le brochage complet sous les yeux (resume du 4.5) ;
 *   - verifier au demarrage qu'aucune broche n'est utilisee deux fois (config_carte_verifier()).
 * Si un module gagne une broche : l'ajouter ici aussi.
 */
#pragma once

#include <stdbool.h>
#include "driver/gpio.h"
#include "camera.h"
#include "carte_sd.h"
#include "eclairage.h"
#include "buzzer.h"
#include "fins_course.h"
#include "flamme.h"
#include "laser.h"
#include "leds_etat.h"
#include "moteurs.h"
#include "securite.h"
#include "ventilateur.h"

typedef struct { gpio_num_t gpio; const char *signal; } broche_t;

/* Brochage de l'ESP32-S3-WROOM-1-N16 (schema electrique du 2026-12-15), par numero de GPIO.
 * Libres : GPIO 4 (SPR_IO1) et 15 (SPR_IO2), sur points de test ; 16 et 17, non connectees.
 * Les GPIO 35, 36 et 37 ne sont libres que sur la N16 (pas sur la N16R8, ou la PSRAM les prend). */
static const broche_t BROCHES[] = {
    { BUZZER_GPIO,          "CMD_BUZZER" },             /* 1 */
    { LED_ACTIVITE_GPIO,    "CMD_LED_ACT" },            /* 2 */
    { SECU_CAPOT_GPIO,      "COVER_CLOSED" },           /* 3 */
    { SECU_ALIM_GPIO,       "LASER_ALIM_PRESENTE" },    /* 5 */
    { FLAMME_AO1_GPIO,      "ADC_FLAMME_SENSOR1" },     /* 6 */
    { FLAMME_AO2_GPIO,      "ADC_FLAMME_SENSOR2" },     /* 7 */
    { FDC_Y_GPIO,           "STATE_END_Y" },            /* 8 */
    { MOT_X_STEP_GPIO,      "STEP_MOT_X" },             /* 9 */
    { MOT_X_DIR_GPIO,       "DIR_MOT_X" },              /* 10 */
    { MOT_Y_DIR_GPIO,       "DIR_MOT_Y" },              /* 11 */
    { MOT_Y_STEP_GPIO,      "STEP_MOT_Y" },             /* 12 */
    { MOT_EN_GPIO,          "EN_DRV_MOT" },             /* 13 */
    { SECU_BATTEMENT_GPIO,  "UC_BEAT" },                /* 14 */
    { FDC_X_GPIO,           "STATE_END_X" },            /* 18 */
#if FDC_Z_PRESENT
    { FDC_Z_GPIO,           "STATE_END_Z" },            /* 19 */
#endif
    { ECLAIRAGE_GPIO,       "CMD_LED_LASER" },          /* 20 */
    { MOT_Z_STEP_GPIO,      "STEP_MOT_Z" },             /* 21 */
    { CAM_TX_GPIO,          "TX_ESP32_CAM" },           /* 35 */
    { CAM_ALIM_GPIO,        "CMD_ESP_CAM" },            /* 36 */
    { LED_DEFAUT_GPIO,      "CMD_LED_DEF" },            /* 37 */
    { LED_WIFI_GPIO,        "CMD_LED_WIFI" },           /* 38 */
    { SD_CS_GPIO,           "SPI_CS_SD" },              /* 39 */
    { SD_MOSI_GPIO,         "SPI_MOSI_SD" },            /* 40 */
    { SD_SCK_GPIO,          "SPI_CLK_SD" },             /* 41 */
    { SD_MISO_GPIO,         "SPI_MISO_SD" },            /* 42 */
    { VENTILO_GPIO,         "CMD_FAN" },                /* 45 */
    { LASER_PWM_GPIO,       "CMD_LASER" },              /* 46 */
    { MOT_Z_DIR_GPIO,       "DIR_MOT_Z" },              /* 47 */
    { CAM_RX_GPIO,          "RX_ESP32_CAM" },           /* 48 */
};
#define NB_BROCHES (sizeof BROCHES / sizeof BROCHES[0])

/* Broches a ne jamais utiliser sur la N16 : 0 (BOOT), 26-32 (memoire flash), 43/44 (console UART0) */
static inline bool broche_interdite(gpio_num_t g)
{
    return g == 0 || (g >= 26 && g <= 32) || g == 43 || g == 44;
}
