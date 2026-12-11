#include "camera.h"
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_netif.h"
#include "mdns.h"
#include "wifi.h"
#include "journal.h"

#define RECHERCHE_MS   10000          /* recherche de la camera toutes les 10 s */

/* Module camera : voir camera.h pour le role et le principe de la video. */

static char adresse[16] = "";       /* derniere adresse connue, "" si introuvable ("255.255.255.255" + 0 = 16) */

const char *camera_ip(void) { return adresse; }

/* Tache de fond : toutes les 10 s, demande sur le reseau "qui est esp32-cam.local ?" (requete mDNS,
 * reponse attendue en 2 s au plus). Le journal n'est ecrit que si l'adresse change, pour ne pas
 * le remplir de lignes identiques. */
static void tache_recherche(void *arg)
{
    while (1) {
        if (wifi_connecte()) {
            esp_ip4_addr_t a = { 0 };
            char ip[16] = "";
            if (mdns_query_a(CONFIG_HUB_CAM_HOSTNAME, 2000, &a) == ESP_OK) snprintf(ip, sizeof ip, IPSTR, IP2STR(&a));
            if (strcmp(ip, adresse) != 0) {
                if (ip[0]) journal_ecrire("camera", "trouvee : %s.local = %s", CONFIG_HUB_CAM_HOSTNAME, ip);
                else       journal_ecrire("camera", "%s.local introuvable sur le reseau", CONFIG_HUB_CAM_HOSTNAME);
                strcpy(adresse, ip);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(RECHERCHE_MS));
    }
}

void camera_init(void)
{
    xTaskCreate(tache_recherche, "camera", 4096, NULL, 4, NULL);
}
