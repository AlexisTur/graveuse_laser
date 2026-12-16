/* test_leds_etat.c - test unitaire du module leds_etat (cahier des charges, 7)
 *  [leds_etat]           : motifs de clignotement, sans materiel ;
 *  [leds_etat][materiel] : chaque LED dans chaque mode (F6 : chaque etat visible). */
#include "unity.h"
#include "leds_etat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

TEST_CASE("motifs : eteinte, allumee, clignotements", "[leds_etat]")
{
    TEST_ASSERT_FALSE(leds_mode_allumee(LED_ETEINTE, 0));
    TEST_ASSERT_TRUE(leds_mode_allumee(LED_ALLUMEE, 12345));
    TEST_ASSERT_TRUE(leds_mode_allumee(LED_CLIGNOTE_LENT, 0));
    TEST_ASSERT_FALSE(leds_mode_allumee(LED_CLIGNOTE_LENT, LED_LENT_MS / 2));
    TEST_ASSERT_TRUE(leds_mode_allumee(LED_CLIGNOTE_RAPIDE, LED_RAPIDE_MS));
    TEST_ASSERT_TRUE(leds_mode_allumee(LED_ECLAT, 0));
    TEST_ASSERT_FALSE(leds_mode_allumee(LED_ECLAT, LED_ECLAT_MS));
}

TEST_CASE("motifs : duree allumee du clignotement lent = moitie de la periode", "[leds_etat]")
{
    int allumee = 0;
    for (uint32_t t = 0; t < LED_LENT_MS; t += 10) allumee += leds_mode_allumee(LED_CLIGNOTE_LENT, t);
    TEST_ASSERT_EQUAL_INT(LED_LENT_MS / 20, allumee);
}

TEST_CASE("materiel : chaque LED dans chaque mode", "[leds_etat][materiel]")
{
    esp_err_t err = leds_etat_init();
    TEST_ASSERT_TRUE(err == ESP_OK || err == ESP_ERR_INVALID_STATE);
    const char *noms[] = { "Wi-Fi", "activite", "defaut" };
    for (led_t l = 0; l < LED_NB; l++) {
        for (led_mode_t m = LED_ALLUMEE; m <= LED_ECLAT; m++) {
            printf("LED %s, mode %d\n", noms[l], m);
            leds_etat_regler(l, m);
            TEST_ASSERT_EQUAL(m, leds_etat_mode(l));
            vTaskDelay(pdMS_TO_TICKS(1500));
        }
        leds_etat_regler(l, LED_ETEINTE);
    }
}
