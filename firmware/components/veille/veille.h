/* veille.h - interface du module veille (cahier des charges V0.6, 2.3.1)
 * Application : coupure des drivers, de la camera et de l'eclairage apres inactivite (F13)
 *
 * Role (sobriete energetique, 6.5) : compter le temps sans activite et couper ce qui consomme,
 * en deux paliers :
 *   1. apres VEILLE_MOTEURS_S : drivers moteurs coupes (le plus gros gain : ils consomment a l'arret) ;
 *   2. apres VEILLE_DELAI_S   : veille complete : camera et eclairage coupes, Wi-Fi en modem-sleep.
 * Toute activite (commande de la page, mouvement) remet le compteur a zero et reveille la machine.
 * Le module ne decide pas de l'etat de la machine : il previent etat_machine, qui passe en "Veille".
 *
 * Utilisation :
 *     veille_init();
 *     veille_activite();          // a chaque commande, et regulierement pendant un travail
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

/* ========================================================================================
 * REGLAGES [A REGLER : equilibre confort / consommation, mesures du tableau 6.5]
 * ======================================================================================== */
#define VEILLE_MOTEURS_S    60      /* drivers coupes apres 1 min sans activite */
#define VEILLE_DELAI_S      600     /* veille complete apres 10 min */

/* ========================================================================================
 * INTERFACE
 * ======================================================================================== */
typedef enum {
    VEILLE_ACTIF = 0,       /* tout est disponible */
    VEILLE_MOTEURS_COUPES,  /* drivers coupes, le reste disponible */
    VEILLE_COMPLETE,        /* camera, eclairage coupes ; Wi-Fi econome */
} veille_niveau_t;

/* Fonction appelee a chaque changement de palier (depuis la tache veille) */
typedef void (*veille_cb_t)(veille_niveau_t niveau, void *ctx);

esp_err_t veille_init(void);
void veille_activite(void);             /* remet le compteur a zero ; reveille si besoin */
veille_niveau_t veille_niveau(void);
esp_err_t veille_abonner(veille_cb_t cb, void *ctx);    /* une seule fonction */

/* Calcul (expose pour le test) : palier correspondant a une duree d'inactivite */
veille_niveau_t veille_palier(uint32_t inactif_s);
