/* fins_course.c - code du module fins_course
 * Pilote : lecture filtree (anti-rebond) de X/Y/Z_MIN (F2, F24)
 *
 * Fonctionnement : une minuterie esp_timer lit les entrees toutes les FDC_PERIODE_US.
 * Chaque axe a son filtre anti-rebond (fdc_filtrer). Quand un etat filtre change, l'etat global
 * est mis a jour et les abonnes sont prevenus.
 * Pourquoi une lecture periodique plutot que des interruptions : un interrupteur qui rebondit
 * declenche des dizaines d'interruptions ; la lecture a 1 kHz coute peu et reste previsible. */
#include "fins_course.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"

static const char *TAG = "fins_course";

/* Broches dans l'ordre de fdc_axe_t. GPIO_NUM_NC = axe non cable. */
static const gpio_num_t BROCHES[FDC_NB_AXES] = {
    FDC_X_GPIO,
    FDC_Y_GPIO,
#if FDC_Z_PRESENT
    FDC_Z_GPIO,
#else
    GPIO_NUM_NC,
#endif
};
static const char *NOMS[FDC_NB_AXES] = { "X", "Y", "Z" };

static fdc_filtre_t filtres[FDC_NB_AXES];
static volatile uint8_t etats = 0;          /* bit n = axe n appuye ; lu par les autres taches */
static esp_timer_handle_t minuterie = NULL;

static struct { fins_course_cb_t cb; void *ctx; } abonnes[FDC_MAX_ABONNES];
static int nb_abonnes = 0;
static portMUX_TYPE verrou = portMUX_INITIALIZER_UNLOCKED;   /* protege la liste des abonnes */

/* ---------- Filtre anti-rebond ---------- */
bool fdc_filtrer(fdc_filtre_t *f, bool lu)
{
    if (lu == f->stable) {          /* rien de nouveau, ou rebond termine : on repart de zero */
        f->compteur = 0;
        return false;
    }
    if (++f->compteur < FDC_ANTIREBOND_NB) return false;   /* pas encore assez de lectures */
    f->stable = lu;
    f->compteur = 0;
    return true;
}

/* ---------- Lecture ---------- */
static bool axe_valide(fdc_axe_t axe) { return axe >= 0 && axe < FDC_NB_AXES && BROCHES[axe] != GPIO_NUM_NC; }

/* Lecture electrique traduite en "appuye", selon le cablage (FDC_NIVEAU_APPUYE) */
static bool lire_appuye(fdc_axe_t axe) { return gpio_get_level(BROCHES[axe]) == FDC_NIVEAU_APPUYE; }

static void prevenir(fdc_axe_t axe, bool appuye)
{
    /* Copie de la liste sous verrou, appels hors verrou (un abonne lent ne bloque pas les autres) */
    fins_course_cb_t cbs[FDC_MAX_ABONNES];
    void *ctxs[FDC_MAX_ABONNES];
    portENTER_CRITICAL(&verrou);
    int n = nb_abonnes;
    for (int i = 0; i < n; i++) { cbs[i] = abonnes[i].cb; ctxs[i] = abonnes[i].ctx; }
    portEXIT_CRITICAL(&verrou);
    for (int i = 0; i < n; i++) cbs[i](axe, appuye, ctxs[i]);
}

/* Appelee toutes les FDC_PERIODE_US par esp_timer */
static void lecture_periodique(void *arg)
{
    for (fdc_axe_t axe = 0; axe < FDC_NB_AXES; axe++) {
        if (!axe_valide(axe)) continue;
        if (!fdc_filtrer(&filtres[axe], lire_appuye(axe))) continue;

        bool appuye = filtres[axe].stable;
        if (appuye) etats |= (uint8_t)(1u << axe);
        else        etats &= (uint8_t)~(1u << axe);
        ESP_LOGI(TAG, "%s_MIN %s", NOMS[axe], appuye ? "appuye" : "libre");
        prevenir(axe, appuye);
    }
}

/* ---------- Interface ---------- */
esp_err_t fins_course_init(void)
{
    if (minuterie) return ESP_ERR_INVALID_STATE;

    uint64_t masque = 0;
    for (fdc_axe_t axe = 0; axe < FDC_NB_AXES; axe++) {
        if (BROCHES[axe] == GPIO_NUM_NC) continue;
        if (!GPIO_IS_VALID_GPIO(BROCHES[axe])) {
            ESP_LOGE(TAG, "GPIO%d invalide pour %s_MIN : verifier fins_course.h", BROCHES[axe], NOMS[axe]);
            return ESP_ERR_INVALID_ARG;
        }
        masque |= 1ULL << BROCHES[axe];
    }
    gpio_config_t cfg = {
        .pin_bit_mask = masque,
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = FDC_PULLUP_INTERNE ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&cfg);
    if (err != ESP_OK) return err;

    /* Etat de depart : lu tel quel, sans evenement */
    etats = 0;
    for (fdc_axe_t axe = 0; axe < FDC_NB_AXES; axe++) {
        if (!axe_valide(axe)) continue;
        filtres[axe].stable = lire_appuye(axe);
        filtres[axe].compteur = 0;
        if (filtres[axe].stable) etats |= (uint8_t)(1u << axe);
    }

    const esp_timer_create_args_t args = { .callback = lecture_periodique, .name = "fins_course" };
    err = esp_timer_create(&args, &minuterie);
    if (err == ESP_OK) err = esp_timer_start_periodic(minuterie, FDC_PERIODE_US);
    if (err != ESP_OK) return err;

    ESP_LOGI(TAG, "pret : X=GPIO%d Y=GPIO%d Z=GPIO%d%s, etats X=%d Y=%d Z=%d",
             FDC_X_GPIO, FDC_Y_GPIO, FDC_Z_GPIO, FDC_Z_PRESENT ? "" : " (non utilise)",
             fins_course_appuye(FDC_AXE_X), fins_course_appuye(FDC_AXE_Y), fins_course_appuye(FDC_AXE_Z));
    return ESP_OK;
}

bool fins_course_appuye(fdc_axe_t axe)
{
    if (!axe_valide(axe)) return false;
    return etats & (1u << axe);
}

uint8_t fins_course_etats(void) { return etats; }

int fins_course_niveau_brut(fdc_axe_t axe)
{
    if (!axe_valide(axe)) return -1;
    return gpio_get_level(BROCHES[axe]);
}

esp_err_t fins_course_abonner(fins_course_cb_t cb, void *ctx)
{
    if (!cb) return ESP_ERR_INVALID_ARG;
    esp_err_t err = ESP_OK;
    portENTER_CRITICAL(&verrou);
    if (nb_abonnes < FDC_MAX_ABONNES) {
        abonnes[nb_abonnes].cb = cb;
        abonnes[nb_abonnes].ctx = ctx;
        nb_abonnes++;
    } else {
        err = ESP_ERR_NO_MEM;
    }
    portEXIT_CRITICAL(&verrou);
    return err;
}

const char *fins_course_nom(fdc_axe_t axe)
{
    return (axe >= 0 && axe < FDC_NB_AXES) ? NOMS[axe] : "?";
}
