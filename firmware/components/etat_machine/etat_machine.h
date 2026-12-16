/* etat_machine.h - interface du module etat_machine (cahier des charges V0.6, 2.3.1)
 * Application : etat de fonctionnement unique (3.1), regles de passage d'un etat a l'autre,
 *               interface "controleur machine" (machine_jog(), machine_get_state()...) (F22)
 *
 * Role : c'est le chef d'orchestre, et le SEUL module auquel la page parle (regle 2 du 2.3.1).
 *   - Il recoit les evenements des pilotes (fins de course, flamme, securite, camera, veille, Wi-Fi)
 *     dans une file, et les traite dans sa tache (regle 3).
 *   - Il en deduit l'etat unique de la machine et agit : coupe le laser et arrete les moteurs sur
 *     alarme, choisit le motif du buzzer et l'etat des LEDs.
 *   - Il execute les commandes de la page en verifiant d'abord que l'etat le permet.
 *
 * Ordre de priorite des etats : Incendie > Securite > Defaut > Veille > Mouvement > Pret.
 * (Gravure : prevu dans l'etat de la machine, en attente du module d'execution des fichiers.)
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "carte_sd.h"

/* ========================================================================================
 * REGLAGES
 * ======================================================================================== */
#define MACHINE_JOG_MAX_MM      50.0f   /* deplacement manuel maximal par appui */
#define MACHINE_JOG_V_XY        30.0f   /* vitesse des deplacements manuels X/Y (mm/s) */
#define MACHINE_JOG_V_Z         3.0f    /* vitesse des deplacements manuels Z (mm/s) */
#define MACHINE_ORIGINE_V_XY    15.0f   /* vitesse d'approche de la prise d'origine (mm/s) */
#define MACHINE_ORIGINE_V_Z     2.0f
#define MACHINE_DEGAGEMENT_MM   3.0f    /* recul apres contact du fin de course */
#define MACHINE_ORIGINE_Z       0       /* 1 : prise d'origine aussi sur Z (si le fin de course Z est cable
                                         * ET que la tete ne peut pas toucher la piece) */
#define MACHINE_PERIODE_MS      100     /* rafraichissement de l'etat (position pendant un mouvement) */
#define MACHINE_MAX_ABONNES     4

/* ========================================================================================
 * ETATS (tableau du 3.1). L'ordre doit correspondre aux tableaux NOMS et LIBELLES du .c.
 * ======================================================================================== */
typedef enum {
    ETAT_DEMARRAGE,     /* initialisation des modules */
    ETAT_PRET,          /* au repos, capot ferme */
    ETAT_MOUVEMENT,     /* deplacement manuel ou prise d'origine en cours */
    ETAT_GRAVURE,       /* travail en cours */
    ETAT_SECURITE,      /* capot ouvert : laser bloque par le materiel, mouvements refuses */
    ETAT_INCENDIE,      /* flamme detectee : memorise jusqu'a l'acquittement, flamme eteinte */
    ETAT_DEFAUT,        /* diagnostic incoherent */
    ETAT_VEILLE,        /* mode econome */
} etat_t;

/* Photo de l'etat de la machine, copiee par machine_get_state() */
typedef struct {
    etat_t etat;
    float pos[3];               /* position X, Y, Z en mm */
    bool origine_faite;         /* positions fiables (prise d'origine faite) */
    bool fdc[3];                /* fins de course : true = appuye */
    float ventilo;              /* ventilateur, % */
    float eclairage;            /* eclairage, % */
    float laser;                /* puissance laser demandee, % */
    float flamme[2];            /* intensite IR des 2 capteurs, % */
    bool capot_ferme;           /* capot ferme : le materiel laisse passer le PWM laser */
    bool alim_12v;              /* 12 V present (laser et moteurs alimentes) */
    uint8_t defauts;            /* SECU_DEFAUT_... */
    bool camera_allumee;
    char camera_ip[16];         /* "" tant que la camera n'a pas donne son adresse */
    char alerte[12];            /* alerte affichee sur la page : "incendie", "securite", "defaut" ou "" */
    bool carte_sd;
} machine_etat_t;

/* ========================================================================================
 * INTERFACE
 * ======================================================================================== */
/* A appeler apres l'initialisation de tous les pilotes. */
esp_err_t etat_machine_init(void);

/* Fonction appelee a chaque changement (depuis la tache etat_machine) ; jusqu'a MACHINE_MAX_ABONNES. */
esp_err_t etat_machine_abonner(void (*abonne)(void));

void machine_get_state(machine_etat_t *e);
const char *machine_nom_etat(etat_t etat);      /* "pret", "incendie"... (messages JSON) */

/* Commandes. Chaque refus est ecrit au journal et renvoie ESP_ERR_INVALID_STATE (ou _ARG). */
esp_err_t machine_jog(char axe, float pas);     /* axe 'X', 'Y', 'Z' ; pas en mm (+/-) */
esp_err_t machine_origine(void);                /* prise d'origine X, Y (et Z si MACHINE_ORIGINE_Z) */
void machine_stop(void);                        /* arret des moteurs */
esp_err_t machine_ventilo(bool allume);
esp_err_t machine_eclairage(float pourcent);
esp_err_t machine_camera(bool allumee);
esp_err_t machine_wifi(const char *ssid, const char *mdp);     /* enregistre un nouveau reseau */
void machine_acquitter(void);                   /* efface l'alerte ; incendie : refuse tant que la flamme est vue */
void machine_presence(void);                    /* une page est ouverte : retarde la veille */

/* Liste des fichiers de la carte SD (page fichiers). Renvoie le nombre, -1 si pas de carte. */
int machine_fichiers(carte_sd_fichier_cb_t cb, void *ctx);
