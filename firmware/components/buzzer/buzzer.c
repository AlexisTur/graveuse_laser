/* buzzer.c - code du module buzzer
 * Pilote : bips et motifs d'alarme (F17, F23)
 * Chaque motif est une suite de durees en ms : son, silence, son, silence...
 * Une minuterie avance dans le motif toutes les BUZZER_PERIODE_MS. */
#include "buzzer.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"

static const char *TAG = "buzzer";

typedef struct { const uint16_t *durees; uint8_t nb; bool repete; } motif_t;

static const uint16_t D_BIP[]      = { 80 };
static const uint16_t D_REFUS[]    = { 70, 70, 70 };
static const uint16_t D_FIN[]      = { 150, 150, 150, 150, 400 };
static const uint16_t D_DEFAUT[]   = { 600, 2400 };
static const uint16_t D_SECURITE[] = { 500, 500 };
static const uint16_t D_INCENDIE[] = { 150, 150 };

#define MOTIF(d, r) { d, sizeof d / sizeof d[0], r }
static const motif_t MOTIFS[BUZZER_NB_MOTIFS] = {
    [BUZZER_SILENCE]     = { 0 },
    [BUZZER_BIP]         = MOTIF(D_BIP, false),
    [BUZZER_REFUS]       = MOTIF(D_REFUS, false),
    [BUZZER_FIN_TRAVAIL] = MOTIF(D_FIN, false),
    [BUZZER_DEFAUT]      = MOTIF(D_DEFAUT, true),
    [BUZZER_SECURITE]    = MOTIF(D_SECURITE, true),
    [BUZZER_INCENDIE]    = MOTIF(D_INCENDIE, true),
};

static esp_timer_handle_t minuterie = NULL;
static volatile buzzer_motif_t en_cours = BUZZER_SILENCE;
static volatile uint32_t t_ms = 0;
static portMUX_TYPE verrou = portMUX_INITIALIZER_UNLOCKED;

bool buzzer_motif_sonne(buzzer_motif_t motif, uint32_t t, bool *fini)
{
    *fini = false;
    if (motif <= BUZZER_SILENCE || motif >= BUZZER_NB_MOTIFS) { *fini = true; return false; }
    const motif_t *m = &MOTIFS[motif];
    uint32_t total = 0;
    for (int i = 0; i < m->nb; i++) total += m->durees[i];
    if (m->repete) t %= total;
    else if (t >= total) { *fini = true; return false; }
    for (int i = 0; i < m->nb; i++) {
        if (t < m->durees[i]) return (i % 2) == 0;      /* indices pairs : son */
        t -= m->durees[i];
    }
    return false;
}

static void sortie(bool sonne) { gpio_set_level(BUZZER_GPIO, sonne ? BUZZER_NIVEAU_SONNE : !BUZZER_NIVEAU_SONNE); }

static void tic(void *arg)
{
    bool fini;
    portENTER_CRITICAL(&verrou);
    buzzer_motif_t m = en_cours;
    uint32_t t = t_ms;
    t_ms += BUZZER_PERIODE_MS;
    portEXIT_CRITICAL(&verrou);
    bool s = buzzer_motif_sonne(m, t, &fini);
    sortie(s);
    if (fini) {
        portENTER_CRITICAL(&verrou);
        if (en_cours == m) en_cours = BUZZER_SILENCE;
        portEXIT_CRITICAL(&verrou);
        esp_timer_stop(minuterie);
    }
}

esp_err_t buzzer_init(void)
{
    if (minuterie) return ESP_ERR_INVALID_STATE;
    sortie(false);                                  /* niveau fixe avant le passage en sortie */
    const gpio_config_t cfg = { .pin_bit_mask = 1ULL << BUZZER_GPIO, .mode = GPIO_MODE_OUTPUT };
    esp_err_t err = gpio_config(&cfg);
    if (err != ESP_OK) return err;
    const esp_timer_create_args_t a = { .callback = tic, .name = "buzzer" };
    err = esp_timer_create(&a, &minuterie);
    if (err == ESP_OK) ESP_LOGI(TAG, "pret : GPIO%d", BUZZER_GPIO);
    return err;
}

void buzzer_jouer(buzzer_motif_t motif)
{
    if (!minuterie || motif <= BUZZER_SILENCE || motif >= BUZZER_NB_MOTIFS) return;
    portENTER_CRITICAL(&verrou);
    bool accepte = motif >= en_cours;
    if (accepte) { en_cours = motif; t_ms = 0; }
    portEXIT_CRITICAL(&verrou);
    if (!accepte) return;
    esp_timer_stop(minuterie);                  /* erreur sans gravite si deja arretee */
    esp_timer_start_periodic(minuterie, BUZZER_PERIODE_MS * 1000);
}

void buzzer_arreter(void)
{
    if (!minuterie) return;
    esp_timer_stop(minuterie);
    portENTER_CRITICAL(&verrou);
    en_cours = BUZZER_SILENCE;
    portEXIT_CRITICAL(&verrou);
    sortie(false);
}

buzzer_motif_t buzzer_motif_en_cours(void) { return en_cours; }
