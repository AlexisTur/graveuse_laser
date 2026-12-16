# Module leds_etat : LEDs de face avant (cahier des charges 2.3.1, F6)
idf_component_register(SRCS "leds_etat.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_driver_gpio esp_timer)
