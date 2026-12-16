/* laser.c - code du module laser
 * Pilote : PWM 0-100 %, <= 5 kHz, eteint par defaut (F3)
 *
 * Le PWM est produit par le peripherique LEDC de l'ESP32-S3 : une fois regle, il continue tout seul,
 * meme si le processeur se bloque. C'est pour cela que la protection est materielle (6.1). */
#include "laser.h"

#include "esp_log.h"

static const char *TAG = "laser";

static bool pret = false;
static volatile float puissance = 0;

uint32_t laser_rapport(float pourcent)
{
    if (!(pourcent > 0)) return 0;                      /* negatif, nul ou NaN : eteint */
    if (pourcent > LASER_PUISSANCE_MAX) pourcent = LASER_PUISSANCE_MAX;
    const uint32_t max = (1u << LASER_RESOLUTION) - 1;
    return (uint32_t)(pourcent / 100.0f * max + 0.5f);
}

esp_err_t laser_init(void)
{
    if (pret) return ESP_ERR_INVALID_STATE;
    const ledc_timer_config_t t = {
        .speed_mode = LEDC_LOW_SPEED_MODE, .duty_resolution = LASER_RESOLUTION,
        .timer_num = LASER_LEDC_TIMER, .freq_hz = LASER_FREQ_HZ, .clk_cfg = LEDC_AUTO_CLK,
    };
    esp_err_t err = ledc_timer_config(&t);
    if (err != ESP_OK) return err;
    const ledc_channel_config_t c = {
        .gpio_num = LASER_PWM_GPIO, .speed_mode = LEDC_LOW_SPEED_MODE, .channel = LASER_LEDC_CANAL,
        .timer_sel = LASER_LEDC_TIMER, .duty = 0, .hpoint = 0,
    };
    err = ledc_channel_config(&c);
    if (err != ESP_OK) return err;
    pret = true;
    puissance = 0;
    ESP_LOGI(TAG, "pret : GPIO%d, %d Hz, 0 %%", LASER_PWM_GPIO, LASER_FREQ_HZ);
    return ESP_OK;
}

esp_err_t laser_puissance(float pourcent)
{
    if (!pret) return ESP_ERR_INVALID_STATE;
    uint32_t r = laser_rapport(pourcent);
    esp_err_t err = ledc_set_duty(LEDC_LOW_SPEED_MODE, LASER_LEDC_CANAL, r);
    if (err == ESP_OK) err = ledc_update_duty(LEDC_LOW_SPEED_MODE, LASER_LEDC_CANAL);
    if (err == ESP_OK) puissance = r ? (pourcent > LASER_PUISSANCE_MAX ? LASER_PUISSANCE_MAX : pourcent) : 0;
    return err;
}

void laser_eteindre(void)
{
    if (!pret) return;              /* avant l'init, la broche est en entree : la pull-down garde 0 */
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LASER_LEDC_CANAL, 0);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LASER_LEDC_CANAL);
    puissance = 0;
}

float laser_puissance_actuelle(void) { return puissance; }

esp_err_t laser_frequence(uint32_t hz)
{
    if (!pret) return ESP_ERR_INVALID_STATE;
    if (hz < 1 || hz > LASER_FREQ_MAX_HZ) return ESP_ERR_INVALID_ARG;
    return ledc_set_freq(LEDC_LOW_SPEED_MODE, LASER_LEDC_TIMER, hz);
}
