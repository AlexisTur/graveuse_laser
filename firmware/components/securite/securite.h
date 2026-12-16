/* securite.h - interface du module securite (cahier des charges V0.6, 2.3.1)
 * Pilote : capot, presence du 12 V, battement du chien de garde (F12)
 *
 * Chaine materielle du schema du 2026-12-15 : le PWM du laser passe par le tampon 74AHCT1G125 (U25),
 * qui ne laisse passer le signal que si les DEUX conditions sont reunies :
 *   - le capot est ferme (micro-interrupteur CN4 appuye) ;
 *   - le logiciel bat : signal carre sur UC_BEAT, transforme en tension par une pompe de charge
 *     (C23, U24, C24) qui tient le MOSFET Q5 passant. Sans battement, C24 se decharge dans R46
 *     (1 MOhm) et le laser est bloque en ~1 s.
 * Ce module ne peut pas forcer le laser : il fait trois choses :
 *   1. LIRE le capot et la presence du 12 V (information pour etat_machine, la page, les LEDs) ;
 *   2. produire le BATTEMENT (par la tache securite : si le logiciel se fige, le battement s'arrete) ;
 *   3. pouvoir ARRETER volontairement le battement (securite_bloquer_laser) : c'est le seul moyen
 *      logiciel de bloquer le laser par le materiel, utilise en cas d'incendie (le capteur de flamme
 *      n'est pas dans la chaine materielle sur ce schema).
 *
 * Utilisation :
 *     securite_init();
 *     securite_abonner(sur_changement, NULL);
 *     if (!securite_etat().capot_ferme) ...
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "driver/gpio.h"

/* ========================================================================================
 * BROCHAGE - schema electrique du 2026-12-15
 * ======================================================================================== */
#define SECU_CAPOT_GPIO         GPIO_NUM_3      /* COVER_CLOSED : micro-interrupteur du capot (R36 1 kOhm) */
#define SECU_ALIM_GPIO          GPIO_NUM_5      /* LASER_ALIM_PRESENTE : pont R16 33k / R17 10k sur le 12 V */
#define SECU_BATTEMENT_GPIO     GPIO_NUM_14     /* UC_BEAT : vers la pompe de charge du chien de garde */

/* ========================================================================================
 * NIVEAUX LOGIQUES
 * ======================================================================================== */
#define SECU_CAPOT_FERME        1       /* capot ferme : interrupteur appuye, COM relie a NO (3,3 V) ;
                                         * ouvert : COM relie a NC (masse) ; fil coupe : R40 tire a 0 */
#define SECU_ALIM_PRESENTE      1       /* 12 V present : 12 x 10 / 43 = 2,8 V */

/* ========================================================================================
 * REGLAGES
 * ======================================================================================== */
#define SECU_BATTEMENT_HZ       500     /* frequence prevue par le schema (pompe de charge C23/C24) */
#define SECU_LECTURE_MS         10      /* lecture des entrees toutes les 10 ms */
#define SECU_ANTIREBOND_NB      3       /* lectures identiques pour valider un changement (30 ms) */
#define SECU_DELAI_ALIM_MS      500     /* 12 V absent plus longtemps : defaut (moteurs et laser sans puissance) */
#define SECU_PRIORITE           (configMAX_PRIORITIES - 3)

/* ========================================================================================
 * INTERFACE
 * ======================================================================================== */
/* Defauts detectes (bits combinables) */
#define SECU_DEFAUT_ALIM_12V    (1u << 0)   /* 12 V absent alors que la carte tourne (alimentee par l'USB ?) */

typedef struct {
    bool capot_ferme;       /* capot ferme : le materiel laisse passer le PWM (si le battement est la) */
    bool alim_laser;        /* 12 V present (laser et moteurs alimentes) */
    bool battement;         /* le logiciel bat (false apres securite_bloquer_laser(true)) */
    uint8_t defauts;        /* SECU_DEFAUT_... */
} secu_etat_t;

/* Fonction appelee a chaque changement de l'etat filtre (depuis la tache securite : courte). */
typedef void (*securite_cb_t)(secu_etat_t etat, void *ctx);

esp_err_t securite_init(void);          /* configure les entrees et lance la tache (battement compris) */
secu_etat_t securite_etat(void);
esp_err_t securite_abonner(securite_cb_t cb, void *ctx);    /* une seule fonction */
const char *securite_texte_defaut(uint8_t bit);              /* texte d'un bit de defaut */

/* true : arrete le battement -> laser bloque par le materiel en ~1 s. false : reprend le battement. */
void securite_bloquer_laser(bool bloque);

/* ========================================================================================
 * DIAGNOSTIC (expose pour le test unitaire)
 * ======================================================================================== */
typedef struct { uint32_t alim_ms; } secu_memoire_t;

/* Calcule les defauts a partir d'un etat d'entrees ; a appeler toutes les dt_ms. */
uint8_t securite_diagnostiquer(const secu_etat_t *e, secu_memoire_t *m, uint32_t dt_ms);
