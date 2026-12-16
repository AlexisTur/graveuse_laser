/* veille.c - code du module veille (F13)
 * Une tache verifie chaque seconde la duree d'inactivite et applique le palier correspondant.
 * Les drivers sont rallumes automatiquement par le module moteurs au prochain deplacement ;
 * la camera et l'eclairage le sont a la demande de l'utilisateur. */
#include "veille.h"

#include "camera.h"
#include "eclairage.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "moteurs.h"
#include "wifi.h"

static const char *TAG = "veille";

static volatile int64_t derniere_activite = 0;
static volatile veille_niveau_t niveau = VEILLE_ACTIF;
static veille_cb_t abonne = NULL;
static void *abonne_ctx = NULL;
static TaskHandle_t tache_h = NULL;

veille_niveau_t veille_palier(uint32_t s)
{
    if (s >= VEILLE_DELAI_S) return VEILLE_COMPLETE;
    if (s >= VEILLE_MOTEURS_S) return VEILLE_MOTEURS_COUPES;
    return VEILLE_ACTIF;
}

static void appliquer(veille_niveau_t nouveau)
{
    veille_niveau_t ancien = niveau;
    if (nouveau == ancien) return;
    if (nouveau >= VEILLE_MOTEURS_COUPES && ancien < VEILLE_MOTEURS_COUPES && !moteurs_occupe()) {
        moteurs_activer(false);
        ESP_LOGI(TAG, "inactif depuis %d s : drivers moteurs coupes", VEILLE_MOTEURS_S);
    }
    if (nouveau == VEILLE_COMPLETE) {
        camera_eteindre();
        eclairage_regler(0);
        wifi_economie(true);
        ESP_LOGI(TAG, "inactif depuis %d min : veille (camera et eclairage coupes, Wi-Fi econome)", VEILLE_DELAI_S / 60);
    }
    if (ancien == VEILLE_COMPLETE && nouveau < VEILLE_COMPLETE) {
        wifi_economie(false);
        ESP_LOGI(TAG, "reveil");
    }
    niveau = nouveau;
    veille_cb_t cb = abonne;
    if (cb) cb(nouveau, abonne_ctx);
}

static void tache(void *arg)
{
    while (1) {
        /* Ne s'endort pas pendant un mouvement */
        if (moteurs_occupe()) derniere_activite = esp_timer_get_time();
        uint32_t inactif = (uint32_t)((esp_timer_get_time() - derniere_activite) / 1000000);
        appliquer(veille_palier(inactif));
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));      /* reveil immediat par veille_activite() */
    }
}

esp_err_t veille_init(void)
{
    if (tache_h) return ESP_ERR_INVALID_STATE;
    derniere_activite = esp_timer_get_time();
    if (xTaskCreate(tache, "veille", 3072, NULL, 2, &tache_h) != pdPASS) return ESP_ERR_NO_MEM;
    ESP_LOGI(TAG, "pret : drivers coupes apres %d s, veille apres %d s", VEILLE_MOTEURS_S, VEILLE_DELAI_S);
    return ESP_OK;
}

void veille_activite(void)
{
    derniere_activite = esp_timer_get_time();
    if (tache_h && niveau != VEILLE_ACTIF) xTaskNotifyGive(tache_h);
}

veille_niveau_t veille_niveau(void) { return niveau; }

esp_err_t veille_abonner(veille_cb_t cb, void *ctx)
{
    if (abonne && cb) return ESP_ERR_INVALID_STATE;
    abonne_ctx = ctx;
    abonne = cb;
    return ESP_OK;
}
