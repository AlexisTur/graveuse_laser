#include "serveur_web.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_http_server.h"
#include "cJSON.h"
#include "journal.h"
#include "etat_machine.h"
#include "wifi.h"
#include "camera.h"

/* Module serveur_web : voir serveur_web.h pour les adresses servies et les messages JSON. */

#define PERIODE_ETAT_MS   3000      /* etat renvoye regulierement, pour suivre la force du signal Wi-Fi */
#define MAX_COMMANDE      256       /* taille max d'une commande recue : au-dela, la page est deconnectee */

static httpd_handle_t serveur = NULL;
/* Verrou des envois : plusieurs taches envoient (serveur HTTP, journal, minuterie de etat_machine,
 * tache_etat) et deux trames ne doivent pas s'entremeler sur une meme socket.
 * Verrou "recursif" : une meme tache peut le reprendre (ex. un envoi qui ecrit au journal, qui envoie a son tour). */
static SemaphoreHandle_t envoi;

/* ---------- Fichiers integres au firmware ----------
 * Les fichiers de main/pages/ sont copies dans le firmware a la compilation (EMBED_TXTFILES dans
 * CMakeLists.txt). L'editeur de liens cree pour chacun deux symboles _binary_<nom>_start et _end ;
 * FICHIER(principale_html) les declare sous les noms principale_html_debut et principale_html_fin.
 * EMBED_TXTFILES ajoute un 0 final : on l'enleve a l'envoi (fin - debut - 1). */
#define FICHIER(nom) \
    extern const char nom##_debut[] asm("_binary_" #nom "_start"); \
    extern const char nom##_fin[]   asm("_binary_" #nom "_end");
FICHIER(principale_html) FICHIER(fichiers_html) FICHIER(journal_html) FICHIER(style_css) FICHIER(commun_js)

/* Table des fichiers servis : adresse, type MIME, contenu. Une seule fonction (page_get) les sert tous. */
typedef struct { const char *uri, *type, *debut, *fin; } page_t;
static const page_t PAGES[] = {
    { "/",          "text/html; charset=utf-8",              principale_html_debut, principale_html_fin },
    { "/fichiers",  "text/html; charset=utf-8",              fichiers_html_debut,   fichiers_html_fin },
    { "/journal",   "text/html; charset=utf-8",              journal_html_debut,    journal_html_fin },
    { "/style.css", "text/css; charset=utf-8",               style_css_debut,       style_css_fin },
    { "/commun.js", "application/javascript; charset=utf-8", commun_js_debut,       commun_js_fin },
};

static esp_err_t page_get(httpd_req_t *req)
{
    const page_t *p = req->user_ctx;
    httpd_resp_set_type(req, p->type);
    return httpd_resp_send(req, p->debut, p->fin - p->debut - 1);   /* sans le 0 final */
}

/* GET /camip -> {"ip":"192.168.0.24"} ; "no-store" : la page doit toujours avoir l'adresse a jour */
static esp_err_t camip_get(httpd_req_t *req)
{
    char json[40];
    snprintf(json, sizeof json, "{\"ip\":\"%s\"}", camera_ip());
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, json, HTTPD_RESP_USE_STRLEN);
}

/* ---------- Construction des messages JSON ----------
 * Les messages envoyes sont ecrits "a la main" avec snprintf (plus leger que cJSON) ;
 * cJSON ne sert qu'a decoder les commandes recues. */
/* Ajoute "texte" entre guillemets, caracteres speciaux echappes ; renvoie la nouvelle position */
static size_t json_texte(char *buf, size_t pos, size_t taille, const char *texte)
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

/* Message d'etat complet (format dans serveur_web.h). Renvoie sa longueur. */
static int json_etat(char *buf, size_t taille)
{
    machine_etat_t m;
    machine_get_state(&m);
    size_t n = snprintf(buf, taille, "{\"etat\":\"%s\",\"wifi\":{\"connecte\":%s,\"rssi\":%d,\"ssid\":",
                        machine_nom_etat(m.etat), wifi_connecte() ? "true" : "false", wifi_rssi());
    n = json_texte(buf, n, taille, wifi_ssid());
    n += snprintf(buf + n, taille - n,
                  "},\"fdc\":{\"x\":%s,\"y\":%s,\"z\":%s},\"ventilo\":%s,"
                  "\"pos\":{\"x\":%.1f,\"y\":%.1f,\"z\":%.1f},\"alerte\":\"%s\"}",
                  m.fdc[0] ? "true" : "false", m.fdc[1] ? "true" : "false", m.fdc[2] ? "true" : "false",
                  m.ventilo ? "true" : "false", m.pos[0], m.pos[1], m.pos[2], m.alerte_incendie ? "incendie" : "");
    return n;
}

/* ---------- Envoi aux pages ---------- */
/* Envoie un texte JSON a une page (fd = socket de la page). "async" : utilisable depuis n'importe quelle tache. */
static void envoyer_a(int fd, const char *json)
{
    httpd_ws_frame_t f = { .type = HTTPD_WS_TYPE_TEXT, .payload = (uint8_t *)json, .len = strlen(json), .final = true };
    xSemaphoreTakeRecursive(envoi, portMAX_DELAY);
    httpd_ws_send_frame_async(serveur, fd, &f);
    xSemaphoreGiveRecursive(envoi);
}

/* Envoie un texte JSON a toutes les pages ouvertes : on parcourt les sockets du serveur et on ne garde
 * que celles passees en WebSocket (les simples telechargements de page ne recoivent rien). */
static void diffuser(const char *json)
{
    if (!serveur) return;
    int fds[CONFIG_LWIP_MAX_SOCKETS];
    size_t n = CONFIG_LWIP_MAX_SOCKETS;
    if (httpd_get_client_list(serveur, &n, fds) != ESP_OK) return;
    for (size_t i = 0; i < n; i++) {
        if (httpd_ws_get_fd_info(serveur, fds[i]) == HTTPD_WS_CLIENT_WEBSOCKET) envoyer_a(fds[i], json);
    }
}

static void diffuser_etat(void)
{
    char json[320];
    json_etat(json, sizeof json);
    diffuser(json);
}

/* Nouvelle ligne du journal -> {"log":"..."} a toutes les pages */
static void sur_log(const char *ligne)
{
    char json[JOURNAL_LONGUEUR * 2 + 16];
    size_t n = snprintf(json, sizeof json, "{\"log\":");
    n = json_texte(json, n, sizeof json - 2, ligne);
    strcpy(json + n, "}");
    diffuser(json);
}

/* Les 200 dernieres lignes, envoyees a une page qui vient de se connecter */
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

/* ---------- /ws : commandes des pages ----------
 * Decode une commande JSON et appelle la fonction correspondante de etat_machine.
 * Pas de reponse directe : le changement d'etat qui en resulte est diffuse a toutes les pages
 * (via l'abonnement), ce qui garde toutes les pages ouvertes a jour, pas seulement celle qui a clique.
 * Pour ajouter une commande : une branche "else if" ici. */
static void executer(int fd, const char *texte)
{
    cJSON *c = cJSON_Parse(texte);
    const char *cmd = cJSON_GetStringValue(cJSON_GetObjectItem(c, "cmd"));
    if (!cmd) {
        journal_ecrire("serveur_web", "message ignore : %.60s", texte);
    } else if (!strcmp(cmd, "jog")) {
        const char *axe = cJSON_GetStringValue(cJSON_GetObjectItem(c, "axe"));
        cJSON *pas = cJSON_GetObjectItem(c, "pas");
        if (axe && cJSON_IsNumber(pas)) machine_jog(axe[0], (float)pas->valuedouble);
    } else if (!strcmp(cmd, "ventilo")) {
        machine_ventilo(cJSON_IsTrue(cJSON_GetObjectItem(c, "on")));
    } else if (!strcmp(cmd, "acquitter")) {
        machine_acquitter();
    } else if (!strcmp(cmd, "fichiers")) {
        envoyer_a(fd, "{\"carte\":false,\"fichiers\":[]}");   /* pas de carte SD sur le hub */
    } else {
        journal_ecrire("serveur_web", "commande inconnue : %s", cmd);
    }
    cJSON_Delete(c);
}

/* Appelee par le serveur HTTP :
 *  - une fois a l'ouverture du WebSocket (method == HTTP_GET, la poignee de main est deja faite par
 *    ESP-IDF) : on envoie a cette page l'etat et l'historique du journal ;
 *  - puis a chaque message recu : lecture en deux temps (taille, puis contenu) et execution. */
static esp_err_t ws_machine(httpd_req_t *req)
{
    int fd = httpd_req_to_sockfd(req);
    if (req->method == HTTP_GET) {                 /* nouvelle page connectee : etat + journal */
        char json[320];
        json_etat(json, sizeof json);
        envoyer_a(fd, json);
        envoyer_journal(fd);
        return ESP_OK;
    }
    httpd_ws_frame_t f = { 0 };
    esp_err_t r = httpd_ws_recv_frame(req, &f, 0);
    if (r != ESP_OK || f.len == 0) return r;
    if (f.len > MAX_COMMANDE) return ESP_FAIL;
    char texte[MAX_COMMANDE + 1];
    f.payload = (uint8_t *)texte;
    r = httpd_ws_recv_frame(req, &f, f.len);
    if (r != ESP_OK) return r;
    texte[f.len] = 0;
    if (f.type == HTTPD_WS_TYPE_TEXT) executer(fd, texte);
    return ESP_OK;
}

/* Renvoie l'etat toutes les 3 s meme sans changement : la force du signal Wi-Fi evolue,
 * et une page qui aurait rate un message se remet a jour. */
static void tache_etat(void *arg)
{
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(PERIODE_ETAT_MS));
        diffuser_etat();
    }
}

void serveur_web_init(void)
{
    envoi = xSemaphoreCreateRecursiveMutex();
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.lru_purge_enable = true;                /* sockets toutes prises : ferme la plus ancienne */
    config.max_uri_handlers = 10;                  /* 7 adresses aujourd'hui (8 par defaut) : de la marge */
    config.stack_size = 6144;                      /* pile de la tache HTTP agrandie pour le decodage JSON */
    ESP_ERROR_CHECK(httpd_start(&serveur, &config));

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
    journal_ecrire("serveur_web", "pages pretes : /, /fichiers, /journal");
}
