idf_component_register(
    SRCS "micro_sd.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES fatfs esp_driver_spi
)
