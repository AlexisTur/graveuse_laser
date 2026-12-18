#pragma once
#include <stddef.h>
#include "esp_err.h"

// Dossier sous lequel la carte apparait : "/sd/test.txt" = fichier test.txt de la carte
#define MICRO_SD_MOUNT_POINT "/sd"

esp_err_t micro_sd_init(void);    // initialise le bus SPI et monte la carte sur /sd
esp_err_t micro_sd_deinit(void);  // demonte la carte et libere le bus SPI
esp_err_t micro_sd_write(const char *name, const char *text);          // cree ou ecrase le fichier
esp_err_t micro_sd_read(const char *name, char *buffer, size_t size);  // lit la 1re ligne (sans le \n)
