# Module carte_sd : micro-SD en SPI, FAT32 (cahier des charges 2.3.1, F7, F25)
idf_component_register(SRCS "carte_sd.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_driver_gpio
                       PRIV_REQUIRES fatfs sdmmc esp_driver_sdspi esp_driver_spi vfs)
