/*
 * ============================================================================
 *  Module etat_machine  (cahier des charges V0.6 : §2.3.1, §3.1, F19, F20, F22)
 * ============================================================================
 *  Role : interface "controleur machine". C'est le SEUL module auquel la page web parle
 *  (regle 2 du §2.3.1) : un appui sur "X+10" devient machine_jog('X', 10), et c'est ce module
 *  qui decide si le mouvement est permis.
 *
 *  Il tient l'etat de fonctionnement unique de la machine (Pret, En mouvement, Incendie...)
 *  et previent un abonne (le serveur web) a chaque changement.
 *
 *  !! SIMULATION !!
 *  Le hub actuel (ESP32 classique) n'a ni moteurs, ni fins de course, ni capteur de flamme :
 *  les mouvements et les fins de course sont simules pour mettre au point l'interface.
 *  Sur la carte ESP32-S3, on garde CETTE interface (.h) et on remplace le corps des fonctions
 *  par des appels aux modules pilotes : moteurs, fins_course, ventilateur, flamme, securite.
 *  La page web et le serveur web n'auront alors rien a changer.
 */
#pragma once
#include <stdbool.h>
#include "esp_err.h"

/* Etats de fonctionnement (tableau du §3.1). Un seul a la fois.
 * L'ordre doit correspondre aux tableaux NOMS et LIBELLES de etat_machine.c. */
typedef enum {
    ETAT_DEMARRAGE,     /* initialisation des modules */
    ETAT_PRET,          /* au repos, chaine de securite rearmee */
    ETAT_MOUVEMENT,     /* deplacement manuel ou prise d'origine en cours */
    ETAT_GRAVURE,       /* travail en cours */
    ETAT_SECURITE,      /* capot, arret d'urgence, cle ou chien de garde : rearmement physique attendu */
    ETAT_INCENDIE,      /* flamme detectee */
    ETAT_DEFAUT,        /* diagnostic incoherent, carte SD absente... */
    ETAT_VEILLE,        /* mode econome */
} etat_t;

/* Photo de l'etat de la machine, copiee par machine_get_state() */
typedef struct {
    etat_t etat;
    float pos[3];           /* position X, Y, Z en mm (0 = fin de course) */
    bool fdc[3];            /* fins de course X, Y, Z : true = appuye */
    bool ventilo;           /* ventilateur d'extraction (sortie AUX1) */
    bool alerte_incendie;   /* alerte affichee sur la page jusqu'a acquittement */
} machine_etat_t;

/* Prepare le module et passe la machine a l'etat Pret. */
void etat_machine_init(void);

/* Enregistre la fonction appelee a chaque changement d'etat (une seule abonnee). */
void etat_machine_abonner(void (*abonne)(void));

/* Copie l'etat actuel dans *e (sans risque, meme si une autre tache le modifie). */
void machine_get_state(machine_etat_t *e);

/* Nom court de l'etat, utilise dans les messages JSON : "pret", "incendie"... */
const char *machine_nom_etat(etat_t etat);

/* Deplace un axe de "pas" mm (negatif = vers la fin de course).
 *  axe : 'X', 'Y' ou 'Z' ; pas : entre -50 et +50, non nul.
 *  Renvoie ESP_OK, ESP_ERR_INVALID_ARG (axe ou pas incorrect) ou ESP_ERR_INVALID_STATE
 *  (machine ni Prete ni En mouvement, ou axe deja en butee). Chaque refus est ecrit au journal. */
esp_err_t machine_jog(char axe, float pas);

/* Allume (true) ou eteint (false) le ventilateur d'extraction. */
void machine_ventilo(bool allume);

/* Acquitte l'alerte affichee sur la page. Ne rearme JAMAIS la chaine de securite :
 * le rearmement est uniquement physique (cahier des charges §6.1). */
void machine_acquitter(void);
