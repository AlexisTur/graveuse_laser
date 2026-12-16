/* serveur_web.h - interface du module serveur_web (cahier des charges V0.6, 2.3.1)
 * Reseau : pages integrees, WebSocket /ws, adresse de la camera (F21, F22)
 *
 * Adresses servies (pages de pages/, integrees au firmware a la compilation) :
 *   /           page principale : video, deplacements, ventilateur, eclairage, fins de course
 *   /fichiers   fichiers de la carte SD
 *   /journal    journal en direct
 *   /config     choix du reseau Wi-Fi (surtout utile depuis le point d'acces "Graveuse-Setup")
 *   /camip      {"ip":"192.168.0.24"} : adresse de la camera ("" si eteinte)
 *   /ws         WebSocket : etat de la machine, journal, commandes
 *
 * Messages envoyes aux pages (JSON) :
 *   etat    {"etat":"pret","wifi":{"connecte":true,"rssi":-58,"ssid":"...","mode":"sta"},
 *            "fdc":{"x":true,...},"ventilo":false,"eclairage":0,"pos":{"x":0.0,...},"origine":false,
 *            "secu":{"capot":true,"alim":true,"defauts":0},"flamme":[2,1],
 *            "camera":{"allumee":true,"ip":"..."},"carte":true,"alerte":""}
 *   ligne   {"log":"12:04:31 [moteurs] X+10 mm"}
 *   journal {"journal":["...","..."]}             (a l'ouverture de la page)
 *   liste   {"carte":true,"fichiers":[{"nom":"logo.gcode","taille":12345,"date":"2026-12-11 10:42"}]}
 *
 * Commandes recues : {"cmd":"jog","axe":"X","pas":10} | origine | stop | {"cmd":"ventilo","on":true}
 *   | {"cmd":"eclairage","pct":100} | {"cmd":"camera","on":true} | acquitter | fichiers | presence
 *   | {"cmd":"wifi","ssid":"...","mdp":"..."}
 * Le serveur ne parle QU'A etat_machine (regle 2 du 2.3.1) pour agir sur la machine.
 */
#pragma once

#include <stddef.h>
#include "esp_err.h"

/* ========================================================================================
 * REGLAGES
 * ======================================================================================== */
#define WEB_PERIODE_ETAT_MS 3000    /* etat renvoye regulierement (signal Wi-Fi, page qui aurait rate un message) */
#define WEB_MAX_COMMANDE    256     /* taille max d'une commande recue */
#define WEB_TAILLE_ETAT     640     /* taille max du message d'etat */

/* ========================================================================================
 * INTERFACE
 * ======================================================================================== */
/* A appeler en dernier (apres etat_machine_init et wifi_init). */
esp_err_t serveur_web_init(void);

/* Ecrit "texte" entre guillemets, caracteres speciaux echappes, a la position pos de buf.
 * Renvoie la nouvelle position. Expose pour le test unitaire. */
size_t json_texte(char *buf, size_t pos, size_t taille, const char *texte);

/* Message d'etat complet dans buf ; renvoie sa longueur. Expose pour le test. */
int serveur_web_json_etat(char *buf, size_t taille);
