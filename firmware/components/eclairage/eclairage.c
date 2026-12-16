/* eclairage.c - code du module eclairage
 * Pilote : LED de tete / caisson, gradation (F5) */
#include "eclairage.h"

#include <stdbool.h>
#include "esp_log.h"

static const char *TAG = "eclairage";

static bool pret = false;
static volatile float niveau = 0;

uint32_t eclairage_rapport(float p)
{
    if (!(p > 0)) return 0;
    if (p > 100) p = 100;
    float x = p / 100.0f;
#if ECLAIRAGE_GAMMA
    x = x * x;                      /* approximation de la courbe de l'oeil (gamma 2) */
#endif
    return (uint32_t)(x * ((1u << ECLAIRAGE_RESOLUTION) - 1) + 0.5f);
}

esp_err_t eclairage_init(void)
{
    if (pret) return ESP_ERR_INVALID_STATE;
    const ledc_timer_config_t t = {
        .speed_mode = LEDC_LOW_SPEED_MODE, .duty_resolution = ECLAIRAGE_RESOLUTION,
        .timer_num = ECLAIRAGE_LEDC_TIMER, .freq_hz = ECLAIRAGE_FREQ_HZ, .clk_cfg = LEDC_AUTO_CLK,
    };
    esp_err_t err = ledc_timer_config(&t);
    if (err != ESP_OK) return err;
    const ledc_channel_config_t c = {
        .gpio_num = ECLAIRAGE_GPIO, .speed_mode = LEDC_LOW_SPEED_MODE, .channel = ECLAIRAGE_LEDC_CANAL,
        .timer_sel = ECLAIRAGE_LEDC_TIMER, .duty = 0, .hpoint = 0,
    };
    err = ledc_channel_config(&c);
    if (err != ESP_OK) return err;
#if ECLAIRAGE_FONDU_MS > 0
    /* Le service de fondu peut deja etre installe par un autre module : pas une erreur */
    err = ledc_fade_func_install(0);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
#endif
    pret = true;
    ESP_LOGI(TAG, "pret : GPIO%d, eteint", ECLAIRAGE_GPIO);
    return ESP_OK;
}

esp_err_t eclairage_regler(float pourcent)
{
    if (!pret) return ESP_ERR_INVALID_STATE;
    uint32_t r = eclairage_rapport(pourcent);
#if ECLAIRAGE_FONDU_MS > 0
    esp_err_t err = ledc_set_fade_time_and_start(LEDC_LOW_SPEED_MODE, ECLAIRAGE_LEDC_CANAL, r,
                                                 ECLAIRAGE_FONDU_MS, LEDC_FADE_NO_WAIT);
#else
    esp_err_t err = ledc_set_duty(LEDC_LOW_SPEED_MODE, ECLAIRAGE_LEDC_CANAL, r);
    if (err == ESP_OK) err = ledc_update_duty(LEDC_LOW_SPEED_MODE, ECLAIRAGE_LEDC_CANAL);
#endif
    if (err == ESP_OK) niveau = r ? (pourcent > 100 ? 100 : pourcent) : 0;
    return err;
}

float eclairage_niveau(void) { return niveau; }
