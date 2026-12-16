/* test_securite.c - test unitaire du module securite (cahier des charges, 7)
 *  [securite]           : diagnostics, sans materiel ;
 *  [securite][materiel] : lecture du capot et du 12 V, arret du battement [manuel].
 * Les essais de la chaine elle-meme (PWM bloque capot ouvert, blocage ~1 s apres l'arret du
 * battement) sont des essais MATERIELS a l'oscilloscope (7), hors de ce programme. */
#include "unity.h"
#include "securite.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static uint8_t simuler(secu_etat_t e, uint32_t duree_ms)
{
    secu_memoire_t m = { 0 };
    uint8_t d = 0;
    for (uint32_t t = 0; t < duree_ms; t += SECU_LECTURE_MS) d = securite_diagnostiquer(&e, &m, SECU_LECTURE_MS);
    return d;
}

TEST_CASE("diagnostic : 12 V present = aucun defaut, capot ouvert ou ferme", "[securite]")
{
    secu_etat_t ferme = { .capot_ferme = true, .alim_laser = true };
    TEST_ASSERT_EQUAL_HEX8(0, simuler(ferme, 10000));
    secu_etat_t ouvert = { .capot_ferme = false, .alim_laser = true };
    TEST_ASSERT_EQUAL_HEX8(0, simuler(ouvert, 10000));
}

TEST_CASE("diagnostic : 12 V absent -> defaut apres le delai", "[securite]")
{
    secu_etat_t e = { .capot_ferme = true, .alim_laser = false };
    TEST_ASSERT_EQUAL_HEX8(0, simuler(e, SECU_DELAI_ALIM_MS - 2 * SECU_LECTURE_MS));   /* coupure breve */
    TEST_ASSERT_EQUAL_HEX8(SECU_DEFAUT_ALIM_12V, simuler(e, SECU_DELAI_ALIM_MS + SECU_LECTURE_MS));
}

TEST_CASE("reglages : battement a 500 Hz possible (demi-periode entiere en ms)", "[securite]")
{
    TEST_ASSERT_EQUAL(0, 1000 % (2 * SECU_BATTEMENT_HZ));
    TEST_ASSERT_TRUE(CONFIG_FREERTOS_HZ >= 1000);
}

TEST_CASE("materiel : capot, 12 V et arret du battement", "[securite][materiel][manuel]")
{
    esp_err_t err = securite_init();
    TEST_ASSERT_TRUE(err == ESP_OK || err == ESP_ERR_INVALID_STATE);
    printf("Ouvrir et fermer le capot, debrancher le 12 V...\n");
    for (int i = 0; i < 20; i++) {
        secu_etat_t e = securite_etat();
        printf("capot %d  12V %d  battement %d  defauts 0x%02x\n", e.capot_ferme, e.alim_laser, e.battement, e.defauts);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
    printf("Battement arrete 3 s : PWM_LASER doit rester a 0 apres ~1 s (oscilloscope)\n");
    securite_bloquer_laser(true);
    vTaskDelay(pdMS_TO_TICKS(3000));
    securite_bloquer_laser(false);
}
