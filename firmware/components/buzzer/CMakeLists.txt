# Module buzzer : motifs sonores sur une sortie GPIO (cahier des charges 2.3.1, F17, F23)
idf_component_register(SRCS "buzzer.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_timer esp_driver_gpio)
