/* securite.c - code du module securite
 * Pilote : capot, presence du 12 V, battement du chien de garde (F12)
 *
 * Une tache de priorite haute tourne toutes les millisecondes (demi-periode du battement a 500 Hz) :
 *   - elle bascule la broche UC_BEAT. C'est bien le LOGICIEL qui bat : si les taches se figent, le
 *     battement s'arrete. Un PWM materiel (LEDC) continuerait seul, ce qui annulerait la protection ;
 *   - toutes les SECU_LECTURE_MS, elle lit les entrees, filtre les rebonds, calcule les defauts et
 *     previent l'abonne (etat_machine) a chaque changement.
 * Necessite FreeRTOS a 1000 Hz (CONFIG_FREERTOS_HZ=1000, dans sdkconfig.defaults). */
#include "securite.h"

#include <string.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#if CONFIG_FREERTOS_HZ < 1000
#error "securite : le battement a 500 Hz demande CONFIG_FREERTOS_HZ=1000"
#endif

static const char *TAG = "securite";

#define DEMI_PERIODE_MS (1000 / SECU_BATTEMENT_HZ / 2)     /* 1 ms a 500 Hz */

static secu_etat_t etat;                    /* etat filtre, publie */
static secu_memoire_t memoire;
static securite_cb_t abonne = NULL;
static void *abonne_ctx = NULL;
static TaskHandle_t tache_h = NULL;
static volatile bool bloque = false;
static portMUX_TYPE verrou = portMUX_INITIALIZER_UNLOCKED;

uint8_t securite_diagnostiquer(const secu_etat_t *e, secu_memoire_t *m, uint32_t dt_ms)
{
    uint8_t d = 0;
    m->alim_ms = !e->alim_laser ? m->alim_ms + dt_ms : 0;
    if (m->alim_ms >= SECU_DELAI_ALIM_MS) d |= SECU_DEFAUT_ALIM_12V;
    return d;
}

const char *securite_texte_defaut(uint8_t bit)
{
    switch (bit) {
    case SECU_DEFAUT_ALIM_12V: return "12 V absent : moteurs et laser sans puissance (carte alimentee par l'USB ?)";
    default:                   return "defaut inconnu";
    }
}

static secu_etat_t lire_brut(void)
{
    return (secu_etat_t){
        .capot_ferme = gpio_get_level(SECU_CAPOT_GPIO) == SECU_CAPOT_FERME,
        .alim_laser  = gpio_get_level(SECU_ALIM_GPIO) == SECU_ALIM_PRESENTE,
    };
}

static void tache(void *arg)
{
    bool niveau = false;
    secu_etat_t candidat = etat;
    int vu = 0, compteur = 0;
    TickType_t reveil = xTaskGetTickCount();
    while (1) {
        /* Battement : une bascule par milliseconde, sauf si le laser est bloque volontairement */
        niveau = bloque ? false : !niveau;
        gpio_set_level(SECU_BATTEMENT_GPIO, niveau);
        vTaskDelayUntil(&reveil, pdMS_TO_TICKS(DEMI_PERIODE_MS));
        if (++compteur < SECU_LECTURE_MS / DEMI_PERIODE_MS) continue;
        compteur = 0;

        /* Anti-rebond : un nouvel etat des entrees doit etre lu SECU_ANTIREBOND_NB fois de suite */
        secu_etat_t lu = lire_brut();
        if (lu.capot_ferme != candidat.capot_ferme || lu.alim_laser != candidat.alim_laser) { candidat = lu; vu = 0; }
        else if (vu < SECU_ANTIREBOND_NB) vu++;

        secu_etat_t nouveau = etat;
        if (vu >= SECU_ANTIREBOND_NB) {
            nouveau.capot_ferme = candidat.capot_ferme;
            nouveau.alim_laser = candidat.alim_laser;
        }
        nouveau.battement = !bloque;
        nouveau.defauts = securite_diagnostiquer(&nouveau, &memoire, SECU_LECTURE_MS);

        if (nouveau.capot_ferme != etat.capot_ferme || nouveau.alim_laser != etat.alim_laser
            || nouveau.battement != etat.battement || nouveau.defauts != etat.defauts) {
            uint8_t apparus = nouveau.defauts & ~etat.defauts;
            portENTER_CRITICAL(&verrou);
            etat = nouveau;
            portEXIT_CRITICAL(&verrou);
            ESP_LOGI(TAG, "capot %s, 12 V %s, battement %s", nouveau.capot_ferme ? "ferme" : "OUVERT",
                     nouveau.alim_laser ? "present" : "absent", nouveau.battement ? "actif" : "ARRETE (laser bloque)");
            for (uint8_t b = 1; b; b <<= 1) if (apparus & b) ESP_LOGE(TAG, "DEFAUT : %s", securite_texte_defaut(b));
            securite_cb_t cb = abonne;
            if (cb) cb(nouveau, abonne_ctx);
        }
    }
}

esp_err_t securite_init(void)
{
    if (tache_h) return ESP_ERR_INVALID_STATE;
    const gpio_config_t entrees = {         /* resistances externes sur la carte (R40, R17) */
        .pin_bit_mask = (1ULL << SECU_CAPOT_GPIO) | (1ULL << SECU_ALIM_GPIO),
        .mode = GPIO_MODE_INPUT,
    };
    esp_err_t err = gpio_config(&entrees);
    if (err != ESP_OK) return err;
    gpio_set_level(SECU_BATTEMENT_GPIO, 0);
    const gpio_config_t sortie = { .pin_bit_mask = 1ULL << SECU_BATTEMENT_GPIO, .mode = GPIO_MODE_OUTPUT };
    err = gpio_config(&sortie);
    if (err != ESP_OK) return err;

    memset(&memoire, 0, sizeof memoire);
    memset(&etat, 0, sizeof etat);
    secu_etat_t lu = lire_brut();           /* etat de depart, sans evenement */
    etat.capot_ferme = lu.capot_ferme;
    etat.alim_laser = lu.alim_laser;
    etat.battement = true;
    if (xTaskCreate(tache, "securite", 3072, NULL, SECU_PRIORITE, &tache_h) != pdPASS) return ESP_ERR_NO_MEM;
    ESP_LOGI(TAG, "pret : capot %s, 12 V %s ; battement %d Hz sur GPIO%d", etat.capot_ferme ? "ferme" : "ouvert",
             etat.alim_laser ? "present" : "absent", SECU_BATTEMENT_HZ, SECU_BATTEMENT_GPIO);
    return ESP_OK;
}

void securite_bloquer_laser(bool b)
{
    if (b != bloque) ESP_LOGW(TAG, "%s", b ? "battement arrete : laser bloque par le materiel" : "battement repris");
    bloque = b;
}

secu_etat_t securite_etat(void)
{
    portENTER_CRITICAL(&verrou);
    secu_etat_t e = etat;
    portEXIT_CRITICAL(&verrou);
    return e;
}

esp_err_t securite_abonner(securite_cb_t cb, void *ctx)
{
    if (abonne && cb) return ESP_ERR_INVALID_STATE;
    abonne_ctx = ctx;
    abonne = cb;
    return ESP_OK;
}
