# Module ventilateur : sortie AUX1, ventilateur d'extraction (cahier des charges 2.3.1, F4, F20)
idf_component_register(SRCS "ventilateur.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_driver_gpio esp_driver_ledc)
