/*
 * ============================================================================
 *  Module serveur_web  (cahier des charges V0.6 : §3.1 pages, §5 messages)
 * ============================================================================
 *  Role : servir l'interface web et faire le lien entre les pages et la machine.
 *
 *  Adresses servies :
 *    /            page principale (video, croix directionnelle, ventilateur, etats)
 *    /fichiers    page fichiers
 *    /journal     page journal
 *    /style.css   style commun          (fichiers de main/pages/, integres au firmware)
 *    /commun.js   script commun
 *    /camip       adresse de la camera, en JSON : {"ip":"192.168.0.24"}
 *    /ws          WebSocket de la machine (messages JSON ci-dessous)
 *
 *  Messages page -> hub :
 *    {"cmd":"jog","axe":"X","pas":-10}     deplacer un axe
 *    {"cmd":"ventilo","on":true}           allumer / eteindre le ventilateur
 *    {"cmd":"acquitter"}                   acquitter l'alerte affichee
 *    {"cmd":"fichiers"}                    demander la liste des fichiers
 *
 *  Messages hub -> page :
 *    etat complet, a chaque changement et toutes les 3 s :
 *      {"etat":"pret","wifi":{"connecte":true,"rssi":-58,"ssid":"..."},"fdc":{"x":true,...},
 *       "ventilo":false,"pos":{"x":0.0,...},"alerte":""}
 *    {"log":"12:04:31 [moteurs] ..."}      nouvelle ligne du journal
 *    {"journal":["...", ...]}              200 dernieres lignes, a la connexion de la page
 *    {"carte":false,"fichiers":[...]}      reponse a "fichiers"
 *
 *  Dependances (regle 1 du §2.3.1) : etat_machine, journal, wifi, camera. Jamais les pilotes.
 *  Pour ajouter une commande : une branche dans executer() (serveur_web.c) + une fonction dans etat_machine.
 *  Pour ajouter une page : le fichier dans main/pages/, une ligne dans CMakeLists.txt (EMBED_TXTFILES),
 *  et une ligne FICHIER() + une ligne dans PAGES[] de serveur_web.c.
 */
#pragma once

/* Demarre le serveur HTTP et s'abonne au journal et a etat_machine. A appeler en dernier. */
void serveur_web_init(void);
