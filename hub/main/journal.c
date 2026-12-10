#include "journal.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_timer.h"

/* Module journal : voir journal.h pour le role et l'usage. */

/* Tampon circulaire : les lignes sont rangees dans un tableau fixe (24 Ko, pas d'allocation).
 *  - premiere = case de la ligne la plus ancienne ;
 *  - nombre   = nombre de lignes presentes (au plus JOURNAL_LIGNES).
 * Quand le tableau est plein, la nouvelle ligne ecrase la plus ancienne et "premiere" avance. */
static char lignes[JOURNAL_LIGNES][JOURNAL_LONGUEUR];
static int premiere = 0, nombre = 0;
static SemaphoreHandle_t verrou;            /* plusieurs taches ecrivent dans le journal */
static journal_abonne_t abonne = NULL;      /* le serveur web, qui envoie chaque ligne aux pages */

void journal_init(void)
{
    verrou = xSemaphoreCreateMutex();
}

void journal_abonner(journal_abonne_t a) { abonne = a; }

/* Heure reelle si elle a ete recue par le reseau (SNTP), sinon temps depuis le demarrage */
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

/* Etapes : 1. mise en forme du message (comme printf) ; 2. ajout de l'heure et du module ;
 * 3. copie sur la console ; 4. rangement dans le tampon ; 5. envoi a l'abonne. */
void journal_ecrire(const char *module, const char *format, ...)
{
    char heure[16], texte[JOURNAL_LONGUEUR], ligne[JOURNAL_LONGUEUR];
    va_list args;
    va_start(args, format);
    vsnprintf(texte, sizeof texte, format, args);
    va_end(args);
    horodater(heure, sizeof heure);
    /* Ligne coupee a JOURNAL_LONGUEUR si le message est trop long (voulu) */
    int n = snprintf(ligne, sizeof ligne, "%s [%s] ", heure, module);
    if (n > 0 && n < (int)sizeof ligne) strlcpy(ligne + n, texte, sizeof ligne - n);
    ESP_LOGI(module, "%s", texte);

    xSemaphoreTake(verrou, portMAX_DELAY);
    int i = (premiere + nombre) % JOURNAL_LIGNES;      /* case qui suit la ligne la plus recente */
    if (nombre < JOURNAL_LIGNES) nombre++;
    else premiere = (premiere + 1) % JOURNAL_LIGNES;   /* plein : on ecrase la plus ancienne */
    strcpy(lignes[i], ligne);
    xSemaphoreGive(verrou);

    if (abonne) abonne(ligne);                         /* hors verrou : l'abonne peut ecrire a son tour */
}

void journal_parcourir(void (*fn)(const char *ligne, void *ctx), void *ctx)
{
    xSemaphoreTake(verrou, portMAX_DELAY);
    for (int k = 0; k < nombre; k++) fn(lignes[(premiere + k) % JOURNAL_LIGNES], ctx);
    xSemaphoreGive(verrou);
}
