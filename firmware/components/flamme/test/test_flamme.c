/* test_flamme.c - test unitaire du module flamme (cahier des charges, 7)
 *  [flamme]           : conversion et decision, sans materiel ;
 *  [flamme][materiel] : mesures reelles ; essai au briquet (doit detecter) [manuel]. */
#include "unity.h"
#include "flamme.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

TEST_CASE("pourcent : bornes et sens", "[flamme]")
{
    TEST_ASSERT_FLOAT_WITHIN(0.01f, FLAMME_AO_INVERSE ? 100 : 0, flamme_pourcent(0));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, FLAMME_AO_INVERSE ? 0 : 100, flamme_pourcent(4095));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, flamme_pourcent(4095), flamme_pourcent(9999));
}

TEST_CASE("decision : une braise breve n'est pas une flamme", "[flamme]")
{
    flamme_decision_t d = { 0 };
    for (int t = 0; t < FLAMME_DUREE_MS - FLAMME_PERIODE_MS; t += FLAMME_PERIODE_MS)
        TEST_ASSERT_FALSE(flamme_decider(&d, 90, FLAMME_PERIODE_MS));
    TEST_ASSERT_FALSE(flamme_decider(&d, 10, FLAMME_PERIODE_MS));    /* retombe : on repart de 0 */
    TEST_ASSERT_FALSE(d.detectee);
}

TEST_CASE("decision : intensite soutenue -> flamme, puis extinction", "[flamme]")
{
    flamme_decision_t d = { 0 };
    bool change = false;
    for (int t = 0; t < FLAMME_DUREE_MS && !change; t += FLAMME_PERIODE_MS)
        change = flamme_decider(&d, FLAMME_SEUIL_PCT + 5, FLAMME_PERIODE_MS);
    TEST_ASSERT_TRUE(change && d.detectee);
    change = false;
    for (int t = 0; t <= FLAMME_FIN_MS && !change; t += FLAMME_PERIODE_MS)
        change = flamme_decider(&d, 0, FLAMME_PERIODE_MS);
    TEST_ASSERT_TRUE(change);
    TEST_ASSERT_FALSE(d.detectee);
}

TEST_CASE("materiel : afficher les mesures 10 s (approcher un briquet)", "[flamme][materiel][manuel]")
{
    esp_err_t err = flamme_init();
    TEST_ASSERT_TRUE(err == ESP_OK || err == ESP_ERR_INVALID_STATE);
    for (int i = 0; i < 20; i++) {
        printf("capteur 1 : %5.1f %% | capteur 2 : %5.1f %% | %s\n",
               flamme_niveau(0), flamme_niveau(1), flamme_detectee() ? "FLAMME" : "-");
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
