/* test_buzzer.c - test unitaire du module buzzer (cahier des charges, 7)
 *  [buzzer]           : contenu des motifs, sans materiel ;
 *  [buzzer][materiel] : ecoute de chaque motif (F17 : buzzer audible). */
#include "unity.h"
#include "buzzer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

TEST_CASE("motifs : le bip sonne puis se termine", "[buzzer]")
{
    bool fini;
    TEST_ASSERT_TRUE(buzzer_motif_sonne(BUZZER_BIP, 0, &fini));
    TEST_ASSERT_FALSE(fini);
    TEST_ASSERT_FALSE(buzzer_motif_sonne(BUZZER_BIP, 5000, &fini));
    TEST_ASSERT_TRUE(fini);
}

TEST_CASE("motifs : le refus fait deux bips separes par un silence", "[buzzer]")
{
    bool fini;
    int fronts = 0;
    bool avant = false;
    for (uint32_t t = 0; t < 1000; t += BUZZER_PERIODE_MS) {
        bool s = buzzer_motif_sonne(BUZZER_REFUS, t, &fini);
        if (s && !avant) fronts++;
        avant = s;
    }
    TEST_ASSERT_EQUAL_INT(2, fronts);
}

TEST_CASE("motifs : l'alarme incendie se repete sans fin", "[buzzer]")
{
    bool fini;
    TEST_ASSERT_TRUE(buzzer_motif_sonne(BUZZER_INCENDIE, 60000, &fini));
    TEST_ASSERT_FALSE(fini);
}

TEST_CASE("materiel : chaque motif 2 s, puis priorite", "[buzzer][materiel]")
{
    esp_err_t err = buzzer_init();
    TEST_ASSERT_TRUE(err == ESP_OK || err == ESP_ERR_INVALID_STATE);
    for (buzzer_motif_t m = BUZZER_BIP; m < BUZZER_NB_MOTIFS; m++) {
        printf("motif %d\n", m);
        buzzer_jouer(m);
        vTaskDelay(pdMS_TO_TICKS(2000));
        buzzer_arreter();
        vTaskDelay(pdMS_TO_TICKS(300));
    }
    buzzer_jouer(BUZZER_INCENDIE);
    buzzer_jouer(BUZZER_BIP);                       /* moins important : ignore */
    TEST_ASSERT_EQUAL(BUZZER_INCENDIE, buzzer_motif_en_cours());
    buzzer_arreter();
    TEST_ASSERT_EQUAL(BUZZER_SILENCE, buzzer_motif_en_cours());
}
