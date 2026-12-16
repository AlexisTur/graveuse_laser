/* moteurs.h - interface du module moteurs (cahier des charges V0.6, 2.3.1)
 * Pilote : pas STEP/DIR (GPIO directs), ENABLE, deplacements relatifs, prise d'origine (F1, F2, F19)
 *
 * Role : deplacer les axes X, Y, Z d'une distance donnee en mm, en ligne droite (les 3 axes
 * arrivent ensemble), avec une rampe d'acceleration et de deceleration.
 * Les deplacements sont mis en file : on peut en demander plusieurs a la suite.
 *
 * Le module ne lit PAS les fins de course (regle 1 du 2.3.1) : la prise d'origine est menee par
 * etat_machine, qui lance un deplacement vers la butee et appelle moteurs_arreter() quand le
 * fin de course est appuye, puis moteurs_definir_position().
 *
 * Utilisation :
 *     moteurs_init();
 *     moteurs_deplacer(10, 0, 0, 20);          // X + 10 mm a 20 mm/s
 *     while (moteurs_occupe()) vTaskDelay(1);
 *     printf("%.2f\n", moteurs_position(MOT_X));
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "driver/gpio.h"

/* ========================================================================================
 * BROCHAGE - schema electrique du 2026-12-15 (3 drivers StepStick A4988, micro-pas 1/16 cable en dur)
 * ======================================================================================== */
#define MOT_EN_GPIO         GPIO_NUM_13     /* EN_DRV_MOT : commun aux 3 drivers */
#define MOT_EN_ACTIF        0               /* ENABLE actif BAS (pull-up R50 10 kOhm : drivers coupes au demarrage) */

#define MOT_X_STEP_GPIO     GPIO_NUM_9      /* STEP_MOT_X */
#define MOT_X_DIR_GPIO      GPIO_NUM_10     /* DIR_MOT_X */
#define MOT_Y_STEP_GPIO     GPIO_NUM_12     /* STEP_MOT_Y */
#define MOT_Y_DIR_GPIO      GPIO_NUM_11     /* DIR_MOT_Y */
#define MOT_Z_STEP_GPIO     GPIO_NUM_21     /* STEP_MOT_Z : les 2 moteurs Z sont sur le meme driver */
#define MOT_Z_DIR_GPIO      GPIO_NUM_47     /* DIR_MOT_Z */

/* ========================================================================================
 * MECANIQUE (Geeetech Prusa I3 Pro B, 2.4) [A VERIFIER sur la machine]
 * ======================================================================================== */
/* Pas par mm = 200 pas/tour x micro-pas / avance par tour (mm)
 *  X, Y : courroie GT2 (2 mm), poulie 20 dents -> 40 mm/tour ; 1/16 -> 200 x 16 / 40 = 80
 *  Z    : tige filetee M8 (pas 1,25 mm)            ; 1/16 -> 200 x 16 / 1,25 = 2560 */
#define MOT_X_PAS_MM        80.0f
#define MOT_Y_PAS_MM        80.0f
#define MOT_Z_PAS_MM        2560.0f

/* 1 : inverser le sens d'un axe (moteur cable a l'envers). Sens positif = en s'eloignant de l'origine. */
#define MOT_X_INVERSE       0
#define MOT_Y_INVERSE       0
#define MOT_Z_INVERSE       0

/* Courses utiles en mm (origine = fin de course a 0) */
#define MOT_X_COURSE        200.0f
#define MOT_Y_COURSE        200.0f
#define MOT_Z_COURSE        150.0f

/* Vitesses maximales (mm/s) et accelerations (mm/s^2) par axe */
#define MOT_X_VMAX          100.0f
#define MOT_Y_VMAX          100.0f          /* axe Y lourd (plateau) : a reduire si pertes de pas */
#define MOT_Z_VMAX          5.0f
#define MOT_X_ACCEL         800.0f
#define MOT_Y_ACCEL         500.0f
#define MOT_Z_ACCEL         50.0f

/* ========================================================================================
 * REGLAGES
 * ======================================================================================== */
#define MOT_PAS_DEPART_HZ   200             /* vitesse de depart et d'arrivee (pas/s) : sans a-coup */
#define MOT_FILE            16              /* deplacements en attente au maximum */

/* Production des pas : une minuterie materielle recopie un "echantillon" (niveaux des 6 sorties
 * STEP/DIR) sur les broches MOT_FREQ_ECH fois par seconde. Une tache prepare les echantillons a
 * l'avance, par blocs. Vitesse maximale : MOT_FREQ_ECH / 3 pas/s (13 333 pas/s a 40 kHz). */
#define MOT_FREQ_ECH        40000           /* echantillons par seconde (impulsion STEP de 25 us) */
#define MOT_ECH_PAR_BLOC    100             /* 2,5 ms par bloc */
#define MOT_NB_BLOCS        3               /* avance de la tache : 5 a 7,5 ms (delai d'un arret) */
#define MOT_TACHE_PRIO      (configMAX_PRIORITIES - 2)
#define MOT_TACHE_COEUR     1               /* le Wi-Fi tourne sur le coeur 0 */

/* Bits d'un echantillon (ordre interne, independant du brochage) */
#define MOT_BIT_X_STEP      0
#define MOT_BIT_X_DIR       1
#define MOT_BIT_Y_STEP      2
#define MOT_BIT_Y_DIR       3
#define MOT_BIT_Z_STEP      4
#define MOT_BIT_Z_DIR       5

/* ========================================================================================
 * INTERFACE
 * ======================================================================================== */
typedef enum { MOT_X = 0, MOT_Y, MOT_Z, MOT_NB_AXES } mot_axe_t;

/* Configure les sorties, lance la tache et la minuterie de generation des pas. Drivers coupes. */
esp_err_t moteurs_init(void);

/* Ajoute un deplacement relatif (mm) en ligne droite a la vitesse demandee (mm/s, bornee par les
 * vitesses max des axes ; <= 0 : la plus rapide). Active les drivers si besoin.
 * ESP_ERR_INVALID_ARG : deplacement nul ; ESP_ERR_NO_MEM : file pleine. */
esp_err_t moteurs_deplacer(float dx, float dy, float dz, float vitesse);

/* Arret IMMEDIAT (sans deceleration) et file videe. Pour une butee ou une alarme.
 * A haute vitesse, un arret net peut faire perdre des pas : refaire la prise d'origine. */
void moteurs_arreter(void);

bool moteurs_occupe(void);                          /* deplacement en cours ou en attente */
float moteurs_position(mot_axe_t axe);              /* position en mm */
void moteurs_definir_position(mot_axe_t axe, float mm);
void moteurs_activer(bool actif);                   /* ENABLE des drivers (couple de maintien) */
bool moteurs_actifs(void);
const char *moteurs_nom(mot_axe_t axe);             /* "X", "Y", "Z" */

/* ========================================================================================
 * GENERATION DES PAS (exposee pour le test unitaire, qui la fait tourner sans materiel)
 * ======================================================================================== */
/* Un deplacement pret a executer, en pas et en "pas par echantillon" (1 echantillon = 1/MOT_FREQ_ECH s) */
typedef struct {
    int32_t pas[MOT_NB_AXES];   /* pas a faire, signes */
    float v_max;                /* vitesse de l'axe dominant, pas / echantillon (<= 1/3) */
    float v_min;                /* vitesse de depart et d'arrivee */
    float accel;                /* acceleration de l'axe dominant, pas / echantillon^2 */
} mot_segment_t;

/* Etat du generateur (algorithme de Bresenham + rampe trapezoidale) */
typedef struct {
    bool actif;
    mot_segment_t s;
    int32_t n[MOT_NB_AXES], erreur[MOT_NB_AXES];
    int32_t total, fait;        /* pas de l'axe dominant */
    float v, phase;
    int attente;                /* echantillons a attendre apres un changement de DIR */
    uint8_t dir;                /* bits DIR en cours (gardes entre deux deplacements) */
} mot_gen_t;

/* Convertit un deplacement en mm et mm/s en segment. ESP_ERR_INVALID_ARG si nul. */
esp_err_t moteurs_preparer(const float d[MOT_NB_AXES], float vitesse, mot_segment_t *s);

/* Charge un segment dans le generateur. */
void moteurs_gen_charger(mot_gen_t *g, const mot_segment_t *s);

/* Remplit n echantillons (bits STEP/DIR) et met a jour pos[] (en pas).
 * Renvoie le nombre d'echantillons traites avant la fin du segment (n s'il n'est pas fini). */
size_t moteurs_gen_remplir(mot_gen_t *g, uint8_t *ech, size_t n, volatile int32_t pos[MOT_NB_AXES]);
