/* journal.c - code du module journal (F26)
 *
 * Chemin d'une ligne :
 *   ESP_LOGI("moteurs", ...)  ->  crochet() (accroche a la console : affiche ET copie dans la file)
 *     -> tache du journal : filtre, horodate, range dans le tampon circulaire,
 *        previent les abonnes (page web), ajoute la ligne sur la carte SD.
 * La tache fait le travail lent : le module qui ecrit n'attend jamais (si la file est pleine, la
 * ligne est perdue pour le journal mais reste affichee sur la console). */
#include "journal.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "carte_sd.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define CONSOLE_MAX 160                         /* ligne de console copiee */

static char lignes[JOURNAL_LIGNES][JOURNAL_LONGUEUR];   /* tampon circulaire */
static int premiere = 0, nombre = 0;
static SemaphoreHandle_t verrou = NULL;
static QueueHandle_t file = NULL;
static journal_abonne_t abonnes[JOURNAL_MAX_ABONNES];
static int nb_abonnes = 0;
static vprintf_like_t console = NULL;           /* sortie console d'origine */
static const char *MODULES[] = { JOURNAL_MODULES };

/* ---------- Mise en forme ---------- */
static bool module_connu(const char *tag, size_t n)
{
    for (size_t i = 0; i < sizeof MODULES / sizeof MODULES[0]; i++)
        if (strlen(MODULES[i]) == n && !strncmp(MODULES[i], tag, n)) return true;
    return false;
}

bool journal_filtrer(const char *l, char *sortie, size_t taille)
{
    if (l[0] == '\033') { const char *m = strchr(l, 'm'); if (!m) return false; l = m + 1; }   /* couleur */
    char niveau = l[0];
    if (niveau != 'I' && niveau != 'W' && niveau != 'E') return false;
    const char *p = strstr(l, ") ");                    /* apres "I (1234)" */
    if (!p) return false;
    const char *tag = p + 2;
    const char *fin = strchr(tag, ':');
    if (!fin || fin[1] != ' ' || fin == tag) return false;   /* "wifi:..." sans espace : message interne d'ESP-IDF */
    size_t n = fin - tag;
    if (niveau == 'I' && !module_connu(tag, n)) return false;
    const char *msg = fin + 2;
    size_t lm = strcspn(msg, "\r\n\033");                 /* sans fin de ligne ni code couleur */
    int k = snprintf(sortie, taille, "%s[%.*s] %.*s", niveau == 'I' ? "" : niveau == 'W' ? "ATTENTION " : "ERREUR ",
                     (int)n, tag, (int)lm, msg);
    return k > 0;
}

static void horodater(char *buf, size_t taille)
{
    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    if (tm.tm_year + 1900 >= 2024) {
        strftime(buf, taille, "%H:%M:%S", &tm);
    } else {
        int s = (int)(esp_timer_get_time() / 1000000);
        snprintf(buf, taille, "+%02d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    }
}

/* ---------- Accroche a la console ---------- */
static int crochet(const char *format, va_list args)
{
    if (file && !xPortInIsrContext()) {
        char l[CONSOLE_MAX];
        va_list copie;
        va_copy(copie, args);
        vsnprintf(l, sizeof l, format, copie);
        va_end(copie);
        xQueueSend(file, l, 0);                         /* jamais d'attente */
    }
    return console ? console(format, args) : vprintf(format, args);
}

/* ---------- Tache ---------- */
static void tache(void *arg)
{
    char brut[CONSOLE_MAX], texte[JOURNAL_LONGUEUR], heure[16], ligne[JOURNAL_LONGUEUR];
    while (1) {
        xQueueReceive(file, brut, portMAX_DELAY);
        if (!journal_filtrer(brut, texte, sizeof texte)) continue;
        horodater(heure, sizeof heure);
        int n = snprintf(ligne, sizeof ligne, "%s ", heure);
        if (n > 0 && n < (int)sizeof ligne) strlcpy(ligne + n, texte, sizeof ligne - n);

        xSemaphoreTake(verrou, portMAX_DELAY);
        int i = (premiere + nombre) % JOURNAL_LIGNES;
        if (nombre < JOURNAL_LIGNES) nombre++;
        else premiere = (premiere + 1) % JOURNAL_LIGNES;
        strcpy(lignes[i], ligne);
        xSemaphoreGive(verrou);

        for (int k = 0; k < nb_abonnes; k++) abonnes[k](ligne);
        if (JOURNAL_FICHIER_SD[0] && carte_sd_presente()) carte_sd_ajouter(JOURNAL_FICHIER_SD, ligne);
    }
}

/* ---------- Interface ---------- */
esp_err_t journal_init(void)
{
    if (file) return ESP_ERR_INVALID_STATE;
    verrou = xSemaphoreCreateMutex();
    file = xQueueCreate(JOURNAL_FILE, CONSOLE_MAX);
    if (!verrou || !file) return ESP_ERR_NO_MEM;
    if (xTaskCreate(tache, "journal", 4096, NULL, 2, NULL) != pdPASS) return ESP_ERR_NO_MEM;
    console = esp_log_set_vprintf(crochet);
    return ESP_OK;
}

void journal_ecrire(const char *module, const char *format, ...)
{
    char texte[JOURNAL_LONGUEUR];
    va_list args;
    va_start(args, format);
    vsnprintf(texte, sizeof texte, format, args);
    va_end(args);
    ESP_LOGI(module, "%s", texte);                      /* passe par crochet() */
}

esp_err_t journal_abonner(journal_abonne_t a)
{
    if (!a) return ESP_ERR_INVALID_ARG;
    if (nb_abonnes >= JOURNAL_MAX_ABONNES) return ESP_ERR_NO_MEM;
    abonnes[nb_abonnes++] = a;
    return ESP_OK;
}

void journal_parcourir(void (*fn)(const char *ligne, void *ctx), void *ctx)
{
    if (!verrou) return;
    xSemaphoreTake(verrou, portMAX_DELAY);
    for (int k = 0; k < nombre; k++) fn(lignes[(premiere + k) % JOURNAL_LIGNES], ctx);
    xSemaphoreGive(verrou);
}
