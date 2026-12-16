/* camera.h - interface du module camera (cahier des charges V0.6, 2.3.1)
 * Pilote : alimentation de l'ESP32-CAM, UART (identifiants Wi-Fi, adresse IP) (F9, F10)
 *
 * Role : allumer et eteindre l'ESP32-CAM (MOSFET "high-side" sur son 5 V : 0 mA eteinte, F10),
 * et dialoguer avec elle par l'UART (2.1) : on lui donne le nom et le mot de passe du Wi-Fi,
 * elle renvoie son adresse IP. La video ne passe JAMAIS par ici : la page la prend directement
 * chez la camera.
 *
 * Protocole sur l'UART (lignes de texte terminees par "\n", 115 200 bauds) :
 *   camera -> carte : "PRETE"                (demarree, attend les identifiants)
 *                     "IP 192.168.0.24"      (connectee au Wi-Fi, flux disponible)
 *                     "ERREUR <texte>"       (ex. "ERREUR wifi")
 *   carte -> camera : "WIFI <ssid>\t<mot de passe>"
 * [A FAIRE cote camera : le firmware de l'ESP32-CAM (dossier main/) doit implementer ce protocole]
 *
 * Utilisation :
 *     camera_init();                                  // eteinte
 *     camera_allumer("MaBox", "motdepasse");
 *     ... evenement CAMERA_EVT_IP -> camera_ip() donne l'adresse
 *     camera_eteindre();
 */
#pragma once

#include <stdbool.h>
#include "esp_err.h"
#include "driver/gpio.h"
#include "driver/uart.h"

/* ========================================================================================
 * BROCHAGE - schema electrique du 2026-12-15
 * ======================================================================================== */
#define CAM_ALIM_GPIO       GPIO_NUM_36     /* CMD_ESP_CAM -> AO3400 (U14) qui commande le P-MOS TSM2307 (Q3)
                                             * sur le 5 V de la camera ; pull-down R28 : eteinte au demarrage */
#define CAM_ALIM_ACTIF      1               /* niveau qui ALLUME la camera */
/* [A VERIFIER sur le connecteur U12] Lecture retenue : TX_ESP32_CAM = TX de la carte vers la camera.
 * Si c'est l'inverse (TX de la camera), echanger simplement les deux numeros ci-dessous. */
#define CAM_TX_GPIO         GPIO_NUM_35     /* TX_ESP32_CAM : vers RX de l'ESP32-CAM (R23, 1 kOhm, U12 broche 2) */
#define CAM_RX_GPIO         GPIO_NUM_48     /* RX_ESP32_CAM : depuis TX de l'ESP32-CAM (R24, 1 kOhm, U12 broche 3) */

/* ========================================================================================
 * REGLAGES
 * ======================================================================================== */
#define CAM_UART            UART_NUM_2
#define CAM_BAUDS           115200
#define CAM_DELAI_MS        20000           /* sans adresse IP au bout de 20 s : echec */
#define CAM_RELANCE_MS      1000            /* renvoi des identifiants tant que l'IP n'est pas recue */
#define CAM_LIGNE_MAX       128

/* ========================================================================================
 * INTERFACE
 * ======================================================================================== */
typedef enum {
    CAMERA_EVT_ETEINTE = 0,     /* camera coupee */
    CAMERA_EVT_DEMARRAGE,       /* alimentee, en attente de son adresse */
    CAMERA_EVT_IP,              /* adresse recue : flux disponible */
    CAMERA_EVT_ECHEC,           /* pas d'adresse dans le delai, ou erreur signalee */
} camera_evt_t;

/* Fonction appelee a chaque evenement (depuis la tache camera : courte, non bloquante) */
typedef void (*camera_cb_t)(camera_evt_t evt, void *ctx);

esp_err_t camera_init(void);                                /* camera eteinte */
esp_err_t camera_allumer(const char *ssid, const char *mdp);
void camera_eteindre(void);
bool camera_allumee(void);
const char *camera_ip(void);                                /* "" tant qu'inconnue */
esp_err_t camera_abonner(camera_cb_t cb, void *ctx);        /* une seule fonction */

/* ========================================================================================
 * PROTOCOLE (expose pour le test unitaire)
 * ======================================================================================== */
typedef enum { CAM_MSG_INCONNU, CAM_MSG_PRETE, CAM_MSG_IP, CAM_MSG_ERREUR } camera_msg_t;

/* Analyse une ligne recue. Pour CAM_MSG_IP, l'adresse est copiee dans ip (16 octets). */
camera_msg_t camera_analyser(const char *ligne, char ip[16]);
