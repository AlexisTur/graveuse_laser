# Module eclairage : LED de tete / caisson (cahier des charges 2.3.1, F5)
idf_component_register(SRCS "eclairage.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_driver_gpio esp_driver_ledc)
