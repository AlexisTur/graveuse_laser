#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "micro_sd.h"

// Broches SPI du DevKit ESP32 classique (module HW-125). A changer pour le PCB (ESP32-S3).
#define SD_PIN_MOSI 23
#define SD_PIN_MISO 19
#define SD_PIN_CLK  18
#define SD_PIN_CS   5

#define SD_FREQ_KHZ 10000   // 10 MHz : marge pour les fils de la plaque d'essai (max 20 MHz)

static const char *TAG = "micro_sd";

static sdmmc_card_t *s_card = NULL;   // rempli par le montage, NULL = carte non montee
static sdmmc_host_t  s_host;          // garde pour liberer le bus dans deinit

esp_err_t micro_sd_init(void)
{
    if (s_card != NULL) {
        return ESP_ERR_INVALID_STATE;   // deja montee
    }

    // 1. Controleur "SD sur SPI" avec ses reglages par defaut
    s_host = (sdmmc_host_t)SDSPI_HOST_DEFAULT();
    s_host.max_freq_khz = SD_FREQ_KHZ;

    // 2. Bus SPI
    spi_bus_config_t bus_cfg = {
        .mosi_io_num = SD_PIN_MOSI,
        .miso_io_num = SD_PIN_MISO,
        .sclk_io_num = SD_PIN_CLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4000,
    };
    esp_err_t err = spi_bus_initialize(s_host.slot, &bus_cfg, SDSPI_DEFAULT_DMA);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Bus SPI : %s", esp_err_to_name(err));
        return err;
    }

    // 3. La carte sur ce bus, selectionnee par CS
    sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot.gpio_cs = SD_PIN_CS;
    slot.host_id = s_host.slot;

    // 4. Montage FAT : ne JAMAIS formater automatiquement (effacerait une carte mal lue)
    esp_vfs_fat_sdmmc_mount_config_t mount_cfg = {
        .format_if_mount_failed = false,
        .max_files = 5,
        .allocation_unit_size = 16 * 1024,
    };
    err = esp_vfs_fat_sdspi_mount(MICRO_SD_MOUNT_POINT, &s_host, &slot, &mount_cfg, &s_card);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Montage : %s (carte absente, mal cablee ou pas en FAT32 ?)", esp_err_to_name(err));
        s_card = NULL;
        spi_bus_free(s_host.slot);   // sinon le prochain init echoue : bus "deja initialise"
        return err;
    }

    sdmmc_card_print_info(stdout, s_card);   // nom, type, vitesse, taille de la carte
    return ESP_OK;
}

esp_err_t micro_sd_deinit(void)
{
    if (s_card == NULL) {
        return ESP_ERR_INVALID_STATE;   // rien a demonter
    }
    esp_err_t err = esp_vfs_fat_sdcard_unmount(MICRO_SD_MOUNT_POINT, s_card);
    s_card = NULL;
    spi_bus_free(s_host.slot);
    return err;
}

esp_err_t micro_sd_write(const char *name, const char *text)
{
    char path[64];
    snprintf(path, sizeof(path), "%s/%s", MICRO_SD_MOUNT_POINT, name);

    FILE *f = fopen(path, "w");
    if (f == NULL) {
        ESP_LOGE(TAG, "Impossible de creer %s", path);
        return ESP_FAIL;
    }
    int ok = fputs(text, f);
    fclose(f);
    return (ok >= 0) ? ESP_OK : ESP_FAIL;
}

esp_err_t micro_sd_read(const char *name, char *buffer, size_t size)
{
    char path[64];
    snprintf(path, sizeof(path), "%s/%s", MICRO_SD_MOUNT_POINT, name);

    FILE *f = fopen(path, "r");
    if (f == NULL) {
        return ESP_ERR_NOT_FOUND;
    }
    char *ok = fgets(buffer, size, f);
    fclose(f);
    if (ok == NULL) {
        buffer[0] = '\0';
        return ESP_FAIL;   // fichier vide ou erreur de lecture
    }
    buffer[strcspn(buffer, "\r\n")] = '\0';   // retire le saut de ligne final
    return ESP_OK;
}
