/*
 * ESP32-CAM
 *  - se connecte au reseau Wi-Fi ESP32-Projet cree par l'ESP32 hub
 *  - ouvre un WebSocket vers ws://192.168.4.1/cam
 *  - envoie chaque image JPEG en trame binaire ; le hub la relaie aux navigateurs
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
#include "nvs_flash.h"
#include "esp_timer.h"
#include "esp_psram.h"
#include "esp_camera.h"
#include "esp_websocket_client.h"
#include "esp_transport.h"
#include "esp_transport_tcp.h"
#include "esp_transport_ws.h"
#include "lwip/sockets.h"

/* Fonction exportee par tcp_transport mais absente de ses en-tetes publics */
int esp_transport_get_socket(esp_transport_handle_t t);

/* Reseau et serveur du hub */
#define HUB_SSID    "ESP32-Projet"
#define HUB_PASS    "motdepasse123"
#define HUB_WS_URI  "ws://192.168.4.1/cam"
#define HUB_WS_PATH "/cam"

/* ---------- Qualite adaptative ----------
 * Avec du mouvement, les images JPEG grossissent et le Wi-Fi sature.
 * Chaque seconde, on mesure le debit reel (images/s et temps d'envoi d'une image) :
 *  - trop lent a cause du reseau -> on descend d'un niveau (2 si on passe sous 5 img/s) ;
 *  - large marge pendant 5 s     -> on remonte d'un niveau.
 * Niveau 0 = meilleure image. Les tampons sont alloues pour la VGA : on ne monte jamais au-dessus. */
#define TARGET_FPS        8      /* objectif, avec de la marge sur le minimum de 5 img/s */
#define MIN_FPS           5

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
static int level = 0, min_level = 0;

/* Une image doit tenir dans une seule trame WebSocket (le hub refuse les trames fragmentees) */
#define WS_BUFFER_SIZE    (64 * 1024)

static const char *TAG = "cam";
static esp_websocket_client_handle_t ws = NULL;
static esp_transport_handle_t ws_transport = NULL;
static bool ws_started = false;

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

/* ---------- WebSocket vers le hub ---------- */
static void ws_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    switch (id) {
    case WEBSOCKET_EVENT_CONNECTED: {
        /* Chaque trame part en 2 ecritures (en-tete puis image). Avec l'algorithme de Nagle,
         * la fin de l'image attend l'accuse de reception differe du hub (jusqu'a ~200 ms).
         * TCP_NODELAY envoie tout immediatement. */
        int fd = esp_transport_get_socket(ws_transport), one = 1;
        if (fd < 0 || setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one) != 0) {
            ESP_LOGW(TAG, "TCP_NODELAY non applique (socket %d)", fd);
        }
        ESP_LOGI(TAG, "Connectee au hub (%s)", HUB_WS_URI);
        break;
    }
    case WEBSOCKET_EVENT_DISCONNECTED:
        ESP_LOGW(TAG, "Deconnectee du hub, nouvelle tentative...");
        break;
    case WEBSOCKET_EVENT_ERROR:
        ESP_LOGW(TAG, "Erreur WebSocket");
        break;
    default:
        break;
    }
}

static void ws_init(void)
{
    /* Transport cree ici (et non par le client) pour pouvoir acceder a son socket */
    ws_transport = esp_transport_ws_init(esp_transport_tcp_init());
    esp_transport_ws_set_path(ws_transport, HUB_WS_PATH);
    esp_transport_set_default_port(ws_transport, 80);   /* sinon port 0 avec un transport externe */

    esp_websocket_client_config_t cfg = {
        .uri = HUB_WS_URI,
        .ext_transport = ws_transport,
        .buffer_size = WS_BUFFER_SIZE,     /* alloue en PSRAM (> 16 Ko) */
        .reconnect_timeout_ms = 2000,
        .network_timeout_ms = 5000,
    };
    ws = esp_websocket_client_init(&cfg);
    esp_websocket_register_events(ws, WEBSOCKET_EVENT_ANY, ws_event_handler, NULL);
}

/* ---------- Wi-Fi en station ---------- */
static void wifi_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t *e = (wifi_event_sta_disconnected_t *)data;
        ESP_LOGW(TAG, "Wi-Fi perdu (raison %d), reconnexion a \"%s\"...", e->reason, HUB_SSID);
        vTaskDelay(pdMS_TO_TICKS(1000));
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = (ip_event_got_ip_t *)data;
        ESP_LOGI(TAG, "Connectee a \"%s\", adresse " IPSTR, HUB_SSID, IP2STR(&e->ip_info.ip));
        if (!ws_started) {                 /* ensuite le client se reconnecte tout seul */
            esp_websocket_client_start(ws);
            ws_started = true;
        }
    }
}

static void wifi_init_sta(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_handler, NULL));

    wifi_config_t wc = {
        .sta = {
            .ssid = HUB_SSID,
            .password = HUB_PASS,
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wc));
    ESP_ERROR_CHECK(esp_wifi_start());
    /* Pas d'economie d'energie Wi-Fi : sinon la latence augmente fortement */
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_LOGI(TAG, "Connexion au reseau \"%s\"...", HUB_SSID);
}

/* ---------- Envoi du flux ---------- */
/* Statistiques d'une fenetre de mesure d'1 seconde */
typedef struct {
    int frames, too_big;
    int64_t t0, send_us, cap_us;
    size_t bytes;
} win_t;

static void win_reset(win_t *w) { memset(w, 0, sizeof *w); w->t0 = esp_timer_get_time(); }

/* Decide du niveau a partir de la derniere seconde, et envoie l'etat a la page */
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
    bool net_limited = send_ms > 0.5f * budget_ms || w->too_big;

    if (w->too_big) {
        apply_level(level + 2);                    /* image trop lourde pour une trame : tout de suite */
        *good_windows = *bad_windows = 0;
        *no_raise_until = now + 10000000;
    } else if (fps < TARGET_FPS && net_limited) {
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
    esp_websocket_client_send_text(ws, msg, n, pdMS_TO_TICKS(500));
}

static void stream_task(void *arg)
{
    win_t w;
    int good_windows = 0, bad_windows = 0;
    int64_t no_raise_until = 0;
    win_reset(&w);
    while (1) {
        if (!esp_websocket_client_is_connected(ws)) {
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
        if (fb->len > WS_BUFFER_SIZE) {
            w.too_big++;                     /* image trop lourde : on saute et on baisse le niveau */
        } else if (esp_websocket_client_send_bin(ws, (const char *)fb->buf, fb->len, pdMS_TO_TICKS(3000)) < 0) {
            ESP_LOGW(TAG, "Envoi de l'image echoue");
        } else {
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
    ws_init();
    wifi_init_sta();
    xTaskCreate(stream_task, "stream", 4096, NULL, 5, NULL);
}
