/* test_tous.c - programme de test qui enchaine les tests unitaires de tous les modules
 * (cahier des charges, 7 : "chaque module a son test, lance depuis un programme de test")
 *
 * Compilation et lancement (depuis firmware/test) :
 *     idf.py set-target esp32s3          (une fois)
 *     idf.py build flash monitor
 * Un menu s'affiche dans le moniteur serie :
 *     Entree        liste des tests
 *     [moteurs]     tous les tests d'un module
 *     ![materiel]   tous les tests SANS materiel (carte nue, sans moteurs ni capteurs branches)
 *     *             tous les tests
 *     3             le test numero 3
 * Les tests marques [materiel] demandent la machine assemblee (ou le banc du module).
 */
#include "unity.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

void app_main(void)
{
    vTaskDelay(pdMS_TO_TICKS(500));         /* laisse le moniteur se connecter */
    printf("\n=== Graveuse laser : tests unitaires des modules ===\n");
    printf("Taper ![materiel] pour les tests sans materiel, * pour tout lancer.\n");
    unity_run_menu();
}
