/* leds_etat.h - interface du module leds_etat (cahier des charges V0.6, 2.3.1)
 * Pilote : LEDs Wi-Fi, activite, defaut (F6)
 *
 * Role : allumer, eteindre ou faire clignoter les 3 LEDs de face avant. Le module ne sait pas ce
 * qu'elles veulent dire : c'est etat_machine qui choisit (ex. Wi-Fi en point d'acces = clignotement lent).
 *
 * Utilisation :
 *     leds_etat_init();
 *     leds_etat_regler(LED_WIFI, LED_CLIGNOTE_LENT);
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "driver/gpio.h"

/* ========================================================================================
 * BROCHAGE - schema electrique du 2026-12-15 (chaque LED est commandee par un MOSFET AO3400)
 * ======================================================================================== */
#define LED_WIFI_GPIO       GPIO_NUM_38     /* CMD_LED_WIFI -> U22 */
#define LED_ACTIVITE_GPIO   GPIO_NUM_2      /* CMD_LED_ACT  -> U21 */
#define LED_DEFAUT_GPIO     GPIO_NUM_37     /* CMD_LED_DEF  -> U23 (libre sur la N16, PAS sur la N16R8) */

/* Niveau de la broche qui ALLUME la LED : 1 (MOSFET canal N, LED alimentee en 5 V) */
#define LED_NIVEAU_ALLUME   1

/* ========================================================================================
 * REGLAGES (en ms)
 * ======================================================================================== */
#define LED_PERIODE_MS      50      /* pas de la minuterie : toutes les durees en sont des multiples */
#define LED_LENT_MS         1000    /* periode du clignotement lent */
#define LED_RAPIDE_MS       200     /* periode du clignotement rapide */
#define LED_ECLAT_MS        50      /* duree de l'eclat (flash bref) */
#define LED_ECLAT_PERIODE   2000    /* un eclat toutes les 2 s */

/* ========================================================================================
 * INTERFACE
 * ======================================================================================== */
typedef enum { LED_WIFI = 0, LED_ACTIVITE, LED_DEFAUT, LED_NB } led_t;

typedef enum {
    LED_ETEINTE = 0,
    LED_ALLUMEE,
    LED_CLIGNOTE_LENT,      /* 0,5 s allumee / 0,5 s eteinte */
    LED_CLIGNOTE_RAPIDE,    /* 0,1 s / 0,1 s : attention requise */
    LED_ECLAT,              /* bref flash toutes les 2 s : "en veille, mais vivant" */
} led_mode_t;

esp_err_t leds_etat_init(void);                     /* toutes eteintes */
void leds_etat_regler(led_t led, led_mode_t mode);
led_mode_t leds_etat_mode(led_t led);

/* Calcul (expose pour le test) : la LED doit-elle etre allumee a l'instant t (ms) dans ce mode ? */
bool leds_mode_allumee(led_mode_t mode, uint32_t t_ms);
