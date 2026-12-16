/* test_ventilateur.c - test unitaire du module ventilateur (cahier des charges, 7)
 *  [ventilateur]           : bornage de la vitesse, sans materiel ;
 *  [ventilateur][materiel] : commutation reelle (F4 : mesuree sous charge). */
#include "unity.h"
#include "ventilateur.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

TEST_CASE("bornage : arret, minimum de demarrage, maximum", "[ventilateur]")
{
    TEST_ASSERT_EQUAL_FLOAT(0, ventilateur_borner(0));
    TEST_ASSERT_EQUAL_FLOAT(0, ventilateur_borner(-10));
    TEST_ASSERT_EQUAL_FLOAT(VENTILO_MIN_PCT, ventilateur_borner(VENTILO_MIN_PCT / 2));
    TEST_ASSERT_EQUAL_FLOAT(75, ventilateur_borner(75));
    TEST_ASSERT_EQUAL_FLOAT(100, ventilateur_borner(130));
}

TEST_CASE("materiel : marche 3 s puis arret", "[ventilateur][materiel]")
{
    esp_err_t err = ventilateur_init();
    TEST_ASSERT_TRUE(err == ESP_OK || err == ESP_ERR_INVALID_STATE);
    TEST_ASSERT_EQUAL(ESP_OK, ventilateur_allumer(true));
    TEST_ASSERT_TRUE(ventilateur_allume());
    printf("Ventilateur en marche 3 s\n");
    vTaskDelay(pdMS_TO_TICKS(3000));
    TEST_ASSERT_EQUAL(ESP_OK, ventilateur_allumer(false));
    TEST_ASSERT_FALSE(ventilateur_allume());
}
