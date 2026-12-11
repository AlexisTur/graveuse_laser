/*
 * ESP32 "hub" - prototype de l'interface de la graveuse (cahier des charges V0.6)
 *
 * Un module par fonction (§2.3.1) :
 *  - journal      : lignes horodatees, page journal ;
 *  - wifi         : connexion a la box, mDNS (http://esp32-hub.local/), heure ;
 *  - camera       : recherche de l'ESP32-CAM, dont la page affiche directement le flux ;
 *  - etat_machine : etat de fonctionnement et commandes (SIMULE sur le hub, sans moteurs ni capteurs) ;
 *  - serveur_web  : pages principale / fichiers / journal et WebSocket de la machine.
 * main ne fait que les initialiser dans l'ordre.
 */
#include "esp_log.h"
#include "nvs_flash.h"
#include "journal.h"
#include "wifi.h"
#include "camera.h"
#include "etat_machine.h"
#include "serveur_web.h"

void app_main(void)
{
    esp_err_t r = nvs_flash_init();
    if (r == ESP_ERR_NVS_NO_FREE_PAGES || r == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }
    journal_init();                     /* en premier : les autres modules y ecrivent */
    journal_ecrire("main", "demarrage du hub");
    if (!WIFI_CONFIGURE) {
        ESP_LOGE("main", "Aucun Wi-Fi configure (menuconfig > \"Hub - Wi-Fi de la maison\")");
        return;
    }
    wifi_init();
    camera_init();
    etat_machine_init();
    serveur_web_init();
}
