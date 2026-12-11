#include "wifi.h"
#include <stdlib.h>
#include <time.h>
#include "esp_log.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_wifi.h"
#include "esp_timer.h"
#include "mdns.h"
#include "journal.h"

/* Module wifi : voir wifi.h pour le role et l'usage.
 *
 * Fonctionnement : tout est pilote par les evenements du pilote Wi-Fi d'ESP-IDF (fonction evenement()) :
 *   demarrage -> connexion -> adresse IP obtenue -> connecte
 *                    ^                                |
 *                    +---- nouvel essai dans 5 s <----+  (deconnexion ou reseau introuvable)
 */

#define NOUVEL_ESSAI_US   (5 * 1000000)     /* delai avant de retenter la connexion, en µs */

static volatile bool connecte = false;      /* lu par les autres taches : volatile */
static esp_timer_handle_t minuterie_essai;  /* declenche le nouvel essai sans bloquer la boucle d'evenements */

bool wifi_connecte(void) { return connecte; }
const char *wifi_ssid(void) { return CONFIG_HUB_HOME_WIFI_SSID; }

int wifi_rssi(void)
{
    wifi_ap_record_t ap;
    return connecte && esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : 0;
}

static void nouvel_essai(void *arg) { esp_wifi_connect(); }

/* Heure par le reseau, pour horodater le journal (heure de Paris, changement d'heure compris) */
static void demarrer_sntp(void)
{
    static bool fait = false;
    if (fait) return;
    fait = true;
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();
    esp_sntp_config_t c = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    esp_netif_sntp_init(&c);
}

/* Appelee par ESP-IDF a chaque evenement Wi-Fi ou IP (tache "sys_evt") : doit rester rapide,
 * d'ou la minuterie pour le nouvel essai plutot qu'une attente ici. */
static void evenement(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t *e = (wifi_event_sta_disconnected_t *)data;
        const char *pourquoi = e->reason == WIFI_REASON_NO_AP_FOUND ? "reseau introuvable : eteint ou en 5 GHz ?"
                             : (e->reason == WIFI_REASON_AUTH_FAIL || e->reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT
                                || e->reason == WIFI_REASON_HANDSHAKE_TIMEOUT) ? "mot de passe refuse ?"
                             : "connexion perdue";
        /* On ne journalise que le passage connecte -> deconnecte, pas chaque nouvel essai */
        if (connecte) journal_ecrire("wifi", "deconnecte de \"%s\" (raison %d, %s)", wifi_ssid(), e->reason, pourquoi);
        else ESP_LOGW("wifi", "\"%s\" indisponible (raison %d, %s), nouvel essai dans 5 s", wifi_ssid(), e->reason, pourquoi);
        connecte = false;
        if (!esp_timer_is_active(minuterie_essai)) esp_timer_start_once(minuterie_essai, NOUVEL_ESSAI_US);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = (ip_event_got_ip_t *)data;
        connecte = true;
        journal_ecrire("wifi", "connecte a \"%s\" (%d dBm) : page sur http://" IPSTR "/ et http://%s.local/",
                       wifi_ssid(), wifi_rssi(), IP2STR(&e->ip_info.ip), CONFIG_HUB_HOSTNAME);
        demarrer_sntp();
    }
}

/* mDNS : le hub repond au nom <CONFIG_HUB_HOSTNAME>.local et annonce un service web,
 * et le module camera s'en sert aussi pour trouver l'ESP32-CAM. */
static void demarrer_mdns(void)
{
    if (mdns_init() != ESP_OK) {
        journal_ecrire("wifi", "mDNS indisponible : la camera ne pourra pas etre trouvee automatiquement");
        return;
    }
    mdns_hostname_set(CONFIG_HUB_HOSTNAME);
    mdns_instance_name_set("Graveuse laser");
    mdns_service_add(NULL, "_http", "_tcp", 80, NULL, 0);
}

void wifi_init(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_t *sta = esp_netif_create_default_wifi_sta();
    esp_netif_set_hostname(sta, CONFIG_HUB_HOSTNAME);   /* nom affiche dans la liste des appareils de la box */

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, evenement, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, evenement, NULL));
    const esp_timer_create_args_t targs = { .callback = nouvel_essai, .name = "wifi_essai" };
    ESP_ERROR_CHECK(esp_timer_create(&targs, &minuterie_essai));

    /* Identifiants saisis dans menuconfig ; WPA2 minimum (refuse les reseaux ouverts) */
    wifi_config_t wc = {
        .sta = {
            .ssid = CONFIG_HUB_HOME_WIFI_SSID,
            .password = CONFIG_HUB_HOME_WIFI_PASSWORD,
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
            .sae_pwe_h2e = WPA3_SAE_PWE_BOTH,           /* accepte aussi les box en WPA3 */
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wc));
    ESP_ERROR_CHECK(esp_wifi_start());
    demarrer_mdns();
    journal_ecrire("wifi", "connexion a \"%s\"...", wifi_ssid());
}
