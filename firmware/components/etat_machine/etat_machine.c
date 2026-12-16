/* etat_machine.c - code du module etat_machine (F22)
 *
 * Organisation :
 *   - les pilotes appellent des fonctions "sur_..." depuis leurs propres taches : elles ne font que
 *     poster un evenement dans une file (rapide, jamais bloquant) ;
 *   - la tache etat_machine lit la file, met a jour "m" (l'etat de la machine), recalcule l'etat
 *     unique et agit ; toutes les MACHINE_PERIODE_MS, elle rafraichit aussi les mesures ;
 *   - les commandes de la page arrivent depuis la tache du serveur web : elles verifient l'etat
 *     sous le verrou et appellent les pilotes.
 *   - la prise d'origine tourne dans sa propre tache (elle attend les fins de course).
 * Regle : on modifie "m" sous le verrou, on le RELACHE, puis on previent les abonnes (qui relisent
 * l'etat avec machine_get_state(), qui prend le verrou). */
#include "etat_machine.h"

#include <string.h>
#include "buzzer.h"
#include "camera.h"
#include "eclairage.h"
#include "esp_log.h"
#include "fins_course.h"
#include "flamme.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "journal.h"
#include "laser.h"
#include "leds_etat.h"
#include "moteurs.h"
#include "securite.h"
#include "veille.h"
#include "ventilateur.h"
#include "wifi.h"

static const char *TAG = "etat_machine";

static const char *NOMS[] = { "demarrage", "pret", "mouvement", "gravure", "securite", "incendie", "defaut", "veille" };
static const char *LIBELLES[] = { "demarrage", "pret", "en mouvement", "en gravure", "SECURITE DECLENCHEE",
                                  "INCENDIE", "DEFAUT", "veille" };
static const float COURSE[3] = { MOT_X_COURSE, MOT_Y_COURSE, MOT_Z_COURSE };

/* ---------- Evenements des pilotes ---------- */
typedef enum { EVT_FDC, EVT_FLAMME, EVT_SECU, EVT_CAMERA, EVT_VEILLE, EVT_WIFI } evt_type_t;
typedef struct {
    evt_type_t type;
    int entier;             /* axe, capteur, evenement camera, palier de veille */
    bool oui;               /* appuye, detectee, connecte */
    secu_etat_t secu;
} evt_t;

static QueueHandle_t file;
static SemaphoreHandle_t verrou;
static machine_etat_t m;
static void (*abonnes[MACHINE_MAX_ABONNES])(void);
static int nb_abonnes = 0;

/* Memoires internes (sous le verrou) */
static bool incendie_memorise = false;      /* reste vrai jusqu'a l'acquittement, flamme eteinte */
static bool en_origine = false;             /* prise d'origine en cours */
static bool veille_complete = false;
static EventGroupHandle_t groupe_origine;   /* bit n : fin de course de l'axe n appuye */

/* ---------- Outils ---------- */
const char *machine_nom_etat(etat_t e) { return (e >= 0 && e <= ETAT_VEILLE) ? NOMS[e] : "?"; }

esp_err_t etat_machine_abonner(void (*a)(void))
{
    if (!a) return ESP_ERR_INVALID_ARG;
    if (nb_abonnes >= MACHINE_MAX_ABONNES) return ESP_ERR_NO_MEM;
    abonnes[nb_abonnes++] = a;
    return ESP_OK;
}

static void prevenir(void) { for (int i = 0; i < nb_abonnes; i++) abonnes[i](); }

void machine_get_state(machine_etat_t *e)
{
    xSemaphoreTake(verrou, portMAX_DELAY);
    *e = m;
    xSemaphoreGive(verrou);
}

static int indice_axe(char axe) { return axe == 'X' ? 0 : axe == 'Y' ? 1 : axe == 'Z' ? 2 : -1; }

/* ---------- Calcul de l'etat unique (sous le verrou) ---------- */
static etat_t calculer_etat(void)
{
    if (incendie_memorise) return ETAT_INCENDIE;
    if (!m.capot_ferme) return ETAT_SECURITE;
    if (m.defauts) return ETAT_DEFAUT;
    if (en_origine || moteurs_occupe()) return ETAT_MOUVEMENT;
    if (veille_complete) return ETAT_VEILLE;
    return ETAT_PRET;
}

/* Actions a l'entree dans un etat (sous le verrou). Renvoie true si l'etat a change. */
static bool changer_etat(void)
{
    etat_t e = calculer_etat();
    if (e == m.etat) return false;
    etat_t avant = m.etat;
    m.etat = e;
    ESP_LOGI(TAG, "etat : %s", LIBELLES[e]);

    switch (e) {
    case ETAT_INCENDIE:
    case ETAT_SECURITE:
    case ETAT_DEFAUT:
        /* Commande laser a 0 et moteurs arretes (6.1). Capot ouvert : le materiel bloque deja le PWM.
         * Incendie : les capteurs ne sont pas dans la chaine materielle (schema du 2026-12-15) ; on
         * arrete aussi le battement du chien de garde, qui bloque le laser par le materiel en ~1 s. */
        laser_eteindre();
        m.laser = 0;
        moteurs_arreter();
        en_origine = false;
        if (e == ETAT_INCENDIE) {
            securite_bloquer_laser(true);
            strcpy(m.alerte, "incendie");
            buzzer_jouer(BUZZER_INCENDIE);
        } else if (e == ETAT_DEFAUT) {
            strcpy(m.alerte, "defaut");
            buzzer_jouer(BUZZER_DEFAUT);
        } else if (avant == ETAT_MOUVEMENT || avant == ETAT_GRAVURE) {
            strcpy(m.alerte, "securite");               /* capot ouvert en plein travail : alarme */
            buzzer_jouer(BUZZER_SECURITE);
        } else {
            buzzer_jouer(BUZZER_BIP);                   /* capot ouvert au repos : simple signal */
        }
        break;
    case ETAT_PRET:
        if (avant == ETAT_INCENDIE || avant == ETAT_SECURITE || avant == ETAT_DEFAUT) {
            buzzer_arreter();
            ESP_LOGI(TAG, "machine prete");
        }
        break;
    default:
        break;
    }
    if (avant == ETAT_INCENDIE && e != ETAT_INCENDIE) securite_bloquer_laser(false);

    /* LEDs : activite et defaut (la LED Wi-Fi est geree a part) */
    leds_etat_regler(LED_ACTIVITE, e == ETAT_MOUVEMENT || e == ETAT_GRAVURE ? LED_ALLUMEE
                                 : e == ETAT_VEILLE ? LED_ECLAT : LED_ETEINTE);
    leds_etat_regler(LED_DEFAUT, e == ETAT_INCENDIE ? LED_CLIGNOTE_RAPIDE : e == ETAT_SECURITE ? LED_CLIGNOTE_LENT
                               : e == ETAT_DEFAUT ? LED_ALLUMEE : LED_ETEINTE);
    return true;
}

static void led_wifi(void)
{
    leds_etat_regler(LED_WIFI, wifi_connecte() ? LED_ALLUMEE : wifi_point_acces() ? LED_CLIGNOTE_LENT : LED_CLIGNOTE_RAPIDE);
}

/* ---------- Rappels des pilotes : un evenement dans la file, rien d'autre ---------- */
static void poster(evt_t e) { xQueueSend(file, &e, 0); }
static void sur_fdc(fdc_axe_t axe, bool appuye, void *ctx) { poster((evt_t){ .type = EVT_FDC, .entier = axe, .oui = appuye }); }
static void sur_flamme(bool det, int capteur, void *ctx) { poster((evt_t){ .type = EVT_FLAMME, .entier = capteur, .oui = det }); }
static void sur_secu(secu_etat_t s, void *ctx) { poster((evt_t){ .type = EVT_SECU, .secu = s }); }
static void sur_camera(camera_evt_t ev, void *ctx) { poster((evt_t){ .type = EVT_CAMERA, .entier = ev }); }
static void sur_veille(veille_niveau_t n, void *ctx) { poster((evt_t){ .type = EVT_VEILLE, .entier = n }); }
static void sur_wifi(bool c, void *ctx) { poster((evt_t){ .type = EVT_WIFI, .oui = c }); }

/* Traitement d'un evenement (sous le verrou) */
static void traiter(const evt_t *e)
{
    switch (e->type) {
    case EVT_FDC:
        m.fdc[e->entier] = e->oui;
        if (e->oui && en_origine) {
            moteurs_arreter();                                  /* contact : la tache origine reprend */
            xEventGroupSetBits(groupe_origine, 1u << e->entier);
        } else if (e->oui && moteurs_occupe()) {
            moteurs_arreter();
            ESP_LOGW(TAG, "butee %s atteinte : mouvement arrete", fins_course_nom(e->entier));
        }
        break;
    case EVT_FLAMME:
        if (e->oui) incendie_memorise = true;                   /* efface par machine_acquitter() */
        break;
    case EVT_SECU:
        m.capot_ferme = e->secu.capot_ferme;
        m.alim_12v = e->secu.alim_laser;
        m.defauts = e->secu.defauts;
        break;
    case EVT_CAMERA:
        m.camera_allumee = camera_allumee();
        strlcpy(m.camera_ip, camera_ip(), sizeof m.camera_ip);
        break;
    case EVT_VEILLE:
        veille_complete = e->entier == VEILLE_COMPLETE;
        m.camera_allumee = camera_allumee();
        m.eclairage = eclairage_niveau();
        break;
    case EVT_WIFI:
        led_wifi();
        break;
    }
}

/* Mesures rafraichies periodiquement (sous le verrou) */
static void rafraichir(void)
{
    for (int a = 0; a < 3; a++) m.pos[a] = moteurs_position(a);
    for (int c = 0; c < 2; c++) m.flamme[c] = flamme_niveau(c);
    m.ventilo = ventilateur_vitesse_actuelle();
    m.laser = laser_puissance_actuelle();
    m.carte_sd = carte_sd_presente();
}

static void tache(void *arg)
{
    while (1) {
        evt_t e;
        bool change = false;
        if (xQueueReceive(file, &e, pdMS_TO_TICKS(MACHINE_PERIODE_MS)) == pdTRUE) {
            xSemaphoreTake(verrou, portMAX_DELAY);
            traiter(&e);
            while (xQueueReceive(file, &e, 0) == pdTRUE) traiter(&e);     /* vide la file */
            change = true;
            xSemaphoreGive(verrou);
        }
        xSemaphoreTake(verrou, portMAX_DELAY);
        bool bouge = m.etat == ETAT_MOUVEMENT;
        rafraichir();
        change |= changer_etat();
        xSemaphoreGive(verrou);
        if (change || bouge) prevenir();                /* position en direct pendant un mouvement */
        led_wifi();
    }
}

/* ---------- Prise d'origine ---------- */
/* Attend la fin du mouvement en cours ; renvoie false si un fin de course a ete touche (bit) */
static bool attendre_fin(EventBits_t bit)
{
    while (moteurs_occupe()) {
        if (xEventGroupGetBits(groupe_origine) & bit) return false;
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    return !(xEventGroupGetBits(groupe_origine) & bit);
}

/* false si la prise d'origine a ete annulee (stop, alarme) */
static bool origine_continue(void)
{
    xSemaphoreTake(verrou, portMAX_DELAY);
    bool c = en_origine;
    xSemaphoreGive(verrou);
    return c;
}

static bool origine_axe(int a)
{
    const float v = a == 2 ? MACHINE_ORIGINE_V_Z : MACHINE_ORIGINE_V_XY;
    float d[3] = { 0 };
    /* Deja sur le fin de course : on s'en degage d'abord */
    if (fins_course_appuye(a)) {
        d[a] = 2 * MACHINE_DEGAGEMENT_MM;
        moteurs_deplacer(d[0], d[1], d[2], v);
        while (moteurs_occupe()) vTaskDelay(pdMS_TO_TICKS(5));
        if (fins_course_appuye(a)) { ESP_LOGE(TAG, "origine %s : le fin de course reste appuye (cablage ?)", moteurs_nom(a)); return false; }
    }
    /* Approche vers la butee, sur toute la course + marge */
    xEventGroupClearBits(groupe_origine, 1u << a);
    d[a] = -(COURSE[a] + 10);
    moteurs_deplacer(d[0], d[1], d[2], v);
    bool touche = !attendre_fin(1u << a);
    while (moteurs_occupe()) vTaskDelay(pdMS_TO_TICKS(5));
    if (!origine_continue()) { ESP_LOGW(TAG, "prise d'origine annulee"); return false; }
    if (!touche) { ESP_LOGE(TAG, "origine %s : fin de course jamais atteint", moteurs_nom(a)); return false; }
    moteurs_definir_position(a, 0);
    /* Recul : la machine ne reste pas en appui sur le fin de course */
    d[a] = MACHINE_DEGAGEMENT_MM;
    moteurs_deplacer(d[0], d[1], d[2], v);
    while (moteurs_occupe()) vTaskDelay(pdMS_TO_TICKS(5));
    ESP_LOGI(TAG, "origine %s faite", moteurs_nom(a));
    return true;
}

static void tache_origine(void *arg)
{
    static const int ORDRE[] = { 2, 0, 1 };        /* Z d'abord (si active), puis X, puis Y */
    bool ok = true;
    for (int i = 0; i < 3 && ok; i++) {
        int a = ORDRE[i];
        if (a == 2 && !MACHINE_ORIGINE_Z) continue;
        ok = origine_continue() && origine_axe(a);
    }
    xSemaphoreTake(verrou, portMAX_DELAY);
    if (ok) m.origine_faite = true;
    en_origine = false;
    xSemaphoreGive(verrou);
    buzzer_jouer(ok ? BUZZER_BIP : BUZZER_REFUS);
    vTaskDelete(NULL);
}

/* ---------- Commandes de la page ---------- */
/* Verifie que la machine accepte un mouvement (sous le verrou) ; journalise le refus */
static bool mouvement_permis(const char *quoi)
{
    if (m.etat == ETAT_PRET || m.etat == ETAT_VEILLE || (m.etat == ETAT_MOUVEMENT && !en_origine)) return true;
    ESP_LOGW(TAG, "%s refuse : machine %s", quoi, LIBELLES[m.etat]);
    return false;
}

esp_err_t machine_jog(char axe, float pas)
{
    int a = indice_axe(axe);
    if (a < 0 || pas == 0 || pas > MACHINE_JOG_MAX_MM || pas < -MACHINE_JOG_MAX_MM) return ESP_ERR_INVALID_ARG;
    veille_activite();
    xSemaphoreTake(verrou, portMAX_DELAY);
    if (!mouvement_permis("deplacement")) { xSemaphoreGive(verrou); buzzer_jouer(BUZZER_REFUS); return ESP_ERR_INVALID_STATE; }
    if (pas < 0 && m.fdc[a]) {
        xSemaphoreGive(verrou);
        ESP_LOGW(TAG, "%c deja en butee", axe);
        buzzer_jouer(BUZZER_REFUS);
        return ESP_ERR_INVALID_STATE;
    }
    /* Origine faite : on reste dans la course. Sinon, seul le fin de course protege le cote 0. */
    if (m.origine_faite) {
        float cible = m.pos[a] + pas;
        if (cible < 0) pas = -m.pos[a];
        if (cible > COURSE[a]) pas = COURSE[a] - m.pos[a];
        if (pas > -0.01f && pas < 0.01f) {
            xSemaphoreGive(verrou);
            ESP_LOGW(TAG, "%c en limite de course", axe);
            return ESP_ERR_INVALID_STATE;
        }
    }
    float d[3] = { 0 };
    d[a] = pas;
    esp_err_t err = moteurs_deplacer(d[0], d[1], d[2], a == 2 ? MACHINE_JOG_V_Z : MACHINE_JOG_V_XY);
    if (err == ESP_OK) changer_etat();
    xSemaphoreGive(verrou);
    if (err == ESP_OK) { ESP_LOGI("moteurs", "%c%+g mm", axe, pas); prevenir(); }
    return err;
}

esp_err_t machine_origine(void)
{
    veille_activite();
    xSemaphoreTake(verrou, portMAX_DELAY);
    if (en_origine || !mouvement_permis("prise d'origine")) { xSemaphoreGive(verrou); return ESP_ERR_INVALID_STATE; }
    en_origine = true;
    m.origine_faite = false;
    changer_etat();
    xSemaphoreGive(verrou);
    ESP_LOGI(TAG, "prise d'origine...");
    if (xTaskCreate(tache_origine, "origine", 3072, NULL, 5, NULL) != pdPASS) {
        xSemaphoreTake(verrou, portMAX_DELAY);
        en_origine = false;
        xSemaphoreGive(verrou);
        return ESP_ERR_NO_MEM;
    }
    prevenir();
    return ESP_OK;
}

void machine_stop(void)
{
    xSemaphoreTake(verrou, portMAX_DELAY);
    en_origine = false;                     /* la tache origine s'arrete a sa prochaine verification */
    xSemaphoreGive(verrou);
    moteurs_arreter();
    laser_eteindre();
    ESP_LOGI(TAG, "arret demande depuis la page");
}

esp_err_t machine_ventilo(bool allume)
{
    veille_activite();
    esp_err_t err = ventilateur_allumer(allume);
    if (err == ESP_OK) ESP_LOGI("ventilateur", "%s", allume ? "allume" : "eteint");
    return err;
}

esp_err_t machine_eclairage(float pourcent)
{
    veille_activite();
    esp_err_t err = eclairage_regler(pourcent);
    if (err == ESP_OK) {
        xSemaphoreTake(verrou, portMAX_DELAY);
        m.eclairage = eclairage_niveau();
        xSemaphoreGive(verrou);
        prevenir();
    }
    return err;
}

esp_err_t machine_camera(bool allumee)
{
    veille_activite();
    if (!allumee) { camera_eteindre(); return ESP_OK; }
    if (!wifi_connecte()) {
        ESP_LOGW(TAG, "camera : pas de reseau Wi-Fi a lui donner");
        return ESP_ERR_INVALID_STATE;
    }
    return camera_allumer(wifi_ssid(), wifi_mdp());
}

esp_err_t machine_wifi(const char *ssid, const char *mdp)
{
    veille_activite();
    return wifi_enregistrer(ssid, mdp);
}

/* Incendie : la memorisation n'est effacee que si les capteurs ne voient plus de flamme.
 * La machine repasse alors en Pret (ou Securite si le capot est ouvert) et le battement reprend. */
void machine_acquitter(void)
{
    xSemaphoreTake(verrou, portMAX_DELAY);
    bool alerte = m.alerte[0];
    bool flamme = flamme_detectee();
    if (incendie_memorise && flamme) {
        xSemaphoreGive(verrou);
        ESP_LOGW(TAG, "acquittement refuse : flamme encore detectee");
        buzzer_jouer(BUZZER_REFUS);
        return;
    }
    incendie_memorise = false;
    m.alerte[0] = 0;
    changer_etat();
    xSemaphoreGive(verrou);
    if (!alerte) return;
    buzzer_arreter();
    ESP_LOGI(TAG, "alerte acquittee depuis la page");
    prevenir();
}

void machine_presence(void) { veille_activite(); }

int machine_fichiers(carte_sd_fichier_cb_t cb, void *ctx)
{
    if (!carte_sd_presente()) return -1;
    return carte_sd_lister(cb, ctx);
}

/* ---------- Initialisation ---------- */
esp_err_t etat_machine_init(void)
{
    if (file) return ESP_ERR_INVALID_STATE;
    verrou = xSemaphoreCreateMutex();
    file = xQueueCreate(16, sizeof(evt_t));
    groupe_origine = xEventGroupCreate();
    if (!verrou || !file || !groupe_origine) return ESP_ERR_NO_MEM;

    /* Etat de depart lu directement sur les pilotes */
    secu_etat_t s = securite_etat();
    memset(&m, 0, sizeof m);
    m.etat = ETAT_DEMARRAGE;
    m.capot_ferme = s.capot_ferme;
    m.alim_12v = s.alim_laser;
    m.defauts = s.defauts;
    for (int a = 0; a < 3; a++) m.fdc[a] = fins_course_appuye(a);
    incendie_memorise = flamme_detectee();

    fins_course_abonner(sur_fdc, NULL);
    flamme_abonner(sur_flamme, NULL);
    securite_abonner(sur_secu, NULL);
    camera_abonner(sur_camera, NULL);
    veille_abonner(sur_veille, NULL);
    wifi_abonner(sur_wifi, NULL);

    rafraichir();
    changer_etat();                                 /* Demarrage -> Pret, Securite ou Incendie */
    led_wifi();
    if (xTaskCreate(tache, "etat_machine", 4096, NULL, 5, NULL) != pdPASS) return ESP_ERR_NO_MEM;
    return ESP_OK;
}
