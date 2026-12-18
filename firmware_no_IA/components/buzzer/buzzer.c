#include "driver/gpio.h"
#include "buzzer.h"

#define BUZZ_GPIO GPIO_NUM_27

esp_err_t buzzer_init(void){
    gpio_reset_pin(BUZZ_GPIO);                       // broche en mode GPIO simple
    esp_err_t err = gpio_set_direction(BUZZ_GPIO, GPIO_MODE_INPUT_OUTPUT);
    if (err != ESP_OK) {
        return err;
    }
    return gpio_set_level(BUZZ_GPIO, 0);             // buzzer eteint au depart
}

void      buzzer_turn_on(bool state){
    gpio_set_level(BUZZ_GPIO, state);
} 

bool      buzzer_is_on(void){
    return gpio_get_level(BUZZ_GPIO);
}