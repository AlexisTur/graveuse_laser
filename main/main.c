/*
 * ESP32-CAM - flux direct
 *  - se connecte au Wi-Fi de la maison (identifiants dans menuconfig)
 *  - s'annonce sur le reseau sous le nom esp32-cam.local (mDNS)
 *  - sert sa propre page sur http://esp32-cam.local/
 *  - /ws : WebSocket sur lequel chaque navigateur recoit les images JPEG
 *    (la page du hub s'y connecte directement : la video ne passe pas par le hub)
 *  - qualite adaptative : resolution et compression ajustees au debit mesure
 *
 * Deroulement :
 *   app_main : camera_init -> wifi_init_sta -> mdns_start -> start_webserver -> tache stream_task
 *   stream_task (boucle sans fin) :
 *     personne ne regarde ? -> attente 200 ms (on ne capture rien : economie)
 *     sinon : capture d'une image -> envoi a chaque navigateur -> statistiques
 *             toutes les secondes : adapt() choisit le niveau de qualite et envoie "stat:..." aux pages
 *
 * Reglages (menuconfig > "Camera - Wi-Fi de la maison", stockes dans sdkconfig, hors Git) :
 *   CONFIG_CAM_WIFI_SSID / CONFIG_CAM_WIFI_PASSWORD : reseau de la maison ;
 *   CONFIG_CAM_HOSTNAME : nom sur le reseau (par defaut esp32-cam), cherche par le hub.
 * Dans sdkconfig.defaults : CONFIG_HTTPD_WS_SUPPORT (WebSocket) et CONFIG_HTTPD_MAX_REQ_HDR_LEN=2048
 * (certains navigateurs de PC envoient des en-tetes > 512 octets : erreur 431 sinon).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include "esp_timer.h"
#include "esp_psram.h"
#include "esp_camera.h"
#include "esp_http_server.h"
#include "lwip/sockets.h"
#include "mdns.h"

#define WIFI_CONFIGURED   (sizeof(CONFIG_CAM_WIFI_SSID) > 1)   /* vrai si un nom de reseau a ete saisi */
#define WIFI_RETRY_US     (5000000)                       /* delai avant un nouvel essai de connexion, en µs (5s)*/

static const char *TAG = "cam";
static httpd_handle_t server = NULL;

/* ---------- Qualite adaptative ----------
 * Avec du mouvement, les images JPEG grossissent et le Wi-Fi sature.
 * Chaque seconde, on mesure le debit reel (images/s et temps d'envoi d'une image) :
 *  - trop lent a cause du reseau pendant 2 s -> on descend d'un niveau (2 si on passe sous 5 img/s) ;
 *  - large marge pendant 5 s                -> on remonte d'un niveau.
 * Niveau 0 = meilleure image. Les tampons sont alloues pour la VGA : on ne monte jamais au-dessus. */
#define TARGET_FPS        8      /* objectif, avec de la marge sur le minimum de 5 img/s */
#define MIN_FPS           5

/* Echelle de qualite, de la meilleure (0) a la plus legere (7).
 * quality = qualite JPEG du capteur OV2640 : PLUS le nombre est GRAND, plus l'image est compressee
 * (plus legere, moins nette). Pour changer le compromis netete / fluidite, c'est ce tableau qu'on modifie
 * (cahier des charges V0.6 : "image propre en priorite" -> garder la VGA plus longtemps). */
typedef struct { framesize_t size; int quality; const char *name; } level_t;
static const level_t LEVELS[] = {
    { FRAMESIZE_VGA,   12, "VGA 640x480"   },
    { FRAMESIZE_VGA,   18, "VGA 640x480"   },
    { FRAMESIZE_VGA,   25, "VGA 640x480"   },
    { FRAMESIZE_HVGA,  20, "HVGA 480x320"  },
    { FRAMESIZE_HVGA,  28, "HVGA 480x320"  },
    { FRAMESIZE_QVGA,  18, "QVGA 320x240"  },
    { FRAMESIZE_QVGA,  28, "QVGA 320x240"  },
    { FRAMESIZE_QQVGA, 25, "QQVGA 160x120" },
};
#define NB_LEVELS   (int)(sizeof LEVELS / sizeof LEVELS[0])
#define QVGA_LEVEL  5            /* premier niveau utilisable sans PSRAM */
static int level = 0;           /* niveau en cours */
static int min_level = 0;       /* meilleur niveau autorise : 0 avec PSRAM, QVGA_LEVEL sans */

/* ---------- Camera (brochage ESP32-CAM AI-Thinker) ---------- */
#define CAM_PIN_PWDN    32
#define CAM_PIN_RESET   -1
#define CAM_PIN_XCLK     0
#define CAM_PIN_SIOD    26
#define CAM_PIN_SIOC    27
#define CAM_PIN_D7      35
#define CAM_PIN_D6      34
#define CAM_PIN_D5      39
#define CAM_PIN_D4      36
#define CAM_PIN_D3      21
#define CAM_PIN_D2      19
#define CAM_PIN_D1      18
#define CAM_PIN_D0       5
#define CAM_PIN_VSYNC   25
#define CAM_PIN_HREF    23
#define CAM_PIN_PCLK    22

static esp_err_t camera_init(void)
{
    bool psram = esp_psram_is_initialized();
    camera_config_t cfg = {
        .pin_pwdn = CAM_PIN_PWDN,   .pin_reset = CAM_PIN_RESET, .pin_xclk = CAM_PIN_XCLK,
        .pin_sccb_sda = CAM_PIN_SIOD, .pin_sccb_scl = CAM_PIN_SIOC,
        .pin_d7 = CAM_PIN_D7, .pin_d6 = CAM_PIN_D6, .pin_d5 = CAM_PIN_D5, .pin_d4 = CAM_PIN_D4,
        .pin_d3 = CAM_PIN_D3, .pin_d2 = CAM_PIN_D2, .pin_d1 = CAM_PIN_D1, .pin_d0 = CAM_PIN_D0,
        .pin_vsync = CAM_PIN_VSYNC, .pin_href = CAM_PIN_HREF, .pin_pclk = CAM_PIN_PCLK,

        .xclk_freq_hz = 20000000,
        .ledc_timer = LEDC_TIMER_0,
        .ledc_channel = LEDC_CHANNEL_0,

        .pixel_format = PIXFORMAT_JPEG,
        /* La taille initiale fixe la taille des tampons : VGA (le plus grand niveau).
         * Sans PSRAM : QVGA, 1 tampon en RAM interne. */
        .frame_size   = psram ? FRAMESIZE_VGA : FRAMESIZE_QVGA,
        .jpeg_quality = psram ? LEVELS[0].quality : LEVELS[QVGA_LEVEL].quality,
        .fb_count     = psram ? 2 : 1,
        .fb_location  = psram ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM,
        /* LATEST : on envoie toujours l'image la plus recente, les images en retard sont sautees */
        .grab_mode    = psram ? CAMERA_GRAB_LATEST : CAMERA_GRAB_WHEN_EMPTY,
    };
    ESP_LOGI(TAG, "PSRAM %s", psram ? "detectee" : "absente, passage en QVGA");

    esp_err_t err = esp_camera_init(&cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Echec init camera : %s", esp_err_to_name(err));
        return err;
    }
    sensor_t *s = esp_camera_sensor_get();
    ESP_LOGI(TAG, "Camera prete (capteur PID 0x%02x)", s ? s->id.PID : 0);
    min_level = level = psram ? 0 : QVGA_LEVEL;
    return ESP_OK;
}

/* Passe au niveau l (borne entre min_level et le dernier niveau). La resolution n'est changee
 * que si elle differe : c'est l'operation la plus lente du capteur. */
static void apply_level(int l)
{
    if (l < min_level) l = min_level;
    if (l > NB_LEVELS - 1) l = NB_LEVELS - 1;
    if (l == level) return;
    sensor_t *s = esp_camera_sensor_get();
    if (LEVELS[l].size != LEVELS[level].size) s->set_framesize(s, LEVELS[l].size);
    s->set_quality(s, LEVELS[l].quality);
    ESP_LOGI(TAG, "Niveau %d -> %d : %s, qualite JPEG %d",
             level, l, LEVELS[l].name, LEVELS[l].quality);
    level = l;
}

/* ---------- Wi-Fi de la maison ---------- */
static esp_timer_handle_t wifi_retry_timer;

/* Connexion en client a la box. Tout est pilote par les evenements Wi-Fi d'ESP-IDF (wifi_handler) :
 * en cas de deconnexion, une minuterie relance la connexion 5 s plus tard, sans bloquer. */
static void wifi_retry(void *arg) { esp_wifi_connect(); }

static void wifi_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t *e = (wifi_event_sta_disconnected_t *)data;
        const char *why = e->reason == WIFI_REASON_NO_AP_FOUND ? "reseau introuvable : eteint ou en 5 GHz ?"
                        : (e->reason == WIFI_REASON_AUTH_FAIL || e->reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT
                           || e->reason == WIFI_REASON_HANDSHAKE_TIMEOUT) ? "mot de passe refuse ?"
                        : "connexion perdue";
        ESP_LOGW(TAG, "Wi-Fi \"%s\" indisponible (raison %d, %s), nouvel essai dans 5 s",
                 CONFIG_CAM_WIFI_SSID, e->reason, why);
        if (!esp_timer_is_active(wifi_retry_timer)) esp_timer_start_once(wifi_retry_timer, WIFI_RETRY_US);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = (ip_event_got_ip_t *)data;
        wifi_ap_record_t ap = { 0 };
        int rssi = esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : 0;
        ESP_LOGI(TAG, "Connectee a \"%s\" (canal %d, signal %d dBm) : flux sur http://" IPSTR "/ et http://%s.local/",
                 CONFIG_CAM_WIFI_SSID, ap.primary, rssi, IP2STR(&e->ip_info.ip), CONFIG_CAM_HOSTNAME);
    }
}

static void wifi_init_sta(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_t *sta = esp_netif_create_default_wifi_sta();
    esp_netif_set_hostname(sta, CONFIG_CAM_HOSTNAME);   /* nom affiche dans la liste des appareils de la box */

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_handler, NULL));
    const esp_timer_create_args_t targs = { .callback = wifi_retry, .name = "wifi_retry" };
    ESP_ERROR_CHECK(esp_timer_create(&targs, &wifi_retry_timer));

    wifi_config_t wc = {
        .sta = {
            .ssid = CONFIG_CAM_WIFI_SSID,
            .password = CONFIG_CAM_WIFI_PASSWORD,
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
            .sae_pwe_h2e = WPA3_SAE_PWE_BOTH,           /* accepte aussi les box en WPA3 */
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wc));
    ESP_ERROR_CHECK(esp_wifi_start());
    /* Pas d'economie d'energie Wi-Fi : sinon la latence augmente fortement */
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_LOGI(TAG, "Connexion au Wi-Fi \"%s\"...", CONFIG_CAM_WIFI_SSID);
}

/* ---------- mDNS : la camera est accessible sur http://<nom>.local/ ---------- */
static void mdns_start(void)
{
    if (mdns_init() != ESP_OK) {
        ESP_LOGW(TAG, "mDNS indisponible : utiliser l'adresse IP");
        return;
    }
    mdns_hostname_set(CONFIG_CAM_HOSTNAME);
    mdns_instance_name_set("ESP32-CAM - flux video");
    mdns_service_add(NULL, "_http", "_tcp", 80, NULL, 0);
}

/* ---------- Page de la camera (la page principale est servie par le hub) ---------- */
static const char PAGE[] =
"<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
"<title>ESP32-CAM</title>"
"<body style='font-family:sans-serif;margin:2em'>"
"<h2>ESP32-CAM - flux direct</h2>"
"<p id=etat>Connexion...</p>"
"<p id=cam style='color:#666'></p>"
"<img id=img style='max-width:100%;background:#222;min-height:120px'>"
"<script>"
"const etat=document.getElementById('etat'),img=document.getElementById('img'),cam=document.getElementById('cam');"
"let n=0,t0=Date.now(),url=null;"
"function connect(){"
"const ws=new WebSocket('ws://'+location.host+'/ws');"
"ws.binaryType='blob';"
"ws.onopen=()=>{etat.textContent='Connecte, en attente des images...';};"
"ws.onmessage=e=>{"
 "if(typeof e.data==='string'){if(e.data.startsWith('stat:'))cam.textContent='Camera : '+e.data.slice(5);return;}"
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

/* ---------- /ws : navigateurs ----------
 * Les images partent de stream_task vers toutes les sockets WebSocket ouvertes : ce gestionnaire
 * n'a rien a envoyer. Il note la connexion d'un navigateur et vide ce que celui-ci pourrait envoyer. */
static esp_err_t ws_handler(httpd_req_t *req)
{
    if (req->method == HTTP_GET) {
        ESP_LOGI(TAG, "Navigateur connecte (socket %d)", httpd_req_to_sockfd(req));
        return ESP_OK;
    }
    /* Les navigateurs n'envoient rien d'utile : on lit et on ignore */
    httpd_ws_frame_t f = { 0 };
    esp_err_t ret = httpd_ws_recv_frame(req, &f, 0);
    if (ret != ESP_OK || f.len == 0) return ret;
    if (f.len > 512) return ESP_FAIL;
    uint8_t buf[513];
    f.payload = buf;
    return httpd_ws_recv_frame(req, &f, f.len);
}

/* Chaque trame WebSocket part en 2 ecritures (en-tete puis image). Sans TCP_NODELAY,
 * l'algorithme de Nagle retient la fin de l'image jusqu'a l'accuse de reception
 * differe du navigateur (jusqu'a ~200 ms par image). */
static esp_err_t on_open(httpd_handle_t hd, int fd)
{
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    return ESP_OK;
}

static void start_webserver(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.lru_purge_enable = true;      /* libere le plus vieux socket si tout est plein */
    config.send_wait_timeout = 3;        /* un navigateur bloque ne fige pas le flux trop longtemps */
    config.open_fn = on_open;
    ESP_ERROR_CHECK(httpd_start(&server, &config));

    httpd_uri_t index_uri = { .uri = "/", .method = HTTP_GET, .handler = index_get };
    httpd_uri_t ws_uri = {
        .uri = "/ws", .method = HTTP_GET, .handler = ws_handler, .is_websocket = true,
    };
    httpd_register_uri_handler(server, &index_uri);
    httpd_register_uri_handler(server, &ws_uri);
}

/* Liste les sockets WebSocket ouverts (= navigateurs qui regardent) dans ws_fds ; renvoie leur nombre */
static size_t ws_viewers(int *ws_fds, size_t max)
{
    int fds[CONFIG_LWIP_MAX_SOCKETS];
    size_t nb = CONFIG_LWIP_MAX_SOCKETS, n = 0;
    if (!server || httpd_get_client_list(server, &nb, fds) != ESP_OK) return 0;
    for (size_t i = 0; i < nb && n < max; i++) {
        if (httpd_ws_get_fd_info(server, fds[i]) == HTTPD_WS_CLIENT_WEBSOCKET) ws_fds[n++] = fds[i];
    }
    return n;
}

/* Envoie une trame a chaque navigateur ; renvoie le nombre d'envois reussis.
 * Seule stream_task envoie : pas de risque que deux trames s'entremelent. */
static int send_to_viewers(httpd_ws_type_t type, const uint8_t *data, size_t len)
{
    int fds[CONFIG_LWIP_MAX_SOCKETS], ok = 0;
    size_t n = ws_viewers(fds, CONFIG_LWIP_MAX_SOCKETS);
    httpd_ws_frame_t f = { .type = type, .payload = (uint8_t *)data, .len = len, .final = true };
    for (size_t i = 0; i < n; i++) {
        if (httpd_ws_send_frame_async(server, fds[i], &f) == ESP_OK) ok++;
        else ESP_LOGW(TAG, "Envoi echoue vers le navigateur (socket %d)", fds[i]);
    }
    return ok;
}

/* ---------- Envoi du flux ---------- */
/* Statistiques d'une fenetre de mesure d'1 seconde */
typedef struct {
    int frames;
    int64_t t0, send_us, cap_us;
    size_t bytes;
} win_t;

static void win_reset(win_t *w) { memset(w, 0, sizeof *w); w->t0 = esp_timer_get_time(); }

/* Decide du niveau a partir de la derniere seconde, et envoie l'etat aux navigateurs.
 *  w              : statistiques de la seconde ecoulee ;
 *  good_windows   : nombre de secondes "large marge" consecutives (5 -> on remonte d'un niveau) ;
 *  bad_windows    : nombre de secondes "trop lent" consecutives (2 -> on descend) ;
 *  no_raise_until : apres une descente, pas de remontee avant cette date (evite de faire le yoyo).
 * Message envoye aux pages : "stat:VGA 640x480 q12 | 21.3 img/s | 10.5 Ko/image | envoi 12 ms | capture 15 ms"
 * (la page le decoupe sur " | " : garder ce format, voir statCamera() dans principale.html). */
static void adapt(win_t *w, int *good_windows, int *bad_windows, int64_t *no_raise_until)
{
    int64_t now = esp_timer_get_time();
    float dt = (now - w->t0) / 1e6f;
    float fps = w->frames / dt;
    float send_ms = w->frames ? w->send_us / 1000.0f / w->frames : 0;
    float cap_ms  = w->frames ? w->cap_us  / 1000.0f / w->frames : 0;
    float kb      = w->frames ? w->bytes / 1024.0f / w->frames : 0;
    const float budget_ms = 1000.0f / TARGET_FPS;

    /* Le reseau est le facteur limitant si l'envoi prend plus de la moitie du budget d'une image.
     * Sinon (capture lente, ex. faible lumiere), baisser la qualite n'aiderait pas. */
    bool net_limited = send_ms > 0.5f * budget_ms;

    if (fps < TARGET_FPS && net_limited) {
        /* 2 secondes lentes de suite : un pic Wi-Fi isole ne fait pas baisser la qualite */
        if (++*bad_windows >= 2) {
            apply_level(level + (fps < MIN_FPS ? 2 : 1));
            *bad_windows = 0;
            *no_raise_until = now + 10000000;      /* pas de remontee pendant 10 s */
        }
        *good_windows = 0;
    } else if (fps >= 1.5f * TARGET_FPS && send_ms < 0.25f * budget_ms) {
        *bad_windows = 0;
        if (++*good_windows >= 5 && now >= *no_raise_until && level > min_level) {
            apply_level(level - 1);
            *good_windows = 0;
        }
    } else {
        *good_windows = *bad_windows = 0;
    }

    char msg[160];
    int n = snprintf(msg, sizeof msg,
                     "stat:%s q%d | %.1f img/s | %.1f Ko/image | envoi %.0f ms | capture %.0f ms",
                     LEVELS[level].name, LEVELS[level].quality, fps, kb, send_ms, cap_ms);
    ESP_LOGI(TAG, "%s", msg + 5);
    send_to_viewers(HTTPD_WS_TYPE_TEXT, (const uint8_t *)msg, n);
}

/* Tache d'envoi du flux : une image a la fois, aussi vite que le Wi-Fi le permet.
 * L'envoi est synchrone : le temps d'envoi mesure est donc le vrai debit vers les navigateurs,
 * et c'est lui qui guide adapt(). */
static void stream_task(void *arg)
{
    win_t w;
    int good_windows = 0, bad_windows = 0, fd;
    int64_t no_raise_until = 0;
    win_reset(&w);
    while (1) {
        if (ws_viewers(&fd, 1) == 0) {          /* personne ne regarde : on ne capture pas */
            vTaskDelay(pdMS_TO_TICKS(200));
            win_reset(&w);
            continue;
        }
        int64_t t = esp_timer_get_time();
        camera_fb_t *fb = esp_camera_fb_get();
        int64_t t_cap = esp_timer_get_time();
        if (!fb) {
            ESP_LOGW(TAG, "Capture echouee");
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        if (send_to_viewers(HTTPD_WS_TYPE_BINARY, fb->buf, fb->len) > 0) {
            w.frames++;
            w.bytes   += fb->len;
            w.cap_us  += t_cap - t;
            w.send_us += esp_timer_get_time() - t_cap;
        }
        esp_camera_fb_return(fb);

        if (esp_timer_get_time() - w.t0 >= 1000000) {
            adapt(&w, &good_windows, &bad_windows, &no_raise_until);
            win_reset(&w);
        }
    }
}

void app_main(void)
{
    esp_err_t r = nvs_flash_init();
    if (r == ESP_ERR_NVS_NO_FREE_PAGES || r == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }
    if (camera_init() != ESP_OK) {
        ESP_LOGE(TAG, "Pas de camera : rien a envoyer, verifier la nappe du capteur");
        return;
    }
    if (!WIFI_CONFIGURED) {
        ESP_LOGE(TAG, "Aucun Wi-Fi configure (menuconfig > \"Camera - Wi-Fi de la maison\")");
        return;
    }
    wifi_init_sta();
    mdns_start();
    start_webserver();
    xTaskCreate(stream_task, "stream", 4096, NULL, 5, NULL);
}
