/* camera.c - code du module camera
 * Pilote : alimentation de l'ESP32-CAM, UART (F9, F10)
 *
 * Point electrique important (2.1, "alimentation fantome") : quand la camera est coupee, la broche TX
 * au repos (niveau haut) l'alimenterait a travers ses diodes de protection. On la repasse donc
 * en ENTREE (haute impedance) des que la camera est eteinte. */
#include "camera.h"

#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "camera";

static volatile bool allumee = false;
static char ip[16] = "";
static char ssid_mem[33], mdp_mem[65];          /* identifiants a envoyer */
static int64_t debut_us = 0;                    /* date de mise sous tension */
static camera_cb_t abonne = NULL;
static void *abonne_ctx = NULL;
static bool pret = false;

camera_msg_t camera_analyser(const char *l, char sortie[16])
{
    if (!strcmp(l, "PRETE")) return CAM_MSG_PRETE;
    if (!strncmp(l, "ERREUR", 6)) return CAM_MSG_ERREUR;
    unsigned a, b, c, d;
    char reste;
    if (sscanf(l, "IP %u.%u.%u.%u%c", &a, &b, &c, &d, &reste) == 4 && a < 256 && b < 256 && c < 256 && d < 256) {
        snprintf(sortie, 16, "%u.%u.%u.%u", a, b, c, d);
        return CAM_MSG_IP;
    }
    return CAM_MSG_INCONNU;
}

static void prevenir(camera_evt_t e) { camera_cb_t cb = abonne; if (cb) cb(e, abonne_ctx); }

/* TX en haute impedance (camera coupee) ou reliee a l'UART (camera alimentee) */
static void relier_tx(bool relie)
{
    if (relie) {
        uart_set_pin(CAM_UART, CAM_TX_GPIO, CAM_RX_GPIO, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    } else {
        gpio_reset_pin(CAM_TX_GPIO);
        gpio_set_direction(CAM_TX_GPIO, GPIO_MODE_INPUT);
        gpio_set_pull_mode(CAM_TX_GPIO, GPIO_FLOATING);
    }
}

static void envoyer_identifiants(void)
{
    char l[CAM_LIGNE_MAX];
    int n = snprintf(l, sizeof l, "WIFI %s\t%s\n", ssid_mem, mdp_mem);
    if (n > 0 && n < (int)sizeof l) uart_write_bytes(CAM_UART, l, n);
}

/* Lit les lignes de la camera ; renvoie les identifiants tant que l'IP n'est pas recue */
static void tache(void *arg)
{
    char ligne[CAM_LIGNE_MAX];
    int n = 0;
    int64_t dernier_envoi = 0;
    bool echec_signale = false;
    while (1) {
        if (!allumee) { n = 0; echec_signale = false; vTaskDelay(pdMS_TO_TICKS(100)); continue; }
        uint8_t c;
        while (uart_read_bytes(CAM_UART, &c, 1, pdMS_TO_TICKS(50)) == 1) {
            if (c == '\r') continue;
            if (c != '\n') { if (n < CAM_LIGNE_MAX - 1) ligne[n++] = (char)c; continue; }
            ligne[n] = 0;
            n = 0;
            char adresse[16];
            switch (camera_analyser(ligne, adresse)) {
            case CAM_MSG_PRETE:  envoyer_identifiants(); dernier_envoi = esp_timer_get_time(); break;
            case CAM_MSG_IP:
                if (strcmp(ip, adresse)) {
                    strcpy(ip, adresse);
                    ESP_LOGI(TAG, "camera prete : http://%s/", ip);
                    prevenir(CAMERA_EVT_IP);
                }
                break;
            case CAM_MSG_ERREUR: ESP_LOGW(TAG, "la camera signale : %s", ligne); break;
            default: break;
            }
        }
        int64_t t = esp_timer_get_time();
        if (!ip[0] && t - dernier_envoi > CAM_RELANCE_MS * 1000LL) {
            envoyer_identifiants();                 /* au cas ou "PRETE" aurait ete perdu */
            dernier_envoi = t;
        }
        if (!ip[0] && !echec_signale && t - debut_us > CAM_DELAI_MS * 1000LL) {
            echec_signale = true;
            ESP_LOGW(TAG, "pas d'adresse IP apres %d s (Wi-Fi, cablage UART ?)", CAM_DELAI_MS / 1000);
            prevenir(CAMERA_EVT_ECHEC);
        }
    }
}

esp_err_t camera_init(void)
{
    if (pret) return ESP_ERR_INVALID_STATE;
    gpio_set_level(CAM_ALIM_GPIO, !CAM_ALIM_ACTIF);
    const gpio_config_t alim = { .pin_bit_mask = 1ULL << CAM_ALIM_GPIO, .mode = GPIO_MODE_OUTPUT };
    esp_err_t err = gpio_config(&alim);
    if (err != ESP_OK) return err;
    const uart_config_t uc = {
        .baud_rate = CAM_BAUDS, .data_bits = UART_DATA_8_BITS, .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1, .flow_ctrl = UART_HW_FLOWCTRL_DISABLE, .source_clk = UART_SCLK_DEFAULT,
    };
    err = uart_driver_install(CAM_UART, 512, 0, 0, NULL, 0);
    if (err == ESP_OK) err = uart_param_config(CAM_UART, &uc);
    if (err != ESP_OK) return err;
    relier_tx(false);
    if (xTaskCreate(tache, "camera", 3072, NULL, 4, NULL) != pdPASS) return ESP_ERR_NO_MEM;
    pret = true;
    ESP_LOGI(TAG, "pret : alimentation GPIO%d (eteinte), UART%d TX GPIO%d RX GPIO%d",
             CAM_ALIM_GPIO, CAM_UART, CAM_TX_GPIO, CAM_RX_GPIO);
    return ESP_OK;
}

esp_err_t camera_allumer(const char *ssid, const char *mdp)
{
    if (!pret) return ESP_ERR_INVALID_STATE;
    if (!ssid || !*ssid || strlen(ssid) >= sizeof ssid_mem || (mdp && strlen(mdp) >= sizeof mdp_mem))
        return ESP_ERR_INVALID_ARG;
    if (allumee) return ESP_OK;
    strcpy(ssid_mem, ssid);
    strcpy(mdp_mem, mdp ? mdp : "");
    ip[0] = 0;
    uart_flush_input(CAM_UART);
    relier_tx(true);
    debut_us = esp_timer_get_time();
    gpio_set_level(CAM_ALIM_GPIO, CAM_ALIM_ACTIF);
    allumee = true;
    ESP_LOGI(TAG, "camera alimentee, attente de son adresse...");
    prevenir(CAMERA_EVT_DEMARRAGE);
    return ESP_OK;
}

void camera_eteindre(void)
{
    if (!pret || !allumee) return;
    allumee = false;
    gpio_set_level(CAM_ALIM_GPIO, !CAM_ALIM_ACTIF);
    relier_tx(false);
    ip[0] = 0;
    memset(mdp_mem, 0, sizeof mdp_mem);         /* le mot de passe ne traine pas en memoire */
    ESP_LOGI(TAG, "camera coupee");
    prevenir(CAMERA_EVT_ETEINTE);
}

bool camera_allumee(void) { return allumee; }
const char *camera_ip(void) { return ip; }

esp_err_t camera_abonner(camera_cb_t cb, void *ctx)
{
    if (abonne && cb) return ESP_ERR_INVALID_STATE;
    abonne_ctx = ctx;
    abonne = cb;
    return ESP_OK;
}
