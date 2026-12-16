# Module laser : PWM de commande du module laser (cahier des charges 2.3.1, F3)
idf_component_register(SRCS "laser.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_driver_gpio esp_driver_ledc)
