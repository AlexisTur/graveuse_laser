/* test_wifi.c - test unitaire du module wifi (cahier des charges, 7)
 *  [wifi]           : verification des identifiants, sans materiel ;
 *  [wifi][materiel] : connexion au reseau de menuconfig en moins de 20 s. */
#include "unity.h"
#include "wifi.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

TEST_CASE("identifiants : longueurs acceptees", "[wifi]")
{
    TEST_ASSERT_TRUE(wifi_identifiants_valides("MaBox", "12345678"));
    TEST_ASSERT_TRUE(wifi_identifiants_valides("Reseau-ouvert", ""));
    TEST_ASSERT_FALSE(wifi_identifiants_valides("", "12345678"));
    TEST_ASSERT_FALSE(wifi_identifiants_valides("MaBox", "1234567"));          /* WPA2 : 8 minimum */
    TEST_ASSERT_FALSE(wifi_identifiants_valides("123456789012345678901234567890123", ""));  /* 33 */
    TEST_ASSERT_FALSE(wifi_identifiants_valides(NULL, ""));
}

TEST_CASE("materiel : connexion au Wi-Fi", "[wifi][materiel]")
{
    esp_err_t err = nvs_flash_init();
    TEST_ASSERT_TRUE(err == ESP_OK || err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND);
    err = wifi_init();
    TEST_ASSERT_TRUE(err == ESP_OK || err == ESP_ERR_INVALID_STATE);
    for (int i = 0; i < WIFI_DELAI_SECOURS_S * 10 && !wifi_connecte(); i++) vTaskDelay(pdMS_TO_TICKS(100));
    TEST_ASSERT_TRUE_MESSAGE(wifi_connecte(), "pas de connexion : reseau, mot de passe, 2,4 GHz ?");
    char ip[16];
    wifi_ip(ip);
    printf("connecte a \"%s\", %d dBm, adresse %s\n", wifi_ssid(), wifi_rssi(), ip);
    TEST_ASSERT_TRUE(ip[0]);
}
