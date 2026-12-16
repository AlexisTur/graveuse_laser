/* test_eclairage.c - test unitaire du module eclairage (cahier des charges, 7)
 *  [eclairage]           : courbe de luminosite, sans materiel ;
 *  [eclairage][materiel] : rampe 0 -> 100 % -> 0 (F5 : 0-100 % visible). */
#include "unity.h"
#include "eclairage.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define MAX_RAPPORT ((1u << ECLAIRAGE_RESOLUTION) - 1)

TEST_CASE("rapport : bornes et monotonie", "[eclairage]")
{
    TEST_ASSERT_EQUAL_UINT32(0, eclairage_rapport(0));
    TEST_ASSERT_EQUAL_UINT32(0, eclairage_rapport(-1));
    TEST_ASSERT_EQUAL_UINT32(MAX_RAPPORT, eclairage_rapport(100));
    TEST_ASSERT_EQUAL_UINT32(MAX_RAPPORT, eclairage_rapport(250));
    uint32_t avant = 0;
    for (int p = 1; p <= 100; p++) {
        uint32_t r = eclairage_rapport(p);
        TEST_ASSERT_TRUE(r >= avant);
        avant = r;
    }
}

TEST_CASE("materiel : rampe de luminosite", "[eclairage][materiel]")
{
    esp_err_t err = eclairage_init();
    TEST_ASSERT_TRUE(err == ESP_OK || err == ESP_ERR_INVALID_STATE);
    for (int p = 0; p <= 100; p += 20) {
        TEST_ASSERT_EQUAL(ESP_OK, eclairage_regler(p));
        printf("eclairage %d %%\n", p);
        vTaskDelay(pdMS_TO_TICKS(600));
    }
    TEST_ASSERT_EQUAL(ESP_OK, eclairage_regler(0));
}
