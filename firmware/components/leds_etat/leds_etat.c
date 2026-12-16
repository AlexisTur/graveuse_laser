/* leds_etat.c - code du module leds_etat
 * Pilote : LEDs Wi-Fi, activite, defaut (F6)
 * Une minuterie (toutes les LED_PERIODE_MS) recalcule l'etat de chaque LED selon son mode.
 * Toutes les LEDs clignotent en phase (meme horloge), ce qui est plus lisible. */
#include "leds_etat.h"

#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "leds_etat";

static const gpio_num_t BROCHES[LED_NB] = { LED_WIFI_GPIO, LED_ACTIVITE_GPIO, LED_DEFAUT_GPIO };
static volatile led_mode_t modes[LED_NB];
static esp_timer_handle_t minuterie = NULL;
static uint32_t t_ms = 0;

bool leds_mode_allumee(led_mode_t mode, uint32_t t)
{
    switch (mode) {
    case LED_ALLUMEE:         return true;
    case LED_CLIGNOTE_LENT:   return (t % LED_LENT_MS) < LED_LENT_MS / 2;
    case LED_CLIGNOTE_RAPIDE: return (t % LED_RAPIDE_MS) < LED_RAPIDE_MS / 2;
    case LED_ECLAT:           return (t % LED_ECLAT_PERIODE) < LED_ECLAT_MS;
    default:                  return false;
    }
}

static void tic(void *arg)
{
    t_ms += LED_PERIODE_MS;
    for (int i = 0; i < LED_NB; i++) {
        bool on = leds_mode_allumee(modes[i], t_ms);
        gpio_set_level(BROCHES[i], on ? LED_NIVEAU_ALLUME : !LED_NIVEAU_ALLUME);
    }
}

esp_err_t leds_etat_init(void)
{
    if (minuterie) return ESP_ERR_INVALID_STATE;
    uint64_t masque = 0;
    for (int i = 0; i < LED_NB; i++) {
        masque |= 1ULL << BROCHES[i];
        modes[i] = LED_ETEINTE;
        gpio_set_level(BROCHES[i], !LED_NIVEAU_ALLUME);     /* niveau pose avant le passage en sortie */
    }
    const gpio_config_t cfg = { .pin_bit_mask = masque, .mode = GPIO_MODE_OUTPUT };
    esp_err_t err = gpio_config(&cfg);
    if (err != ESP_OK) return err;
    const esp_timer_create_args_t a = { .callback = tic, .name = "leds_etat" };
    err = esp_timer_create(&a, &minuterie);
    if (err == ESP_OK) err = esp_timer_start_periodic(minuterie, LED_PERIODE_MS * 1000);
    if (err == ESP_OK) ESP_LOGI(TAG, "pret : Wi-Fi GPIO%d, activite GPIO%d, defaut GPIO%d",
                                LED_WIFI_GPIO, LED_ACTIVITE_GPIO, LED_DEFAUT_GPIO);
    return err;
}

void leds_etat_regler(led_t led, led_mode_t mode)
{
    if (led >= 0 && led < LED_NB) modes[led] = mode;
}

led_mode_t leds_etat_mode(led_t led)
{
    return (led >= 0 && led < LED_NB) ? modes[led] : LED_ETEINTE;
}
