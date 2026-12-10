/*
 * ESP32 "hub"
 *  - cree le reseau Wi-Fi ESP32-Projet (point d'acces, 192.168.4.1) pour la camera
 *  - se connecte au Wi-Fi de la maison s'il est configure dans menuconfig
 *  - sert la page web sur son adresse de la maison, sur http://esp32-hub.local/
 *    et sur http://192.168.4.1/
 *  - /cam : WebSocket sur lequel l'ESP32-CAM pousse ses images JPEG
 *  - /ws  : WebSocket des navigateurs, qui recoivent chaque image relayee
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "esp_http_server.h"
#include "lwip/sockets.h"
#include "mdns.h"

#define AP_SSID     "ESP32-Projet"
#define AP_PASS     "motdepasse123"    /* 8 caracteres minimum */
#define AP_CHANNEL  1
#define AP_MAX_CONN 4

#define MAX_FRAME   (64 * 1024)        /* taille max d'une image acceptee depuis la camera */

static const char *TAG = "hub";
static httpd_handle_t server = NULL;
static volatile int cam_fd = -1;       /* socket de l'ESP32-CAM, -1 si absente */

/* Relais en parallele :
 *  - la tache du serveur HTTP recoit l'image N+1 de la camera...
 *  - ...pendant que relay_task envoie l'image N aux navigateurs.
 * slot_free limite a 2 le nombre d'images en memoire (une recue, une envoyee) et
 * ralentit la camera au rythme reel des navigateurs : sa mesure de debit reste juste. */
typedef struct { uint8_t *buf; size_t len; } frame_t;
static QueueHandle_t frame_q;          /* 1 image en attente d'envoi */
static SemaphoreHandle_t slot_free;    /* rendu par relay_task des qu'il prend une image */
static SemaphoreHandle_t viewers_lock; /* un seul envoi a la fois vers les navigateurs */

/* ---------- Wi-Fi : point d'acces pour la camera + station sur le Wi-Fi de la maison ----------
 * Le point d'acces ESP32-Projet reste toujours actif : la camera s'y connecte directement.
 * Si un Wi-Fi maison est configure (menuconfig > "Hub - Wi-Fi de la maison"), le hub s'y
 * connecte aussi et sert la page sur son adresse de la maison et sur http://<nom>.local/.
 * Attention : en mode AP + station, le point d'acces prend le canal de la box. */
#define HOME_WIFI_ENABLED   (sizeof(CONFIG_HUB_HOME_WIFI_SSID) > 1)
/* Chaque tentative balaie tous les canaux : le point d'acces change de canal et la camera
 * perd des images. Si le reseau reste introuvable, on espace les essais : 15 s, 30 s, 1 min, 2 min. */
#define HOME_RETRY_MIN_US   (15 * 1000000LL)
#define HOME_RETRY_MAX_US   (120 * 1000000LL)

static esp_timer_handle_t home_retry_timer;
static int64_t home_retry_us = HOME_RETRY_MIN_US;

static void home_retry(void *arg) { esp_wifi_connect(); }

static void wifi_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STACONNECTED) {
        wifi_event_ap_staconnected_t *e = (wifi_event_ap_staconnected_t *)data;
        ESP_LOGI(TAG, "Client Wi-Fi connecte : " MACSTR, MAC2STR(e->mac));
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STADISCONNECTED) {
        wifi_event_ap_stadisconnected_t *e = (wifi_event_ap_stadisconnected_t *)data;
        ESP_LOGI(TAG, "Client Wi-Fi deconnecte : " MACSTR, MAC2STR(e->mac));
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        ESP_LOGI(TAG, "Connexion au Wi-Fi de la maison \"%s\"...", CONFIG_HUB_HOME_WIFI_SSID);
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t *e = (wifi_event_sta_disconnected_t *)data;
        const char *why = e->reason == WIFI_REASON_NO_AP_FOUND ? "reseau introuvable : eteint ou en 5 GHz ?"
                        : (e->reason == WIFI_REASON_AUTH_FAIL || e->reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT
                           || e->reason == WIFI_REASON_HANDSHAKE_TIMEOUT) ? "mot de passe refuse ?"
                        : "connexion perdue";
        ESP_LOGW(TAG, "Wi-Fi de la maison indisponible (raison %d, %s), nouvel essai dans %lld s",
                 e->reason, why, home_retry_us / 1000000);
        if (!esp_timer_is_active(home_retry_timer)) {
            esp_timer_start_once(home_retry_timer, home_retry_us);
            home_retry_us = home_retry_us * 2 > HOME_RETRY_MAX_US ? HOME_RETRY_MAX_US : home_retry_us * 2;
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = (ip_event_got_ip_t *)data;
        home_retry_us = HOME_RETRY_MIN_US;              /* connexion reussie : delai remis a zero */
        uint8_t ch; wifi_second_chan_t ch2;
        esp_wifi_get_channel(&ch, &ch2);
        ESP_LOGI(TAG, "Connecte a \"%s\" (canal %d) : page sur http://" IPSTR "/ et http://%s.local/",
                 CONFIG_HUB_HOME_WIFI_SSID, ch, IP2STR(&e->ip_info.ip), CONFIG_HUB_HOSTNAME);
    }
}

static void wifi_init(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();
    esp_netif_t *sta = esp_netif_create_default_wifi_sta();
    esp_netif_set_hostname(sta, CONFIG_HUB_HOSTNAME);   /* nom affiche dans la liste des appareils de la box */

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_handler, NULL));
    const esp_timer_create_args_t targs = { .callback = home_retry, .name = "home_retry" };
    ESP_ERROR_CHECK(esp_timer_create(&targs, &home_retry_timer));

    wifi_config_t ap = {
        .ap = {
            .ssid = AP_SSID,
            .ssid_len = strlen(AP_SSID),
            .channel = AP_CHANNEL,
            .password = AP_PASS,
            .max_connection = AP_MAX_CONN,
            .authmode = WIFI_AUTH_WPA2_PSK,
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(HOME_WIFI_ENABLED ? WIFI_MODE_APSTA : WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap));

    /* Une seule radio pour les deux reseaux : sans ce reglage, le point d'acces passe en 40 MHz
     * alors que la box reste en 20 MHz, et la radio change de largeur en permanence
     * (blocages d'1 s et coupures de la camera). Tout en 20 MHz. */
    esp_err_t bw = esp_wifi_set_bandwidth(WIFI_IF_AP, WIFI_BW_HT20);
    if (bw == ESP_OK && HOME_WIFI_ENABLED) bw = esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20);
    if (bw != ESP_OK) ESP_LOGW(TAG, "Largeur 20 MHz non appliquee : %s", esp_err_to_name(bw));

    if (HOME_WIFI_ENABLED) {
        wifi_config_t st = {
            .sta = {
                .ssid = CONFIG_HUB_HOME_WIFI_SSID,
                .password = CONFIG_HUB_HOME_WIFI_PASSWORD,
                .threshold.authmode = WIFI_AUTH_WPA2_PSK,
                .sae_pwe_h2e = WPA3_SAE_PWE_BOTH,       /* accepte aussi les box en WPA3 */
            },
        };
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &st));
    } else {
        ESP_LOGW(TAG, "Aucun Wi-Fi maison configure (menuconfig > \"Hub - Wi-Fi de la maison\")");
    }

    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));      /* pas d'economie d'energie : latence minimale */
    ESP_LOGI(TAG, "Reseau Wi-Fi \"%s\" cree pour la camera, page aussi sur http://192.168.4.1/", AP_SSID);
}

/* ---------- mDNS : la page est accessible sur http://<nom>.local/ ---------- */
static void mdns_start(void)
{
    if (mdns_init() != ESP_OK) {
        ESP_LOGW(TAG, "mDNS indisponible : utiliser l'adresse IP");
        return;
    }
    mdns_hostname_set(CONFIG_HUB_HOSTNAME);
    mdns_instance_name_set("ESP32 hub - flux ESP32-CAM");
    mdns_service_add(NULL, "_http", "_tcp", 80, NULL, 0);
}

/* ---------- Page web ---------- */
static const char PAGE[] =
"<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
"<title>ESP32 hub</title>"
"<body style='font-family:sans-serif;margin:2em'>"
"<h2>ESP32 hub - flux de l'ESP32-CAM</h2>"
"<p id=etat>Connexion...</p>"
"<p id=cam style='color:#666'></p>"
"<img id=img style='max-width:100%;background:#222;min-height:120px'>"
"<pre id=log></pre>"
"<script>"
"const etat=document.getElementById('etat'),log=document.getElementById('log'),img=document.getElementById('img'),cam=document.getElementById('cam');"
"let n=0,t0=Date.now(),url=null;"
"function connect(){"
"const ws=new WebSocket('ws://'+location.host+'/ws');"
"ws.binaryType='blob';"
"ws.onopen=()=>{etat.textContent='Connecte au hub, en attente des images...';};"
"ws.onmessage=e=>{"
 "if(typeof e.data==='string'&&e.data.startsWith('stat:')){cam.textContent='Camera : '+e.data.slice(5);return;}"
 "if(typeof e.data==='string'){log.textContent=e.data+'\\n'+log.textContent.split('\\n').slice(0,9).join('\\n');return;}"
 "if(url)URL.revokeObjectURL(url);url=URL.createObjectURL(e.data);img.src=url;n++;"
 "const dt=(Date.now()-t0)/1000;if(dt>=2){etat.textContent='Connecte - '+(n/dt).toFixed(1)+' images/s, '+(e.data.size/1024).toFixed(1)+' Ko';n=0;t0=Date.now();}"
"};"
"ws.onclose=()=>{etat.textContent='Deconnecte, nouvelle tentative...';setTimeout(connect,2000);};"
"}"
"connect();"
"</script></body>";

static esp_err_t index_get(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_send(req, PAGE, HTTPD_RESP_USE_STRLEN);
}

/* ---------- Relais vers les navigateurs ----------
 * Appele depuis relay_task (images) et depuis la tache du serveur (textes).
 * viewers_lock evite que deux trames s'entremelent sur le meme socket. */
static void send_to_viewers(httpd_ws_type_t type, const uint8_t *data, size_t len, int skip_fd)
{
    int fds[CONFIG_LWIP_MAX_SOCKETS];
    size_t nb = CONFIG_LWIP_MAX_SOCKETS;
    if (!server || httpd_get_client_list(server, &nb, fds) != ESP_OK) return;

    httpd_ws_frame_t f = { .type = type, .payload = (uint8_t *)data, .len = len, .final = true };
    xSemaphoreTake(viewers_lock, portMAX_DELAY);
    for (size_t i = 0; i < nb; i++) {
        if (fds[i] == skip_fd || fds[i] == cam_fd) continue;
        if (httpd_ws_get_fd_info(server, fds[i]) != HTTPD_WS_CLIENT_WEBSOCKET) continue;
        if (httpd_ws_send_frame_async(server, fds[i], &f) != ESP_OK) {
            ESP_LOGW(TAG, "Envoi echoue vers le navigateur (socket %d)", fds[i]);
        }
    }
    xSemaphoreGive(viewers_lock);
}

static void relay_task(void *arg)
{
    frame_t fr;
    int frames = 0;
    int64_t t0 = esp_timer_get_time();
    while (1) {
        if (xQueueReceive(frame_q, &fr, pdMS_TO_TICKS(1000)) == pdTRUE) {
            xSemaphoreGive(slot_free);              /* le serveur peut deja lire l'image suivante */
            send_to_viewers(HTTPD_WS_TYPE_BINARY, fr.buf, fr.len, -1);
            free(fr.buf);
            frames++;
        }
        int64_t dt = esp_timer_get_time() - t0;
        if (dt >= 5000000) {
            if (frames) {
                ESP_LOGI(TAG, "%.1f images/s relayees, derniere image %u octets, RAM libre %u",
                         frames * 1e6 / dt, (unsigned)fr.len, (unsigned)esp_get_free_heap_size());
            }
            frames = 0; t0 = esp_timer_get_time();
        }
    }
}

static void send_text_to_viewers(const char *msg, int skip_fd)
{
    send_to_viewers(HTTPD_WS_TYPE_TEXT, (const uint8_t *)msg, strlen(msg), skip_fd);
}

/* ---------- /cam : reception des images de l'ESP32-CAM ---------- */
static esp_err_t ws_cam_handler(httpd_req_t *req)
{
    if (req->method == HTTP_GET) {
        cam_fd = httpd_req_to_sockfd(req);
        ESP_LOGI(TAG, "ESP32-CAM connectee (socket %d)", cam_fd);
        send_text_to_viewers("camera connectee", -1);
        return ESP_OK;
    }

    /* Attend que relay_task ait pris l'image precedente (au plus 2 images en memoire).
     * Si les navigateurs sont bloques plus de 3 s, l'image sera lue puis jetee. */
    bool have_slot = xSemaphoreTake(slot_free, pdMS_TO_TICKS(3000)) == pdTRUE;

    httpd_ws_frame_t f = { 0 };
    esp_err_t ret = httpd_ws_recv_frame(req, &f, 0);     /* lit l'en-tete : type et taille */
    if (ret != ESP_OK) goto release;

    /* Texte de la camera (etat du flux) : transmis tel quel aux navigateurs */
    if (f.type == HTTPD_WS_TYPE_TEXT && f.final && f.len > 0 && f.len < 256) {
        char txt[256];
        f.payload = (uint8_t *)txt;
        ret = httpd_ws_recv_frame(req, &f, f.len);
        if (ret == ESP_OK) send_to_viewers(HTTPD_WS_TYPE_TEXT, f.payload, f.len, -1);
        goto release;
    }

    if (f.type != HTTPD_WS_TYPE_BINARY || !f.final || f.len == 0 || f.len > MAX_FRAME) {
        ESP_LOGW(TAG, "Trame camera refusee (type %d, final %d, %u octets) : connexion fermee",
                 f.type, f.final, (unsigned)f.len);
        ret = ESP_FAIL;                                   /* la camera se reconnectera */
        goto release;
    }

    frame_t fr = { .buf = malloc(f.len), .len = f.len };
    if (!fr.buf) {
        ESP_LOGE(TAG, "Plus de memoire pour une image de %u octets", (unsigned)f.len);
        ret = ESP_ERR_NO_MEM;
        goto release;
    }
    f.payload = fr.buf;
    ret = httpd_ws_recv_frame(req, &f, f.len);
    if (ret == ESP_OK && have_slot && xQueueSend(frame_q, &fr, 0) == pdTRUE) {
        return ESP_OK;                    /* relay_task libere l'image et rendra le slot */
    }
    free(fr.buf);                         /* erreur de lecture, ou navigateurs trop lents : image jetee */

release:
    if (have_slot) xSemaphoreGive(slot_free);
    return ret;
}

/* ---------- /ws : navigateurs ---------- */
static esp_err_t ws_viewer_handler(httpd_req_t *req)
{
    if (req->method == HTTP_GET) {
        ESP_LOGI(TAG, "Navigateur connecte (socket %d)", httpd_req_to_sockfd(req));
        return ESP_OK;
    }
    httpd_ws_frame_t f = { 0 };
    esp_err_t ret = httpd_ws_recv_frame(req, &f, 0);
    if (ret != ESP_OK) return ret;
    if (f.len > 0 && f.len < 512) {
        uint8_t *buf = calloc(1, f.len + 1);
        if (!buf) return ESP_ERR_NO_MEM;
        f.payload = buf;
        ret = httpd_ws_recv_frame(req, &f, f.len);
        if (ret == ESP_OK) ESP_LOGI(TAG, "Recu du navigateur : %s", (char *)buf);
        free(buf);
    }
    return ret;
}

/* Ouverture d'un socket : chaque trame WebSocket part en 2 ecritures (en-tete puis donnees).
 * Sans TCP_NODELAY, l'algorithme de Nagle retient la fin de l'image jusqu'a l'accuse de
 * reception differe du navigateur (jusqu'a ~200 ms par image). */
static esp_err_t on_open(httpd_handle_t hd, int fd)
{
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    return ESP_OK;
}

/* Fermeture d'un socket : on repere le depart de la camera */
static void on_close(httpd_handle_t hd, int fd)
{
    if (fd == cam_fd) {
        cam_fd = -1;
        ESP_LOGW(TAG, "ESP32-CAM deconnectee");
        send_text_to_viewers("camera deconnectee", fd);
    }
    close(fd);
}

/* ---------- Serveur HTTP ---------- */
static void start_webserver(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.lru_purge_enable = true;      /* libere le plus vieux socket si tout est plein */
    config.send_wait_timeout = 3;        /* un navigateur bloque ne fige pas le relais trop longtemps */
    config.open_fn = on_open;
    config.close_fn = on_close;
    ESP_ERROR_CHECK(httpd_start(&server, &config));

    httpd_uri_t index_uri = { .uri = "/", .method = HTTP_GET, .handler = index_get };
    httpd_uri_t cam_uri = {
        .uri = "/cam", .method = HTTP_GET, .handler = ws_cam_handler, .is_websocket = true,
    };
    httpd_uri_t ws_uri = {
        .uri = "/ws", .method = HTTP_GET, .handler = ws_viewer_handler, .is_websocket = true,
    };
    httpd_register_uri_handler(server, &index_uri);
    httpd_register_uri_handler(server, &cam_uri);
    httpd_register_uri_handler(server, &ws_uri);
}

void app_main(void)
{
    esp_err_t r = nvs_flash_init();
    if (r == ESP_ERR_NVS_NO_FREE_PAGES || r == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }
    frame_q = xQueueCreate(1, sizeof(frame_t));
    slot_free = xSemaphoreCreateBinary();
    xSemaphoreGive(slot_free);
    viewers_lock = xSemaphoreCreateMutex();

    wifi_init();
    mdns_start();
    start_webserver();
    xTaskCreate(relay_task, "relay", 4096, NULL, 5, NULL);
}
