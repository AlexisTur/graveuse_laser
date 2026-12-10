/*
 * ESP32 "hub" - flux direct
 *  - se connecte au Wi-Fi de la maison (identifiants dans menuconfig)
 *  - sert la page web sur son adresse IP et sur http://esp32-hub.local/
 *  - cherche l'ESP32-CAM sur le reseau (mDNS, esp32-cam.local) et donne son adresse a la page
 *  - la page affiche le flux en se connectant DIRECTEMENT a la camera :
 *    la video ne passe pas par le hub, dont la radio reste libre
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "esp_http_server.h"
#include "mdns.h"

#define HOME_WIFI_ENABLED   (sizeof(CONFIG_HUB_HOME_WIFI_SSID) > 1)
#define WIFI_RETRY_US       (5 * 1000000)
#define CAM_LOOKUP_MS       10000         /* recherche de la camera toutes les 10 s */

static const char *TAG = "hub";
static httpd_handle_t server = NULL;
static volatile bool wifi_up = false;
static char cam_ip[16] = "";              /* adresse de la camera, "" si introuvable */

/* ---------- Wi-Fi de la maison ---------- */
static esp_timer_handle_t wifi_retry_timer;

static void wifi_retry(void *arg) { esp_wifi_connect(); }

static void wifi_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t *e = (wifi_event_sta_disconnected_t *)data;
        wifi_up = false;
        const char *why = e->reason == WIFI_REASON_NO_AP_FOUND ? "reseau introuvable : eteint ou en 5 GHz ?"
                        : (e->reason == WIFI_REASON_AUTH_FAIL || e->reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT
                           || e->reason == WIFI_REASON_HANDSHAKE_TIMEOUT) ? "mot de passe refuse ?"
                        : "connexion perdue";
        ESP_LOGW(TAG, "Wi-Fi \"%s\" indisponible (raison %d, %s), nouvel essai dans 5 s",
                 CONFIG_HUB_HOME_WIFI_SSID, e->reason, why);
        if (!esp_timer_is_active(wifi_retry_timer)) esp_timer_start_once(wifi_retry_timer, WIFI_RETRY_US);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = (ip_event_got_ip_t *)data;
        wifi_up = true;
        ESP_LOGI(TAG, "Connecte a \"%s\" : page sur http://" IPSTR "/ et http://%s.local/",
                 CONFIG_HUB_HOME_WIFI_SSID, IP2STR(&e->ip_info.ip), CONFIG_HUB_HOSTNAME);
    }
}

static void wifi_init_sta(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_t *sta = esp_netif_create_default_wifi_sta();
    esp_netif_set_hostname(sta, CONFIG_HUB_HOSTNAME);   /* nom affiche dans la liste des appareils de la box */

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_handler, NULL));
    const esp_timer_create_args_t targs = { .callback = wifi_retry, .name = "wifi_retry" };
    ESP_ERROR_CHECK(esp_timer_create(&targs, &wifi_retry_timer));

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
    ESP_LOGI(TAG, "Connexion au Wi-Fi \"%s\"...", CONFIG_HUB_HOME_WIFI_SSID);
}

/* ---------- mDNS : page sur http://<nom>.local/ et recherche de la camera ---------- */
static void mdns_start(void)
{
    if (mdns_init() != ESP_OK) {
        ESP_LOGW(TAG, "mDNS indisponible : la camera ne pourra pas etre trouvee automatiquement");
        return;
    }
    mdns_hostname_set(CONFIG_HUB_HOSTNAME);
    mdns_instance_name_set("ESP32 hub - graveuse");
    mdns_service_add(NULL, "_http", "_tcp", 80, NULL, 0);
}

/* Cherche regulierement l'adresse de la camera. La page la recoit via /camip : ca marche
 * aussi sur Android, dont le navigateur ne sait pas toujours resoudre les noms en .local */
static void cam_lookup_task(void *arg)
{
    while (1) {
        if (wifi_up) {
            esp_ip4_addr_t addr = { 0 };
            char ip[16] = "";
            if (mdns_query_a(CONFIG_HUB_CAM_HOSTNAME, 2000, &addr) == ESP_OK) {
                snprintf(ip, sizeof ip, IPSTR, IP2STR(&addr));
            }
            if (strcmp(ip, cam_ip) != 0) {
                if (ip[0]) ESP_LOGI(TAG, "Camera trouvee : %s.local = %s", CONFIG_HUB_CAM_HOSTNAME, ip);
                else       ESP_LOGW(TAG, "Camera %s.local introuvable sur le reseau", CONFIG_HUB_CAM_HOSTNAME);
                strcpy(cam_ip, ip);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(CAM_LOOKUP_MS));
    }
}

/* ---------- Page web ----------
 * La page demande au hub l'adresse de la camera (/camip), puis ouvre le WebSocket
 * directement vers la camera : ws://<adresse camera>/ws */
static const char PAGE[] =
"<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
"<title>ESP32 hub</title>"
"<body style='font-family:sans-serif;margin:2em'>"
"<h2>ESP32 hub - flux de l'ESP32-CAM</h2>"
"<p id=etat>Recherche de la camera...</p>"
"<p id=cam style='color:#666'></p>"
"<img id=img style='max-width:100%;background:#222;min-height:120px'>"
"<p style='color:#666;font-size:.9em'>Flux direct de la camera : <a id=lien href=#>-</a></p>"
"<script>"
"const $=id=>document.getElementById(id),etat=$('etat'),img=$('img'),cam=$('cam'),lien=$('lien');"
"let n=0,t0=Date.now(),url=null;"
"async function camIp(){try{const r=await fetch('/camip',{cache:'no-store'});return (await r.json()).ip;}catch(e){return '';}}"
"async function connect(){"
"const ip=await camIp();"
"if(!ip){etat.textContent='Camera introuvable sur le reseau, nouvel essai...';setTimeout(connect,3000);return;}"
"lien.href=lien.textContent='http://'+ip+'/';"
"const ws=new WebSocket('ws://'+ip+'/ws');"
"ws.binaryType='blob';"
"ws.onopen=()=>{etat.textContent='Connecte a la camera ('+ip+'), en attente des images...';};"
"ws.onmessage=e=>{"
 "if(typeof e.data==='string'){if(e.data.startsWith('stat:'))cam.textContent='Camera : '+e.data.slice(5);return;}"
 "if(url)URL.revokeObjectURL(url);url=URL.createObjectURL(e.data);img.src=url;n++;"
 "const dt=(Date.now()-t0)/1000;if(dt>=2){etat.textContent='Connecte a la camera ('+ip+') - '+(n/dt).toFixed(1)+' images/s, '+(e.data.size/1024).toFixed(1)+' Ko';n=0;t0=Date.now();}"
"};"
"ws.onclose=()=>{etat.textContent='Camera deconnectee, nouvelle tentative...';setTimeout(connect,2000);};"
"}"
"connect();"
"</script></body>";

static esp_err_t index_get(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_send(req, PAGE, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t camip_get(httpd_req_t *req)
{
    char json[40];
    snprintf(json, sizeof json, "{\"ip\":\"%s\"}", cam_ip);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, json, HTTPD_RESP_USE_STRLEN);
}

static void start_webserver(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.lru_purge_enable = true;
    ESP_ERROR_CHECK(httpd_start(&server, &config));

    httpd_uri_t index_uri = { .uri = "/",      .method = HTTP_GET, .handler = index_get };
    httpd_uri_t camip_uri = { .uri = "/camip", .method = HTTP_GET, .handler = camip_get };
    httpd_register_uri_handler(server, &index_uri);
    httpd_register_uri_handler(server, &camip_uri);
}

void app_main(void)
{
    esp_err_t r = nvs_flash_init();
    if (r == ESP_ERR_NVS_NO_FREE_PAGES || r == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }
    if (!HOME_WIFI_ENABLED) {
        ESP_LOGE(TAG, "Aucun Wi-Fi configure (menuconfig > \"Hub - Wi-Fi de la maison\")");
        return;
    }
    wifi_init_sta();
    mdns_start();
    start_webserver();
    xTaskCreate(cam_lookup_task, "cam_lookup", 4096, NULL, 4, NULL);
}
