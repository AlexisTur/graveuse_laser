# Module moteurs : generation des pas STEP/DIR sur GPIO directs (cahier des charges 2.3.1, F1, F2, F19)
idf_component_register(SRCS "moteurs.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_driver_gpio
                       PRIV_REQUIRES esp_driver_gptimer)
