/*
 * ============================================================================
 *  Module wifi  (cahier des charges V0.6 : F8, F21)
 * ============================================================================
 *  Role : relier le hub au Wi-Fi de la maison et donner son etat aux autres modules.
 *
 *  - Connexion en client (mode STA) au reseau choisi dans menuconfig
 *    ("Hub - Wi-Fi de la maison" : nom, mot de passe ; stockes dans sdkconfig, hors Git).
 *  - Si le reseau disparait : nouvel essai toutes les 5 s, sans fin.
 *  - Nom sur le reseau (mDNS) : la page est accessible sur http://<CONFIG_HUB_HOSTNAME>.local/
 *  - Mise a l'heure par Internet (SNTP) a la premiere connexion, pour horodater le journal.
 *
 *  Pourquoi le hub n'est PAS aussi point d'acces : une seule radio partagee entre deux reseaux
 *  provoquait des coupures du flux video (mesure de decembre 2026, cahier des charges §2.1).
 */
#pragma once
#include <stdbool.h>

/* Vrai si un nom de reseau a ete saisi dans menuconfig (CONFIG_HUB_HOME_WIFI_SSID non vide) */
#define WIFI_CONFIGURE   (sizeof(CONFIG_HUB_HOME_WIFI_SSID) > 1)

/* Demarre le Wi-Fi et le mDNS. Ne bloque pas : la connexion se fait en arriere-plan. */
void wifi_init(void);

/* Vrai quand le hub a une adresse IP sur le reseau de la maison. */
bool wifi_connecte(void);

/* Force du signal en dBm (ex. -58 ; au-dela de -75, le debit chute). 0 si deconnecte. */
int wifi_rssi(void);

/* Nom du reseau configure. */
const char *wifi_ssid(void);
