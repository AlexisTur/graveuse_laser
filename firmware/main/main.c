/* main.c - initialise les modules dans l'ordre et lance les taches. Aucune logique ici.
 * (cahier des charges V0.6, 2.3.1 : la logique est dans etat_machine, le materiel dans les pilotes)
 *
 * Ordre d'initialisation :
 *   1. journal en premier : il capte les messages de tous les modules suivants ;
 *   2. verification du brochage (config_carte.h) ;
 *   3. sorties de puissance a l'etat sur AVANT tout le reste : laser a 0 avant le Wi-Fi (4.5) ;
 *   4. autres pilotes ; un pilote en echec est signale mais n'empeche pas le demarrage ;
 *   5. reseau, puis etat_machine (qui s'abonne aux pilotes), veille, et serveur web en dernier. */
#include <stdio.h>
#include "config_carte.h"
#include "buzzer.h"
#include "etat_machine.h"
#include "esp_log.h"
#include "journal.h"
#include "nvs_flash.h"
#include "serveur_web.h"
#include "veille.h"
#include "wifi.h"

static const char *TAG = "main";

/* Verifie que chaque broche n'est utilisee qu'une fois et qu'aucune n'est interdite */
static bool verifier_brochage(void)
{
    bool ok = true;
    for (size_t i = 0; i < NB_BROCHES; i++) {
        if (broche_interdite(BROCHES[i].gpio)) {
            ESP_LOGE(TAG, "%s sur GPIO%d : broche reservee (flash, BOOT ou console)", BROCHES[i].signal, BROCHES[i].gpio);
            ok = false;
        }
        for (size_t j = i + 1; j < NB_BROCHES; j++) {
            if (BROCHES[i].gpio == BROCHES[j].gpio) {
                ESP_LOGE(TAG, "GPIO%d utilise deux fois : %s et %s", BROCHES[i].gpio, BROCHES[i].signal, BROCHES[j].signal);
                ok = false;
            }
        }
    }
    return ok;
}

/* Initialise un module ; en cas d'echec : message au journal, le demarrage continue */
static void demarrer(const char *nom, esp_err_t err)
{
    if (err != ESP_OK) ESP_LOGE(TAG, "%s : echec d'initialisation (%s)", nom, esp_err_to_name(err));
}
#define DEMARRER(f) demarrer(#f, f())

void app_main(void)
{
    /* Sorties de puissance a l'arret avant toute autre chose */
    DEMARRER(laser_init);

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        err = nvs_flash_init();
    }
    demarrer("nvs", err);
    DEMARRER(journal_init);
    ESP_LOGI(TAG, "graveuse laser : demarrage");
    if (!verifier_brochage()) ESP_LOGE(TAG, "brochage incoherent : corriger les #define des modules");

    /* Pilotes */
    DEMARRER(ventilateur_init);
    DEMARRER(eclairage_init);
    DEMARRER(leds_etat_init);
    DEMARRER(moteurs_init);
    DEMARRER(buzzer_init);
    DEMARRER(fins_course_init);
    DEMARRER(flamme_init);
    DEMARRER(securite_init);
    err = carte_sd_init();
    if (err == ESP_ERR_NOT_FOUND) ESP_LOGW(TAG, "pas de carte SD : journal en memoire seulement");
    else demarrer("carte_sd_init", err);
    DEMARRER(camera_init);

    /* Reseau et application */
    DEMARRER(wifi_init);
    DEMARRER(veille_init);
    DEMARRER(etat_machine_init);
    DEMARRER(serveur_web_init);
    buzzer_jouer(BUZZER_BIP);
    ESP_LOGI(TAG, "pret");
}
