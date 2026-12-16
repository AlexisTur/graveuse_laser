/* test_camera.c - test unitaire du module camera (cahier des charges, 7)
 *  [camera]           : analyse des messages de la camera, sans materiel ;
 *  [camera][materiel] : allumage, adresse IP recue, extinction (F10 : 0 mA eteinte, au multimetre). */
#include "sdkconfig.h"      /* identifiants Wi-Fi de menuconfig (module wifi) */
#include "unity.h"
#include "camera.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

TEST_CASE("protocole : messages reconnus", "[camera]")
{
    char ip[16] = "";
    TEST_ASSERT_EQUAL(CAM_MSG_PRETE, camera_analyser("PRETE", ip));
    TEST_ASSERT_EQUAL(CAM_MSG_IP, camera_analyser("IP 192.168.0.24", ip));
    TEST_ASSERT_EQUAL_STRING("192.168.0.24", ip);
    TEST_ASSERT_EQUAL(CAM_MSG_ERREUR, camera_analyser("ERREUR wifi", ip));
}

TEST_CASE("protocole : messages mal formes refuses", "[camera]")
{
    char ip[16] = "";
    TEST_ASSERT_EQUAL(CAM_MSG_INCONNU, camera_analyser("IP 300.1.1.1", ip));
    TEST_ASSERT_EQUAL(CAM_MSG_INCONNU, camera_analyser("IP 1.2.3", ip));
    TEST_ASSERT_EQUAL(CAM_MSG_INCONNU, camera_analyser("IP 1.2.3.4x", ip));
    TEST_ASSERT_EQUAL(CAM_MSG_INCONNU, camera_analyser("bonjour", ip));
    TEST_ASSERT_EQUAL_STRING("", ip);
}

TEST_CASE("materiel : allumer, attendre l'adresse, eteindre", "[camera][materiel]")
{
    esp_err_t err = camera_init();
    TEST_ASSERT_TRUE(err == ESP_OK || err == ESP_ERR_INVALID_STATE);
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, camera_allumer("", ""));
    TEST_ASSERT_EQUAL(ESP_OK, camera_allumer(CONFIG_GRAVEUSE_WIFI_SSID, CONFIG_GRAVEUSE_WIFI_MDP));
    TEST_ASSERT_TRUE(camera_allumee());
    for (int i = 0; i < CAM_DELAI_MS / 100 && !camera_ip()[0]; i++) vTaskDelay(pdMS_TO_TICKS(100));
    printf("adresse de la camera : %s\n", camera_ip()[0] ? camera_ip() : "(aucune)");
    TEST_ASSERT_TRUE_MESSAGE(camera_ip()[0], "pas d'adresse : le firmware de la camera gere-t-il le protocole UART ?");
    camera_eteindre();
    TEST_ASSERT_FALSE(camera_allumee());
    TEST_ASSERT_EQUAL_STRING("", camera_ip());
}
