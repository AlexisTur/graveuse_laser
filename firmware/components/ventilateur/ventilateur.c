/* ventilateur.c - code du module ventilateur
 * Pilote : sortie AUX1 allumee/eteinte, PWM possible (F4, F20) */
#include "ventilateur.h"

#include "esp_log.h"

static const char *TAG = "ventilateur";

static bool pret = false;
static volatile float vitesse = 0;

float ventilateur_borner(float p)
{
    if (!(p > 0)) return 0;
    if (p > 100) return 100;
    if (p < VENTILO_MIN_PCT) return VENTILO_MIN_PCT;    /* demarrage assure */
    return p;
}

esp_err_t ventilateur_init(void)
{
    if (pret) return ESP_ERR_INVALID_STATE;
    const ledc_timer_config_t t = {
        .speed_mode = LEDC_LOW_SPEED_MODE, .duty_resolution = VENTILO_RESOLUTION,
        .timer_num = VENTILO_LEDC_TIMER, .freq_hz = VENTILO_FREQ_HZ, .clk_cfg = LEDC_AUTO_CLK,
    };
    esp_err_t err = ledc_timer_config(&t);
    if (err != ESP_OK) return err;
    const ledc_channel_config_t c = {
        .gpio_num = VENTILO_GPIO, .speed_mode = LEDC_LOW_SPEED_MODE, .channel = VENTILO_LEDC_CANAL,
        .timer_sel = VENTILO_LEDC_TIMER, .duty = 0, .hpoint = 0,
    };
    err = ledc_channel_config(&c);
    if (err != ESP_OK) return err;
    pret = true;
    ESP_LOGI(TAG, "pret : GPIO%d, arrete", VENTILO_GPIO);
    return ESP_OK;
}

esp_err_t ventilateur_vitesse(float pourcent)
{
    if (!pret) return ESP_ERR_INVALID_STATE;
    float v = ventilateur_borner(pourcent);
    uint32_t r = (uint32_t)(v / 100.0f * ((1u << VENTILO_RESOLUTION) - 1) + 0.5f);
    esp_err_t err = ledc_set_duty(LEDC_LOW_SPEED_MODE, VENTILO_LEDC_CANAL, r);
    if (err == ESP_OK) err = ledc_update_duty(LEDC_LOW_SPEED_MODE, VENTILO_LEDC_CANAL);
    if (err == ESP_OK) vitesse = v;
    return err;
}

esp_err_t ventilateur_allumer(bool allume) { return ventilateur_vitesse(allume ? 100 : 0); }
float ventilateur_vitesse_actuelle(void) { return vitesse; }
bool ventilateur_allume(void) { return vitesse > 0; }
