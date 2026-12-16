# Programme principal : initialisation des modules (cahier des charges 2.3.1)
idf_component_register(SRCS "main.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES nvs_flash esp_driver_gpio journal laser ventilateur eclairage leds_etat
                                     moteurs buzzer fins_course flamme securite carte_sd camera wifi
                                     etat_machine veille serveur_web)
