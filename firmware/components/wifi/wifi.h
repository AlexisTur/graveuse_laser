/* wifi.h - interface du module wifi (cahier des charges V0.6, 2.3.1)
 * Reseau : connexion client, point d'acces de configuration, mDNS, etat et signal (F8, F21)
 *
 * Role (cahier des charges 5, mode client DECIDE) :
 *   - rejoindre le reseau enregistre (memoire flash), ou a defaut celui de menuconfig ;
 *   - si aucun reseau n'est joint apres WIFI_DELAI_SECOURS_S : ouvrir en plus le point d'acces
 *     "Graveuse-Setup" (192.168.4.1) pour saisir un reseau depuis le telephone. La graveuse reste
 *     ainsi toujours pilotable. Les essais de connexion continuent en parallele ;
 *   - repondre au nom http://graveuse.local (mDNS) ;
 *   - recuperer l'heure par le reseau (SNTP) pour horodater le journal.
 *
 * Utilisation :
 *     wifi_init();                        // apres nvs_flash_init()
 *     if (wifi_connecte()) printf("%d dBm\n", wifi_rssi());
 *     wifi_enregistrer("MaBox", "motdepasse");
 */
#pragma once

#include <stdbool.h>
#include "esp_err.h"
#include "sdkconfig.h"

/* ========================================================================================
 * REGLAGES (identifiants par defaut : menuconfig > Graveuse - Wi-Fi)
 * ======================================================================================== */
#define WIFI_NOM_HOTE           CONFIG_GRAVEUSE_NOM_HOTE    /* http://graveuse.local */
#define WIFI_AP_SSID            "Graveuse-Setup"
#define WIFI_AP_MDP             CONFIG_GRAVEUSE_AP_MDP
#define WIFI_DELAI_SECOURS_S    20      /* sans reseau apres 20 s : point d'acces de configuration */
#define WIFI_NOUVEL_ESSAI_S     5       /* delai entre deux essais de connexion */
#define WIFI_FIN_AP_S           60      /* point d'acces garde 60 s apres la connexion (la page de config
                                         * peut afficher le resultat), puis ferme */
#define WIFI_FUSEAU             "CET-1CEST,M3.5.0,M10.5.0/3"   /* heure de Paris */

/* ========================================================================================
 * INTERFACE
 * ======================================================================================== */
typedef void (*wifi_cb_t)(bool connecte, void *ctx);

esp_err_t wifi_init(void);
bool wifi_connecte(void);
bool wifi_point_acces(void);            /* point d'acces de configuration ouvert */
int wifi_rssi(void);                    /* force du signal en dBm (0 si deconnecte) */
const char *wifi_ssid(void);            /* reseau vise */
const char *wifi_mdp(void);             /* son mot de passe (transmis a la camera par l'UART) */
void wifi_ip(char ip[16]);              /* adresse obtenue, "" sinon */

/* Enregistre un nouveau reseau en memoire flash et s'y connecte. */
esp_err_t wifi_enregistrer(const char *ssid, const char *mdp);

/* Mode econome (modem-sleep) : radio en sommeil entre deux balises de la box (6.5). */
void wifi_economie(bool econome);

esp_err_t wifi_abonner(wifi_cb_t cb, void *ctx);    /* une seule fonction */

/* Verification (exposee pour le test) : SSID de 1 a 32 caracteres, mot de passe vide ou de 8 a 63 */
bool wifi_identifiants_valides(const char *ssid, const char *mdp);
