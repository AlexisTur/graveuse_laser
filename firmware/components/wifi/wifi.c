/* wifi.c - code du module wifi (F8, F21)
 *
 * Tout est pilote par les evenements du Wi-Fi d'ESP-IDF (fonction evenement()) :
 *   demarrage -> connexion -> adresse IP obtenue -> connecte
 *                   ^                                 |
 *                   +---- nouvel essai dans 5 s <-----+   (deconnexion, reseau introuvable)
 *   Une minuterie de secours ouvre le point d'acces si rien n'est joint apres 20 s. */
#include "wifi.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "mdns.h"
#include "nvs.h"

static const char *TAG = "wifi";

static char ssid[33], mdp[65];
static volatile bool connecte = false, ap_ouvert = false;
static esp_netif_t *netif_sta = NULL;
static esp_timer_handle_t t_essai, t_secours, t_fin_ap;
static wifi_cb_t abonne = NULL;
static void *abonne_ctx = NULL;

bool wifi_identifiants_valides(const char *s, const char *m)
{
    if (!s || !m) return false;
    size_t ls = strlen(s), lm = strlen(m);
    return ls >= 1 && ls <= 32 && (lm == 0 || (lm >= 8 && lm <= 63));
}

bool wifi_connecte(void) { return connecte; }
bool wifi_point_acces(void) { return ap_ouvert; }
const char *wifi_ssid(void) { return ssid; }
const char *wifi_mdp(void) { return mdp; }

int wifi_rssi(void)
{
    wifi_ap_record_t ap;
    return connecte && esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : 0;
}

void wifi_ip(char ip[16])
{
    esp_netif_ip_info_t i;
    if (connecte && netif_sta && esp_netif_get_ip_info(netif_sta, &i) == ESP_OK) snprintf(ip, 16, IPSTR, IP2STR(&i.ip));
    else ip[0] = 0;
}

/* ---------- Point d'acces de configuration ---------- */
static void ouvrir_ap(void *arg)
{
    if (connecte || ap_ouvert) return;
    wifi_config_t ap = { 0 };
    strcpy((char *)ap.ap.ssid, WIFI_AP_SSID);
    ap.ap.ssid_len = strlen(WIFI_AP_SSID);
    strlcpy((char *)ap.ap.password, WIFI_AP_MDP, sizeof ap.ap.password);
    ap.ap.max_connection = 2;
    ap.ap.authmode = strlen(WIFI_AP_MDP) >= 8 ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    esp_wifi_set_mode(WIFI_MODE_APSTA);
    esp_wifi_set_config(WIFI_IF_AP, &ap);
    ap_ouvert = true;
    ESP_LOGW(TAG, "aucun reseau joint : point d'acces \"%s\" ouvert, page sur http://192.168.4.1/config", WIFI_AP_SSID);
}

static void fermer_ap(void *arg)
{
    if (!ap_ouvert || !connecte) return;
    esp_wifi_set_mode(WIFI_MODE_STA);
    ap_ouvert = false;
    ESP_LOGI(TAG, "point d'acces de configuration ferme");
}

/* ---------- Connexion ---------- */
static void nouvel_essai(void *arg) { if (!connecte) esp_wifi_connect(); }

static void demarrer_sntp(void)
{
    static bool fait = false;
    if (fait) return;
    fait = true;
    setenv("TZ", WIFI_FUSEAU, 1);
    tzset();
    esp_sntp_config_t c = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    esp_netif_sntp_init(&c);
}

static void evenement(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (ssid[0]) esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t *e = data;
        const char *pourquoi = e->reason == WIFI_REASON_NO_AP_FOUND ? "reseau introuvable : eteint ou en 5 GHz ?"
                             : (e->reason == WIFI_REASON_AUTH_FAIL || e->reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT
                                || e->reason == WIFI_REASON_HANDSHAKE_TIMEOUT) ? "mot de passe refuse ?" : "connexion perdue";
        if (connecte) {
            ESP_LOGW(TAG, "deconnecte de \"%s\" (%s)", ssid, pourquoi);
            connecte = false;
            if (abonne) abonne(false, abonne_ctx);
            esp_timer_start_once(t_secours, WIFI_DELAI_SECOURS_S * 1000000ULL);
        } else {
            ESP_LOGD(TAG, "\"%s\" indisponible (raison %d, %s)", ssid, e->reason, pourquoi);
        }
        if (!esp_timer_is_active(t_essai)) esp_timer_start_once(t_essai, WIFI_NOUVEL_ESSAI_S * 1000000ULL);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = data;
        connecte = true;
        esp_timer_stop(t_secours);
        ESP_LOGI(TAG, "connecte a \"%s\" (%d dBm) : page sur http://" IPSTR "/ et http://%s.local/",
                 ssid, wifi_rssi(), IP2STR(&e->ip_info.ip), WIFI_NOM_HOTE);
        if (ap_ouvert) esp_timer_start_once(t_fin_ap, WIFI_FIN_AP_S * 1000000ULL);
        demarrer_sntp();
        if (abonne) abonne(true, abonne_ctx);
    }
}

/* Identifiants : ceux enregistres en flash, sinon ceux de menuconfig */
static void charger_identifiants(void)
{
    strlcpy(ssid, CONFIG_GRAVEUSE_WIFI_SSID, sizeof ssid);
    strlcpy(mdp, CONFIG_GRAVEUSE_WIFI_MDP, sizeof mdp);
    nvs_handle_t h;
    if (nvs_open("wifi", NVS_READONLY, &h) != ESP_OK) return;
    char s[33], m[65];
    size_t ls = sizeof s, lm = sizeof m;
    if (nvs_get_str(h, "ssid", s, &ls) == ESP_OK && nvs_get_str(h, "mdp", m, &lm) == ESP_OK) {
        strcpy(ssid, s);
        strcpy(mdp, m);
    }
    nvs_close(h);
}

static void appliquer_identifiants(void)
{
    wifi_config_t wc = { 0 };
    strlcpy((char *)wc.sta.ssid, ssid, sizeof wc.sta.ssid);
    strlcpy((char *)wc.sta.password, mdp, sizeof wc.sta.password);
    wc.sta.threshold.authmode = mdp[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    wc.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    esp_wifi_set_config(WIFI_IF_STA, &wc);
}

esp_err_t wifi_init(void)
{
    if (netif_sta) return ESP_ERR_INVALID_STATE;
    ESP_ERROR_CHECK(esp_netif_init());
    esp_err_t err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
    netif_sta = esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();
    esp_netif_set_hostname(netif_sta, WIFI_NOM_HOTE);

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, evenement, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, evenement, NULL));
    const esp_timer_create_args_t a1 = { .callback = nouvel_essai, .name = "wifi_essai" };
    const esp_timer_create_args_t a2 = { .callback = ouvrir_ap, .name = "wifi_secours" };
    const esp_timer_create_args_t a3 = { .callback = fermer_ap, .name = "wifi_fin_ap" };
    ESP_ERROR_CHECK(esp_timer_create(&a1, &t_essai));
    ESP_ERROR_CHECK(esp_timer_create(&a2, &t_secours));
    ESP_ERROR_CHECK(esp_timer_create(&a3, &t_fin_ap));

    charger_identifiants();
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));    /* identifiants geres par ce module */
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    appliquer_identifiants();
    ESP_ERROR_CHECK(esp_wifi_start());
    esp_wifi_set_ps(WIFI_PS_NONE);                              /* reactivite maximale hors veille */
    esp_timer_start_once(t_secours, ssid[0] ? WIFI_DELAI_SECOURS_S * 1000000ULL : 1000);

    if (mdns_init() == ESP_OK) {
        mdns_hostname_set(WIFI_NOM_HOTE);
        mdns_instance_name_set("Graveuse laser");
        mdns_service_add(NULL, "_http", "_tcp", 80, NULL, 0);
    } else {
        ESP_LOGW(TAG, "mDNS indisponible : utiliser l'adresse IP");
    }
    if (ssid[0]) ESP_LOGI(TAG, "connexion a \"%s\"...", ssid);
    else ESP_LOGW(TAG, "aucun reseau configure");
    return ESP_OK;
}

esp_err_t wifi_enregistrer(const char *s, const char *m)
{
    if (!wifi_identifiants_valides(s, m)) return ESP_ERR_INVALID_ARG;
    nvs_handle_t h;
    esp_err_t err = nvs_open("wifi", NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_str(h, "ssid", s);
    if (err == ESP_OK) err = nvs_set_str(h, "mdp", m);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    if (err != ESP_OK) return err;
    strlcpy(ssid, s, sizeof ssid);
    strlcpy(mdp, m, sizeof mdp);
    ESP_LOGI(TAG, "nouveau reseau enregistre : \"%s\"", ssid);
    esp_wifi_disconnect();
    appliquer_identifiants();
    esp_wifi_connect();
    return ESP_OK;
}

void wifi_economie(bool econome)
{
    esp_wifi_set_ps(econome ? WIFI_PS_MIN_MODEM : WIFI_PS_NONE);
    ESP_LOGI(TAG, "mode %s", econome ? "econome (modem-sleep)" : "normal");
}

esp_err_t wifi_abonner(wifi_cb_t cb, void *ctx)
{
    if (abonne && cb) return ESP_ERR_INVALID_STATE;
    abonne_ctx = ctx;
    abonne = cb;
    return ESP_OK;
}
