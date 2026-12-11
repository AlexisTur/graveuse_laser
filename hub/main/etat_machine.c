#include "etat_machine.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include "journal.h"

/* Module etat_machine : voir etat_machine.h. ATTENTION : version SIMULEE (pas de materiel sur le hub). */

/* Courses de la Prusa i3 Pro B en mm [a verifier sur la machine] : la position simulee reste dans [0, COURSE] */
static const float COURSE[3] = { 200, 200, 150 };

/* Textes des etats, dans l'ordre de l'enum etat_t :
 *  - NOMS     : envoyes a la page dans les messages JSON (la page les traduit, voir ETATS dans commun.js) ;
 *  - LIBELLES : ecrits dans le journal. */
static const char *NOMS[] = { "demarrage", "pret", "mouvement", "gravure", "securite", "incendie", "defaut", "veille" };
static const char *LIBELLES[] = { "demarrage", "pret", "en mouvement", "en gravure", "securite declenchee",
                                  "INCENDIE", "defaut", "veille" };

static machine_etat_t m;                    /* l'etat de la machine : n'y toucher que sous le verrou */
static SemaphoreHandle_t verrou;            /* la page (tache HTTP) et la minuterie modifient m en parallele */
static void (*abonne)(void) = NULL;         /* le serveur web, qui renvoie l'etat aux pages */
static esp_timer_handle_t fin_mouvement;    /* simule la duree d'un deplacement */

/* Regle du module : on modifie m sous le verrou, on RELACHE le verrou, puis on previent l'abonne.
 * (L'abonne relit l'etat avec machine_get_state(), qui prend le verrou : le garder bloquerait tout.) */

const char *machine_nom_etat(etat_t e) { return NOMS[e]; }
void etat_machine_abonner(void (*a)(void)) { abonne = a; }
static void prevenir(void) { if (abonne) abonne(); }

void machine_get_state(machine_etat_t *e)
{
    xSemaphoreTake(verrou, portMAX_DELAY);
    *e = m;
    xSemaphoreGive(verrou);
}

/* Change d'etat et l'ecrit au journal. A appeler sous le verrou. */
static void changer(etat_t e)
{
    if (m.etat == e) return;
    m.etat = e;
    journal_ecrire("etat_machine", "etat : %s", LIBELLES[e]);
}

/* Simulation : un deplacement dure 300 ms, puis la machine revient au repos */
static void mouvement_fini(void *arg)
{
    xSemaphoreTake(verrou, portMAX_DELAY);
    if (m.etat == ETAT_MOUVEMENT) changer(ETAT_PRET);
    xSemaphoreGive(verrou);
    prevenir();
}

/* Simulation d'un deplacement : on verifie l'etat, on calcule la nouvelle position (bornee par les
 * courses), la fin de course est "appuyee" a 0, et la machine reste En mouvement 300 ms.
 * Sur la carte S3 : remplacer le calcul par un appel au module moteurs, et lire fins_course. */
esp_err_t machine_jog(char axe, float pas)
{
    int a = axe == 'X' ? 0 : axe == 'Y' ? 1 : axe == 'Z' ? 2 : -1;     /* indice dans pos[] et fdc[] */
    if (a < 0 || pas == 0 || pas > 50 || pas < -50) return ESP_ERR_INVALID_ARG;

    xSemaphoreTake(verrou, portMAX_DELAY);
    if (m.etat != ETAT_PRET && m.etat != ETAT_MOUVEMENT) {
        xSemaphoreGive(verrou);
        journal_ecrire("etat_machine", "deplacement %c%+g refuse : machine %s", axe, pas, LIBELLES[m.etat]);
        return ESP_ERR_INVALID_STATE;
    }
    float avant = m.pos[a], apres = avant + pas;
    if (apres < 0) apres = 0;                       /* butee simulee : fin de course a 0 */
    if (apres > COURSE[a]) apres = COURSE[a];
    if (apres == avant) {
        xSemaphoreGive(verrou);
        journal_ecrire("moteurs", "%c deja en butee (%.1f mm)", axe, avant);
        return ESP_ERR_INVALID_STATE;
    }
    m.pos[a] = apres;
    m.fdc[a] = apres == 0;
    changer(ETAT_MOUVEMENT);
    xSemaphoreGive(verrou);

    journal_ecrire("moteurs", "%c%+g mm -> %c = %.1f mm%s", axe, pas, axe, apres, apres == 0 ? " (fin de course)" : "");
    esp_timer_stop(fin_mouvement);                  /* plusieurs appuis rapides : on repart pour 300 ms */
    esp_timer_start_once(fin_mouvement, 300000);
    prevenir();
    return ESP_OK;
}

/* Sur la carte S3 : appeler le module ventilateur (sortie AUX1). Rien n'est ecrit si l'etat ne change pas. */
void machine_ventilo(bool allume)
{
    xSemaphoreTake(verrou, portMAX_DELAY);
    bool change = m.ventilo != allume;
    m.ventilo = allume;
    xSemaphoreGive(verrou);
    if (!change) return;
    journal_ecrire("ventilateur", allume ? "allume" : "eteint");
    prevenir();
}

/* L'acquittement efface seulement l'alerte de la page. L'etat Incendie / Securite reste
 * jusqu'au rearmement physique (sur la carte S3 : lu par le module securite). */
void machine_acquitter(void)
{
    xSemaphoreTake(verrou, portMAX_DELAY);
    bool alerte = m.alerte_incendie;
    m.alerte_incendie = false;
    xSemaphoreGive(verrou);
    if (!alerte) return;
    journal_ecrire("etat_machine", "alerte acquittee depuis la page (la chaine de securite reste a rearmer physiquement)");
    prevenir();
}

void etat_machine_init(void)
{
    verrou = xSemaphoreCreateMutex();
    /* Simulation : la machine demarre a l'origine (0, 0, 0), donc les 3 fins de course appuyees */
    m = (machine_etat_t){ .etat = ETAT_DEMARRAGE, .fdc = { true, true, true } };
    const esp_timer_create_args_t t = { .callback = mouvement_fini, .name = "mouvement" };
    esp_timer_create(&t, &fin_mouvement);
    journal_ecrire("etat_machine", "SIMULATION : pas de moteurs ni de capteurs sur le hub");
    xSemaphoreTake(verrou, portMAX_DELAY);
    changer(ETAT_PRET);
    xSemaphoreGive(verrou);
}
