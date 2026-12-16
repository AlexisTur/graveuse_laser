/* moteurs.c - code du module moteurs
 * Pilote : pas STEP/DIR (GPIO directs), ENABLE, deplacements relatifs (F1, F2, F19)
 *
 * Comment les pas sont produits (deux etages) :
 *   1. la tache "moteurs" calcule a l'avance des blocs d'echantillons (un echantillon = niveaux des
 *      6 sorties STEP/DIR pendant 1/MOT_FREQ_ECH s) ;
 *   2. une minuterie materielle (GPTimer) interrompt MOT_FREQ_ECH fois par seconde et recopie
 *      l'echantillon suivant sur les broches. Quand un bloc est vide, elle reveille la tache.
 *   Pourquoi deux etages : le calcul utilise des nombres a virgule (float), interdits dans une
 *   interruption sur l'ESP32-S3 ; et l'interruption reste tres courte (quelques ecritures de registre).
 *
 *   Pour chaque echantillon, le generateur decide s'il faut une impulsion STEP :
 *   - "phase" accumule la vitesse (en pas par echantillon) ; quand elle depasse 1, on fait un pas
 *     sur l'axe dominant (celui qui a le plus de pas) ;
 *   - les autres axes suivent avec l'algorithme de Bresenham : ils font un pas quand leur part
 *     du trajet l'exige, ce qui donne une ligne droite ;
 *   - la vitesse monte de "accel" a chaque echantillon jusqu'a v_max, et redescend quand la
 *     distance restante egale la distance de freinage (v^2 / 2a) : profil trapezoidal.
 *   Une impulsion STEP dure un echantillon (25 us ; l'A4988 demande 1 us). v_max <= 1/3 laisse
 *   au moins 2 echantillons a 0 entre deux impulsions. */
#include "moteurs.h"

#include <math.h>
#include <string.h>
#include "driver/gptimer.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "soc/gpio_struct.h"

static const char *TAG = "moteurs";

static const float PAS_MM[MOT_NB_AXES] = { MOT_X_PAS_MM, MOT_Y_PAS_MM, MOT_Z_PAS_MM };
static const float VMAX[MOT_NB_AXES]   = { MOT_X_VMAX, MOT_Y_VMAX, MOT_Z_VMAX };
static const float ACCEL[MOT_NB_AXES]  = { MOT_X_ACCEL, MOT_Y_ACCEL, MOT_Z_ACCEL };
static const uint8_t BIT_STEP[MOT_NB_AXES] = { 1u << MOT_BIT_X_STEP, 1u << MOT_BIT_Y_STEP, 1u << MOT_BIT_Z_STEP };
static const uint8_t BIT_DIR[MOT_NB_AXES]  = { 1u << MOT_BIT_X_DIR, 1u << MOT_BIT_Y_DIR, 1u << MOT_BIT_Z_DIR };
/* Broche de chaque bit d'echantillon (meme ordre que MOT_BIT_...) */
static const gpio_num_t BROCHES[6] = { MOT_X_STEP_GPIO, MOT_X_DIR_GPIO, MOT_Y_STEP_GPIO,
                                       MOT_Y_DIR_GPIO, MOT_Z_STEP_GPIO, MOT_Z_DIR_GPIO };
static const bool INVERSE[MOT_NB_AXES] = { MOT_X_INVERSE, MOT_Y_INVERSE, MOT_Z_INVERSE };
static const char *NOMS[MOT_NB_AXES] = { "X", "Y", "Z" };

#define MASQUE_STEP (BIT_STEP[0] | BIT_STEP[1] | BIT_STEP[2])
#define MASQUE_DIR  (BIT_DIR[0] | BIT_DIR[1] | BIT_DIR[2])
#define ATTENTE_DIR 2               /* echantillons entre un changement de DIR et le premier pas */
#define V_MAX_ECH   (1.0f / 3)      /* une impulsion au plus tous les 3 echantillons */

static QueueHandle_t file = NULL;
static mot_gen_t gen;                               /* utilise uniquement par la tache moteurs */
static volatile int32_t position[MOT_NB_AXES];      /* en pas ; ecrite par la tache moteurs */
static volatile bool arret_demande = false;
static volatile bool en_cours = false;              /* un segment est en cours d'execution */
static volatile bool actifs = false;

/* ---------- Preparation d'un deplacement ---------- */
esp_err_t moteurs_preparer(const float d[MOT_NB_AXES], float vitesse, mot_segment_t *s)
{
    memset(s, 0, sizeof *s);
    float l2 = 0;
    int32_t total = 0;
    for (int i = 0; i < MOT_NB_AXES; i++) {
        s->pas[i] = (int32_t)lroundf(d[i] * PAS_MM[i]);
        int32_t n = s->pas[i] < 0 ? -s->pas[i] : s->pas[i];
        if (n > total) total = n;
        l2 += d[i] * d[i];
    }
    if (total == 0) return ESP_ERR_INVALID_ARG;
    float l = sqrtf(l2);

    /* Vitesse et acceleration sur le trajet, bornees pour qu'aucun axe ne depasse ses limites :
     * un axe parcourt |d_i| quand le trajet parcourt l, donc v_axe = v x |d_i| / l. */
    float v = vitesse > 0 ? vitesse : INFINITY, a = INFINITY;
    for (int i = 0; i < MOT_NB_AXES; i++) {
        if (s->pas[i] == 0) continue;
        float part = fabsf(d[i]) / l;
        if (VMAX[i] / part < v) v = VMAX[i] / part;
        if (ACCEL[i] / part < a) a = ACCEL[i] / part;
    }
    /* En pas de l'axe dominant, puis par echantillon */
    const float f = MOT_FREQ_ECH;
    float pas_par_mm = total / l;
    s->v_max = v * pas_par_mm / f;
    if (s->v_max > V_MAX_ECH) s->v_max = V_MAX_ECH;
    s->accel = a * pas_par_mm / (f * f);
    s->v_min = MOT_PAS_DEPART_HZ / f;
    if (s->v_min > s->v_max) s->v_min = s->v_max;
    return ESP_OK;
}

/* ---------- Generateur ---------- */
void moteurs_gen_charger(mot_gen_t *g, const mot_segment_t *s)
{
    g->s = *s;
    g->total = 0;
    uint8_t dir = 0;
    for (int i = 0; i < MOT_NB_AXES; i++) {
        g->n[i] = s->pas[i] < 0 ? -s->pas[i] : s->pas[i];
        if (g->n[i] > g->total) g->total = g->n[i];
        bool positif = s->pas[i] > 0;
        if (positif != INVERSE[i]) dir |= BIT_DIR[i];
    }
    /* DIR ne change que pour les axes qui bougent ; les autres gardent leur niveau */
    uint8_t bougent = 0;
    for (int i = 0; i < MOT_NB_AXES; i++) if (g->n[i]) bougent |= BIT_DIR[i];
    uint8_t nouveau = (g->dir & ~bougent) | (dir & bougent);
    g->attente = nouveau != g->dir ? ATTENTE_DIR : 0;     /* temps d'etablissement du sens (A4988 : 200 ns) */
    g->dir = nouveau;
    for (int i = 0; i < MOT_NB_AXES; i++) g->erreur[i] = g->total / 2;
    g->fait = 0;
    g->v = s->v_min;
    g->phase = 0;
    g->actif = true;
}

size_t moteurs_gen_remplir(mot_gen_t *g, uint8_t *ech, size_t n, volatile int32_t pos[MOT_NB_AXES])
{
    for (size_t k = 0; k < n; k++) {
        if (!g->actif) return k;
        ech[k] = (uint8_t)((ech[k] & ~(MASQUE_STEP | MASQUE_DIR)) | g->dir);
        if (g->attente > 0) { g->attente--; continue; }

        /* Rampe : freinage si la distance restante <= distance de freinage, sinon acceleration */
        int32_t reste = g->total - g->fait;
        if (g->v * g->v >= 2 * g->s.accel * reste) g->v -= g->s.accel;
        else g->v += g->s.accel;
        if (g->v > g->s.v_max) g->v = g->s.v_max;
        if (g->v < g->s.v_min) g->v = g->s.v_min;

        g->phase += g->v;
        if (g->phase < 1) continue;
        g->phase -= 1;
        for (int i = 0; i < MOT_NB_AXES; i++) {         /* Bresenham */
            g->erreur[i] += g->n[i];
            if (g->erreur[i] >= g->total) {
                g->erreur[i] -= g->total;
                ech[k] |= BIT_STEP[i];
                pos[i] += g->s.pas[i] > 0 ? 1 : -1;
            }
        }
        if (++g->fait >= g->total) {
            g->actif = false;
            return k + 1;
        }
    }
    return n;
}

/* Remplit un bloc d'echantillons : enchaine les segments de la file */
static void generateur(uint8_t *ech, size_t n)
{
    if (arret_demande) {
        gen.actif = false;
        xQueueReset(file);
        arret_demande = false;
    }
    size_t k = 0;
    while (k < n) {
        if (!gen.actif) {
            mot_segment_t s;
            if (xQueueReceive(file, &s, 0) != pdTRUE) {
                for (; k < n; k++)              /* au repos : pas d'impulsion, les bits DIR sont gardes */
                    ech[k] = (uint8_t)((ech[k] & ~(MASQUE_STEP | MASQUE_DIR)) | gen.dir);
                en_cours = false;
                return;
            }
            moteurs_gen_charger(&gen, &s);
            en_cours = true;
        }
        k += moteurs_gen_remplir(&gen, ech + k, n - k, position);
    }
}

/* ---------- Sortie sur les broches ----------
 * Tout ce que lit l'interruption est en RAM (DRAM_ATTR) et le code en IRAM : la minuterie continue
 * pendant les ecritures en memoire flash (NVS), sans trou dans les impulsions. */
static DRAM_ATTR uint8_t tampon[MOT_NB_BLOCS][MOT_ECH_PAR_BLOC];
static DRAM_ATTR uint32_t masque[6][2];         /* [bit][0 : registre des GPIO 0-31, 1 : GPIO 32-48] */
static DRAM_ATTR volatile int bloc_lu = 0, indice = 0;
static DRAM_ATTR uint8_t sortie = 0;                             /* echantillon actuellement sur les broches */
static TaskHandle_t tache_h = NULL;
static gptimer_handle_t minuterie = NULL;

static bool IRAM_ATTR tic(gptimer_handle_t t, const gptimer_alarm_event_data_t *e, void *ctx)
{
    uint8_t v = tampon[bloc_lu][indice];
    uint8_t change = v ^ sortie;
    if (change) {
        uint32_t haut0 = 0, haut1 = 0, bas0 = 0, bas1 = 0;
        for (int b = 0; b < 6; b++) {
            if (!(change & (1u << b))) continue;
            if (v & (1u << b)) { haut0 |= masque[b][0]; haut1 |= masque[b][1]; }
            else               { bas0 |= masque[b][0];  bas1 |= masque[b][1]; }
        }
        if (haut0) GPIO.out_w1ts = haut0;
        if (haut1) GPIO.out1_w1ts.val = haut1;
        if (bas0) GPIO.out_w1tc = bas0;
        if (bas1) GPIO.out1_w1tc.val = bas1;
        sortie = v;
    }
    BaseType_t reveil = pdFALSE;
    if (++indice >= MOT_ECH_PAR_BLOC) {
        indice = 0;
        uint32_t fini = bloc_lu;
        bloc_lu = (bloc_lu + 1) % MOT_NB_BLOCS;
        xTaskNotifyFromISR(tache_h, 1u << fini, eSetBits, &reveil);  /* bloc a recalculer */
    }
    return reveil == pdTRUE;
}

/* Recalcule les blocs liberes par l'interruption, dans l'ordre */
static void tache(void *arg)
{
    int prochain = 0;
    while (1) {
        uint32_t libres = 0;
        xTaskNotifyWait(0, UINT32_MAX, &libres, portMAX_DELAY);
        while (libres & (1u << prochain)) {
            libres &= ~(1u << prochain);
            generateur(tampon[prochain], MOT_ECH_PAR_BLOC);
            prochain = (prochain + 1) % MOT_NB_BLOCS;
        }
    }
}

/* ---------- Interface ---------- */
esp_err_t moteurs_init(void)
{
    if (file) return ESP_ERR_INVALID_STATE;
    gpio_set_level(MOT_EN_GPIO, !MOT_EN_ACTIF);             /* coupes avant le passage en sortie */
    uint64_t broches = 1ULL << MOT_EN_GPIO;
    for (int b = 0; b < 6; b++) {
        broches |= 1ULL << BROCHES[b];
        gpio_set_level(BROCHES[b], 0);
        masque[b][BROCHES[b] >= 32] = 1u << (BROCHES[b] & 31);
    }
    const gpio_config_t cfg = { .pin_bit_mask = broches, .mode = GPIO_MODE_OUTPUT };
    esp_err_t err = gpio_config(&cfg);
    if (err != ESP_OK) return err;
    file = xQueueCreate(MOT_FILE, sizeof(mot_segment_t));
    if (!file) return ESP_ERR_NO_MEM;
    memset(&gen, 0, sizeof gen);
    for (int b = 0; b < MOT_NB_BLOCS; b++) generateur(tampon[b], MOT_ECH_PAR_BLOC);

    if (xTaskCreatePinnedToCore(tache, "moteurs", 3072, NULL, MOT_TACHE_PRIO, &tache_h, MOT_TACHE_COEUR) != pdPASS)
        return ESP_ERR_NO_MEM;
    /* Minuterie a 1 MHz : MOT_FREQ_ECH doit diviser 1 000 000 (40 kHz -> alarme tous les 25 coups) */
    const gptimer_config_t tc = { .clk_src = GPTIMER_CLK_SRC_DEFAULT, .direction = GPTIMER_COUNT_UP,
                                  .resolution_hz = 1000000 };
    err = gptimer_new_timer(&tc, &minuterie);
    if (err != ESP_OK) return err;
    const gptimer_alarm_config_t ac = { .alarm_count = tc.resolution_hz / MOT_FREQ_ECH,
                                        .reload_count = 0, .flags.auto_reload_on_alarm = true };
    const gptimer_event_callbacks_t cb = { .on_alarm = tic };
    ESP_ERROR_CHECK(gptimer_set_alarm_action(minuterie, &ac));
    ESP_ERROR_CHECK(gptimer_register_event_callbacks(minuterie, &cb, NULL));
    ESP_ERROR_CHECK(gptimer_enable(minuterie));
    ESP_ERROR_CHECK(gptimer_start(minuterie));
    ESP_LOGI(TAG, "pret : EN GPIO%d (actif %s), STEP/DIR X %d/%d Y %d/%d Z %d/%d, %.0f/%.0f/%.0f pas/mm",
             MOT_EN_GPIO, MOT_EN_ACTIF ? "haut" : "bas", MOT_X_STEP_GPIO, MOT_X_DIR_GPIO, MOT_Y_STEP_GPIO,
             MOT_Y_DIR_GPIO, MOT_Z_STEP_GPIO, MOT_Z_DIR_GPIO, MOT_X_PAS_MM, MOT_Y_PAS_MM, MOT_Z_PAS_MM);
    return ESP_OK;
}

esp_err_t moteurs_deplacer(float dx, float dy, float dz, float vitesse)
{
    if (!file) return ESP_ERR_INVALID_STATE;
    const float d[MOT_NB_AXES] = { dx, dy, dz };
    mot_segment_t s;
    esp_err_t err = moteurs_preparer(d, vitesse, &s);
    if (err != ESP_OK) return err;
    if (!actifs) moteurs_activer(true);
    if (xQueueSend(file, &s, 0) != pdTRUE) return ESP_ERR_NO_MEM;
    en_cours = true;
    return ESP_OK;
}

void moteurs_arreter(void)
{
    if (!file) return;
    arret_demande = true;           /* traite au prochain bloc calcule : impulsions arretees en < 7,5 ms */
    xQueueReset(file);
}

bool moteurs_occupe(void)
{
    return file && (en_cours || arret_demande || uxQueueMessagesWaiting(file) > 0);
}

float moteurs_position(mot_axe_t axe)
{
    return (axe >= 0 && axe < MOT_NB_AXES) ? position[axe] / PAS_MM[axe] : 0;
}

void moteurs_definir_position(mot_axe_t axe, float mm)
{
    if (axe >= 0 && axe < MOT_NB_AXES) position[axe] = (int32_t)lroundf(mm * PAS_MM[axe]);
}

void moteurs_activer(bool actif)
{
    gpio_set_level(MOT_EN_GPIO, actif ? MOT_EN_ACTIF : !MOT_EN_ACTIF);
    if (actif != actifs) ESP_LOGI(TAG, "drivers %s", actif ? "actives" : "coupes");
    actifs = actif;
}

bool moteurs_actifs(void) { return actifs; }

const char *moteurs_nom(mot_axe_t axe) { return (axe >= 0 && axe < MOT_NB_AXES) ? NOMS[axe] : "?"; }
