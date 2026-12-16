/* test_laser.c - test unitaire du module laser (cahier des charges, 7)
 *  [laser]           : calcul du rapport cyclique, sans materiel ;
 *  [laser][materiel] : sortie PWM reelle (a verifier a l'oscilloscope, F3). */
#include "unity.h"
#include "laser.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define MAX_RAPPORT ((1u << LASER_RESOLUTION) - 1)

TEST_CASE("rapport : 0 %, valeurs negatives et NaN donnent 0", "[laser]")
{
    TEST_ASSERT_EQUAL_UINT32(0, laser_rapport(0));
    TEST_ASSERT_EQUAL_UINT32(0, laser_rapport(-5));
    TEST_ASSERT_EQUAL_UINT32(0, laser_rapport(0.0f / 0.0f));
}

TEST_CASE("rapport : 50 % et plafond", "[laser]")
{
    TEST_ASSERT_UINT32_WITHIN(1, MAX_RAPPORT / 2, laser_rapport(50));
    TEST_ASSERT_EQUAL_UINT32(laser_rapport(LASER_PUISSANCE_MAX), laser_rapport(150));
}

TEST_CASE("materiel : init a 0 %, puis 25 %, puis extinction", "[laser][materiel]")
{
    esp_err_t err = laser_init();
    TEST_ASSERT_TRUE(err == ESP_OK || err == ESP_ERR_INVALID_STATE);
    TEST_ASSERT_EQUAL_FLOAT(0, laser_puissance_actuelle());
    TEST_ASSERT_EQUAL(ESP_OK, laser_puissance(25));
    TEST_ASSERT_EQUAL_FLOAT(25, laser_puissance_actuelle());
    printf("Sortie a 25 %% pendant 2 s (oscilloscope sur GPIO%d)\n", LASER_PWM_GPIO);
    vTaskDelay(pdMS_TO_TICKS(2000));
    laser_eteindre();
    TEST_ASSERT_EQUAL_FLOAT(0, laser_puissance_actuelle());
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, laser_frequence(LASER_FREQ_MAX_HZ + 1));
}
