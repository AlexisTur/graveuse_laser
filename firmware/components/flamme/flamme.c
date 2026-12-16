/* flamme.c - code du module flamme
 * Pilote : lecture analogique (ADC1) des 2 capteurs de flamme, detection (F23)
 * Une tache mesure les 2 capteurs toutes les FLAMME_PERIODE_MS, moyenne, et decide. */
#include "flamme.h"

#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "flamme";

static const gpio_num_t AO[FLAMME_NB_CAPTEURS] = { FLAMME_AO1_GPIO, FLAMME_AO2_GPIO };

static adc_oneshot_unit_handle_t adc = NULL;
static adc_channel_t canaux[FLAMME_NB_CAPTEURS];
static volatile float niveaux[FLAMME_NB_CAPTEURS];
static flamme_decision_t decision;
static flamme_cb_t abonne = NULL;
static void *abonne_ctx = NULL;

float flamme_pourcent(int brut)
{
    if (brut < 0) brut = 0;
    if (brut > 4095) brut = 4095;
    float p = brut * 100.0f / 4095;
    return FLAMME_AO_INVERSE ? 100.0f - p : p;
}

bool flamme_decider(flamme_decision_t *d, float niveau_max, uint32_t dt_ms)
{
    if (niveau_max >= FLAMME_SEUIL_PCT) { d->au_dessus_ms += dt_ms; d->en_dessous_ms = 0; }
    else                                { d->en_dessous_ms += dt_ms; d->au_dessus_ms = 0; }

    if (!d->detectee && d->au_dessus_ms >= FLAMME_DUREE_MS) {
        d->detectee = true;
        return true;
    }
    if (d->detectee && d->en_dessous_ms >= FLAMME_FIN_MS) {
        d->detectee = false;
        return true;
    }
    return false;
}

static void tache(void *arg)
{
    int brut[FLAMME_NB_CAPTEURS][FLAMME_MOYENNE] = { 0 };
    int idx = 0;
    while (1) {
        float max = 0;
        int declencheur = 0;
        for (int c = 0; c < FLAMME_NB_CAPTEURS; c++) {
            int v = 0;
            if (adc_oneshot_read(adc, canaux[c], &v) == ESP_OK) brut[c][idx] = v;
            int somme = 0;
            for (int k = 0; k < FLAMME_MOYENNE; k++) somme += brut[c][k];
            niveaux[c] = flamme_pourcent(somme / FLAMME_MOYENNE);
            if (niveaux[c] > max) { max = niveaux[c]; declencheur = c; }
        }
        idx = (idx + 1) % FLAMME_MOYENNE;

        if (flamme_decider(&decision, max, FLAMME_PERIODE_MS)) {
            if (decision.detectee) ESP_LOGW(TAG, "FLAMME detectee par le capteur %d (%.0f %%)", declencheur + 1, max);
            else ESP_LOGI(TAG, "plus de flamme");
            flamme_cb_t cb = abonne;
            if (cb) cb(decision.detectee, decision.detectee ? declencheur : -1, abonne_ctx);
        }
        vTaskDelay(pdMS_TO_TICKS(FLAMME_PERIODE_MS));
    }
}

esp_err_t flamme_init(void)
{
    if (adc) return ESP_ERR_INVALID_STATE;
    const adc_oneshot_unit_init_cfg_t u = { .unit_id = ADC_UNIT_1 };
    esp_err_t err = adc_oneshot_new_unit(&u, &adc);
    if (err != ESP_OK) return err;
    const adc_oneshot_chan_cfg_t cc = { .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_12 };  /* 0 a ~3,1 V */
    for (int c = 0; c < FLAMME_NB_CAPTEURS; c++) {
        adc_unit_t unite;
        err = adc_oneshot_io_to_channel(AO[c], &unite, &canaux[c]);
        if (err != ESP_OK || unite != ADC_UNIT_1) {
            ESP_LOGE(TAG, "GPIO%d n'est pas une entree de l'ADC1 : verifier flamme.h", AO[c]);
            return ESP_ERR_INVALID_ARG;
        }
        err = adc_oneshot_config_channel(adc, canaux[c], &cc);
        if (err != ESP_OK) return err;
    }
    if (xTaskCreate(tache, "flamme", 3072, NULL, 6, NULL) != pdPASS) return ESP_ERR_NO_MEM;
    ESP_LOGI(TAG, "pret : GPIO%d/%d, seuil %.0f %% pendant %d ms",
             FLAMME_AO1_GPIO, FLAMME_AO2_GPIO, FLAMME_SEUIL_PCT, FLAMME_DUREE_MS);
    return ESP_OK;
}

float flamme_niveau(int c) { return (c >= 0 && c < FLAMME_NB_CAPTEURS) ? niveaux[c] : 0; }
bool flamme_detectee(void) { return decision.detectee; }

esp_err_t flamme_abonner(flamme_cb_t cb, void *ctx)
{
    if (abonne && cb) return ESP_ERR_INVALID_STATE;
    abonne_ctx = ctx;
    abonne = cb;
    return ESP_OK;
}
