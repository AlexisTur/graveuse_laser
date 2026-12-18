#include "unity.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "buzzer.h"

//avec unity on a juste a faire un TEST_CASE pour qu'un test arrive automatiquement dans la liste des test 
//un test unitaire c'est quasiment à chaque fois Arrange, Act and Assert
//Première argument : ce qui doit se passer pour passer le test
//Deuxieme argument : c'est l'étiquette pour filtrer/identifier les groupes de tests
TEST_CASE("buzzer : eteint apres initialisation", "[buzzer]")
{
    TEST_ASSERT_EQUAL(ESP_OK, buzzer_init());
    TEST_ASSERT_FALSE(buzzer_is_on());
}

TEST_CASE("buzzer : alterne 5 fois (ecouter)", "[buzzer]")
{
    TEST_ASSERT_EQUAL(ESP_OK, buzzer_init());

    for (int i = 0; i < 5; i++) {
        buzzer_turn_on(true);
        TEST_ASSERT_TRUE(buzzer_is_on());
        vTaskDelay(pdMS_TO_TICKS(500));

        buzzer_turn_on(false);
        TEST_ASSERT_FALSE(buzzer_is_on());
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}