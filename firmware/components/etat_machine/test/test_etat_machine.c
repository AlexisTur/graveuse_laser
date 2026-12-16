/* test_etat_machine.c - test unitaire du module etat_machine (cahier des charges, 7)
 *  [etat_machine] : noms des etats et refus des commandes mal formees, sans materiel.
 * Le comportement complet (alarmes, prise d'origine) se teste sur la machine assemblee :
 * scenarios des essais du 7 (ouvrir le capot pendant un mouvement, briquet devant un capteur...). */
#include "unity.h"
#include "etat_machine.h"

TEST_CASE("noms : un nom par etat, utilises par la page", "[etat_machine]")
{
    TEST_ASSERT_EQUAL_STRING("pret", machine_nom_etat(ETAT_PRET));
    TEST_ASSERT_EQUAL_STRING("incendie", machine_nom_etat(ETAT_INCENDIE));
    TEST_ASSERT_EQUAL_STRING("veille", machine_nom_etat(ETAT_VEILLE));
    TEST_ASSERT_EQUAL_STRING("?", machine_nom_etat((etat_t)99));
}

TEST_CASE("jog : axe ou pas incorrects refuses", "[etat_machine]")
{
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, machine_jog('W', 10));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, machine_jog('X', 0));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, machine_jog('X', MACHINE_JOG_MAX_MM + 1));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, machine_jog('Y', -MACHINE_JOG_MAX_MM - 1));
}
