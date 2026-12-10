/*
 * ============================================================================
 *  Module camera  (cahier des charges V0.6 : F9)
 * ============================================================================
 *  Role : savoir ou se trouve l'ESP32-CAM sur le reseau.
 *
 *  Principe de la video (cahier des charges §2.1) : la video ne passe JAMAIS par le hub.
 *    1. Ce module cherche la camera par son nom mDNS (CONFIG_HUB_CAM_HOSTNAME, ex. esp32-cam.local)
 *       toutes les 10 s.
 *    2. La page demande l'adresse trouvee au hub (GET /camip).
 *    3. Le navigateur ouvre lui-meme un WebSocket vers la camera (ws://<adresse camera>/ws).
 *  Passer par /camip plutot que par "esp32-cam.local" directement dans la page : les navigateurs
 *  Android ne savent pas toujours resoudre les noms en .local.
 *
 *  Sur le PCB final, ce module commandera aussi l'alimentation de la camera (MOSFET)
 *  et la liaison UART avec elle.
 */
#pragma once

/* Lance la recherche periodique de la camera (tache de fond). */
void camera_init(void);

/* Adresse IP de la camera, ex. "192.168.0.24", ou "" si elle est introuvable. */
const char *camera_ip(void);
