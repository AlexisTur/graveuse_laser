# Module camera : alimentation et UART de l'ESP32-CAM (cahier des charges 2.3.1, F9, F10)
idf_component_register(SRCS "camera.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_driver_gpio esp_driver_uart
                       PRIV_REQUIRES esp_timer)
