# Module flamme : 2 capteurs IR, mesure ADC1 (cahier des charges 2.3.1, F23)
idf_component_register(SRCS "flamme.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_driver_gpio esp_adc)
