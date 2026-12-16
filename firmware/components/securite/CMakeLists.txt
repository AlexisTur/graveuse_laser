# Module securite : lecture de la chaine de securite, diagnostics, battement (cahier des charges 2.3.1, F12)
idf_component_register(SRCS "securite.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_driver_gpio)
