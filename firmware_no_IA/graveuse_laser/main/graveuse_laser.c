#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "driver/gpio.h"

static const char *TAG = "hello";

void app_main(void)
{
    ESP_LOGI(TAG, "Bonjour depuis l'ESP32 !");
    gpio_set_direction(GPIO_NUM_27, GPIO_MODE_OUTPUT);
    bool isOn = false;
    while (1) {
        ESP_LOGI(TAG, "Lampe allumée : %s", isOn ? "Oui" : "Non");
        gpio_set_level(GPIO_NUM_27, isOn);
        isOn = !isOn;
        vTaskDelay(pdMS_TO_TICKS(3000));   // attendre 1 seconde
    }
}