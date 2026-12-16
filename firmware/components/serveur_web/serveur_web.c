/* serveur_web.c - code du module serveur_web (F21, F22)
 * Repris du hub (branche flux-video-direct), deja eprouve, et etendu aux commandes de la graveuse.
 * Voir serveur_web.h pour les adresses et les messages. */
#include "serveur_web.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "cJSON.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "etat_machine.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "journal.h"
#include "wifi.h"

static const char *TAG = "serveur_web";

static httpd_handle_t serveur = NULL;
/* Verrou des envois : plusieurs taches envoient (serveur, journal, etat_machine, tache_etat) et deux
 * trames ne doivent pas s'entremeler sur une meme socket. Recursif : un envoi qui ecrit au journal
 * (qui envoie a son tour) ne se bloque pas lui-meme. */
static SemaphoreHandle_t envoi;

/* ---------- Fichiers integres au firmware ----------
 * EMBED_TXTFILES (CMakeLists.txt) copie les pages dans le firmware ; l'editeur de liens cree les
 * symboles _binary_<nom>_start et _end. Un 0 final est ajoute : on l'enleve a l'envoi. */
#define FICHIER(nom) \
    extern const char nom##_debut[] asm("_binary_" #nom "_start"); \
    extern const char nom##_fin[]   asm("_binary_" #nom "_end");
FICHIER(principale_html) FICHIER(fichiers_html) FICHIER(journal_html) FICHIER(config_html)
FICHIER(style_css) FICHIER(commun_js)

typedef struct { const char *uri, *type, *debut, *fin; } page_t;
static const page_t PAGES[] = {
    { "/",          "text/html; charset=utf-8",              principale_html_debut, principale_html_fin },
    { "/fichiers",  "text/html; charset=utf-8",              fichiers_html_debut,   fichiers_html_fin },
    { "/journal",   "text/html; charset=utf-8",              journal_html_debut,    journal_html_fin },
    { "/config",    "text/html; charset=utf-8",              config_html_debut,     config_html_fin },
    { "/style.css", "text/css; charset=utf-8",               style_css_debut,       style_css_fin },
    { "/commun.js", "application/javascript; charset=utf-8", commun_js_debut,       commun_js_fin },
};

static esp_err_t page_get(httpd_req_t *req)
{
    const page_t *p = req->user_ctx;
    httpd_resp_set_type(req, p->type);
    return httpd_resp_send(req, p->debut, p->fin - p->debut - 1);
}

static esp_err_t camip_get(httpd_req_t *req)
{
    machine_etat_t m;
    machine_get_state(&m);
    char json[40];
    snprintf(json, sizeof json, "{\"ip\":\"%s\"}", m.camera_ip);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, json, HTTPD_RESP_USE_STRLEN);
}

/* ---------- Messages JSON (ecrits a la main : plus leger que cJSON, qui ne sert qu'a decoder) ---------- */
size_t json_texte(char *buf, size_t pos, size_t taille, const char *texte)
{
    if (pos < taille) buf[pos++] = '"';
    for (const unsigned char *c = (const unsigned char *)texte; *c && pos + 7 < taille; c++) {
        if (*c == '"' || *c == '\\') { buf[pos++] = '\\'; buf[pos++] = *c; }
        else if (*c < 0x20) pos += snprintf(buf + pos, taille - pos, "\\u%04x", *c);
        else buf[pos++] = *c;
    }
    if (pos < taille) buf[pos++] = '"';
    if (pos < taille) buf[pos] = 0;
    return pos;
}

#define VF(b) ((b) ? "true" : "false")

int serveur_web_json_etat(char *buf, size_t taille)
{
    machine_etat_t m;
    machine_get_state(&m);
    size_t n = snprintf(buf, taille, "{\"etat\":\"%s\",\"wifi\":{\"connecte\":%s,\"rssi\":%d,\"mode\":\"%s\",\"ssid\":",
                        machine_nom_etat(m.etat), VF(wifi_connecte()), wifi_rssi(), wifi_point_acces() ? "ap" : "sta");
    n = json_texte(buf, n, taille, wifi_ssid());
    if (n >= taille) return taille - 1;
    n += snprintf(buf + n, taille - n,
                  "},\"fdc\":{\"x\":%s,\"y\":%s,\"z\":%s},\"ventilo\":%s,\"eclairage\":%.0f,\"laser\":%.0f,"
                  "\"pos\":{\"x\":%.1f,\"y\":%.1f,\"z\":%.1f},\"origine\":%s,"
                  "\"secu\":{\"capot\":%s,\"alim\":%s,\"defauts\":%u},\"flamme\":[%.0f,%.0f],"
                  "\"camera\":{\"allumee\":%s,\"ip\":\"%s\"},\"carte\":%s,\"alerte\":\"%s\"}",
                  VF(m.fdc[0]), VF(m.fdc[1]), VF(m.fdc[2]), VF(m.ventilo > 0), m.eclairage, m.laser,
                  m.pos[0], m.pos[1], m.pos[2], VF(m.origine_faite),
                  VF(m.capot_ferme), VF(m.alim_12v), m.defauts, m.flamme[0], m.flamme[1],
                  VF(m.camera_allumee), m.camera_ip, VF(m.carte_sd), m.alerte);
    return n < taille ? (int)n : (int)taille - 1;
}

/* ---------- Envoi aux pages ---------- */
static void envoyer_a(int fd, const char *json)
{
    httpd_ws_frame_t f = { .type = HTTPD_WS_TYPE_TEXT, .payload = (uint8_t *)json, .len = strlen(json), .final = true };
    xSemaphoreTakeRecursive(envoi, portMAX_DELAY);
    httpd_ws_send_frame_async(serveur, fd, &f);
    xSemaphoreGiveRecursive(envoi);
}

static void diffuser(const char *json)
{
    if (!serveur) return;
    int fds[CONFIG_LWIP_MAX_SOCKETS];
    size_t n = CONFIG_LWIP_MAX_SOCKETS;
    if (httpd_get_client_list(serveur, &n, fds) != ESP_OK) return;
    for (size_t i = 0; i < n; i++)
        if (httpd_ws_get_fd_info(serveur, fds[i]) == HTTPD_WS_CLIENT_WEBSOCKET) envoyer_a(fds[i], json);
}

static void diffuser_etat(void)
{
    static char json[WEB_TAILLE_ETAT];          /* static : appele depuis des taches a petite pile */
    xSemaphoreTakeRecursive(envoi, portMAX_DELAY);
    serveur_web_json_etat(json, sizeof json);
    diffuser(json);
    xSemaphoreGiveRecursive(envoi);
}

static void sur_log(const char *ligne)
{
    char json[JOURNAL_LONGUEUR * 2 + 16];
    size_t n = snprintf(json, sizeof json, "{\"log\":");
    n = json_texte(json, n, sizeof json - 2, ligne);
    strcpy(json + n, "}");
    diffuser(json);
}

/* Tampon qui grandit au fil des ajouts (historique du journal, liste des fichiers) */
typedef struct { char *buf; size_t pos, taille; } tampon_t;

static void ajouter_ligne(const char *ligne, void *ctx)
{
    tampon_t *t = ctx;
    if (t->buf[t->pos - 1] != '[') t->buf[t->pos++] = ',';
    t->pos = json_texte(t->buf, t->pos, t->taille - 4, ligne);
}

static void envoyer_journal(int fd)
{
    tampon_t t = { .taille = JOURNAL_LIGNES * (JOURNAL_LONGUEUR + 8) + 32 };
    t.buf = malloc(t.taille);
    if (!t.buf) return;
    t.pos = sprintf(t.buf, "{\"journal\":[");
    journal_parcourir(ajouter_ligne, &t);
    strcpy(t.buf + t.pos, "]}");
    envoyer_a(fd, t.buf);
    free(t.buf);
}

#define MAX_FICHIERS_LISTE 100
static void ajouter_fichier(const char *nom, uint32_t taille, time_t date, void *ctx)
{
    tampon_t *t = ctx;
    if (t->pos + SD_NOM_MAX * 2 + 80 > t->taille) return;           /* liste tronquee */
    if (t->buf[t->pos - 1] != '[') t->buf[t->pos++] = ',';
    t->pos += sprintf(t->buf + t->pos, "{\"nom\":");
    t->pos = json_texte(t->buf, t->pos, t->taille - 4, nom);
    char d[20] = "";
    struct tm tm;
    if (date > 0 && localtime_r(&date, &tm)) strftime(d, sizeof d, "%Y-%m-%d %H:%M", &tm);
    t->pos += sprintf(t->buf + t->pos, ",\"taille\":%lu,\"date\":\"%s\"}", (unsigned long)taille, d);
}

static void envoyer_fichiers(int fd)
{
    tampon_t t = { .taille = MAX_FICHIERS_LISTE * (SD_NOM_MAX * 2 + 80) + 48 };
    t.buf = malloc(t.taille);
    if (!t.buf) return;
    t.pos = sprintf(t.buf, "{\"carte\":true,\"fichiers\":[");
    if (machine_fichiers(ajouter_fichier, &t) < 0) strcpy(t.buf, "{\"carte\":false,\"fichiers\":[]}");
    else strcpy(t.buf + t.pos, "]}");
    envoyer_a(fd, t.buf);
    free(t.buf);
}

/* ---------- /ws : commandes des pages ----------
 * Pas de reponse directe : le changement d'etat est diffuse a toutes les pages par l'abonnement.
 * Pour ajouter une commande : une branche "else if" ici, et la fonction dans etat_machine. */
static void executer(int fd, const char *texte)
{
    cJSON *c = cJSON_Parse(texte);
    const char *cmd = cJSON_GetStringValue(cJSON_GetObjectItem(c, "cmd"));
    if (!cmd) {
        ESP_LOGW(TAG, "message ignore : %.60s", texte);
    } else if (!strcmp(cmd, "jog")) {
        const char *axe = cJSON_GetStringValue(cJSON_GetObjectItem(c, "axe"));
        cJSON *pas = cJSON_GetObjectItem(c, "pas");
        if (axe && cJSON_IsNumber(pas)) machine_jog(axe[0], (float)pas->valuedouble);
    } else if (!strcmp(cmd, "origine")) {
        machine_origine();
    } else if (!strcmp(cmd, "stop")) {
        machine_stop();
    } else if (!strcmp(cmd, "ventilo")) {
        machine_ventilo(cJSON_IsTrue(cJSON_GetObjectItem(c, "on")));
    } else if (!strcmp(cmd, "eclairage")) {
        cJSON *p = cJSON_GetObjectItem(c, "pct");
        if (cJSON_IsNumber(p)) machine_eclairage((float)p->valuedouble);
    } else if (!strcmp(cmd, "camera")) {
        machine_camera(cJSON_IsTrue(cJSON_GetObjectItem(c, "on")));
    } else if (!strcmp(cmd, "acquitter")) {
        machine_acquitter();
    } else if (!strcmp(cmd, "fichiers")) {
        envoyer_fichiers(fd);
    } else if (!strcmp(cmd, "presence")) {
        machine_presence();
    } else if (!strcmp(cmd, "wifi")) {
        const char *s = cJSON_GetStringValue(cJSON_GetObjectItem(c, "ssid"));
        const char *m = cJSON_GetStringValue(cJSON_GetObjectItem(c, "mdp"));
        if (machine_wifi(s ? s : "", m ? m : "") != ESP_OK) ESP_LOGW(TAG, "reseau refuse : nom ou mot de passe invalide");
    } else {
        ESP_LOGW(TAG, "commande inconnue : %.32s", cmd);
    }
    cJSON_Delete(c);
}

static esp_err_t ws_machine(httpd_req_t *req)
{
    int fd = httpd_req_to_sockfd(req);
    if (req->method == HTTP_GET) {                  /* nouvelle page : etat + journal */
        char *json = malloc(WEB_TAILLE_ETAT);
        if (json) { serveur_web_json_etat(json, WEB_TAILLE_ETAT); envoyer_a(fd, json); free(json); }
        envoyer_journal(fd);
        machine_presence();
        return ESP_OK;
    }
    httpd_ws_frame_t f = { 0 };
    esp_err_t r = httpd_ws_recv_frame(req, &f, 0);
    if (r != ESP_OK || f.len == 0) return r;
    if (f.len > WEB_MAX_COMMANDE) return ESP_FAIL;
    char texte[WEB_MAX_COMMANDE + 1];
    f.payload = (uint8_t *)texte;
    r = httpd_ws_recv_frame(req, &f, f.len);
    if (r != ESP_OK) return r;
    texte[f.len] = 0;
    if (f.type == HTTPD_WS_TYPE_TEXT) executer(fd, texte);
    return ESP_OK;
}

static void tache_etat(void *arg)
{
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(WEB_PERIODE_ETAT_MS));
        diffuser_etat();
    }
}

esp_err_t serveur_web_init(void)
{
    if (serveur) return ESP_ERR_INVALID_STATE;
    envoi = xSemaphoreCreateRecursiveMutex();
    if (!envoi) return ESP_ERR_NO_MEM;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.lru_purge_enable = true;
    config.max_uri_handlers = 12;
    config.stack_size = 6144;
    esp_err_t err = httpd_start(&serveur, &config);
    if (err != ESP_OK) return err;

    for (size_t i = 0; i < sizeof PAGES / sizeof PAGES[0]; i++) {
        httpd_uri_t u = { .uri = PAGES[i].uri, .method = HTTP_GET, .handler = page_get, .user_ctx = (void *)&PAGES[i] };
        httpd_register_uri_handler(serveur, &u);
    }
    httpd_uri_t camip = { .uri = "/camip", .method = HTTP_GET, .handler = camip_get };
    httpd_uri_t ws = { .uri = "/ws", .method = HTTP_GET, .handler = ws_machine, .is_websocket = true };
    httpd_register_uri_handler(serveur, &camip);
    httpd_register_uri_handler(serveur, &ws);

    journal_abonner(sur_log);
    etat_machine_abonner(diffuser_etat);
    xTaskCreate(tache_etat, "etat_web", 4096, NULL, 3, NULL);
    ESP_LOGI(TAG, "pages pretes : /, /fichiers, /journal, /config");
    return ESP_OK;
}
