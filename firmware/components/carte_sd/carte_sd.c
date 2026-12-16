/* carte_sd.c - code du module carte_sd
 * Pilote : montage FAT32, lecture/ecriture, liste des fichiers (F7, F25)
 * La carte est sur le bus SPI2 (FSPI). FATFS d'ESP-IDF la rend accessible sous "/sd". */
#include "carte_sd.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "driver/sdspi_host.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "sdmmc_cmd.h"

static const char *TAG = "carte_sd";

static sdmmc_card_t *carte = NULL;
static bool bus_pret = false;
static SemaphoreHandle_t verrou = NULL;     /* plusieurs taches ecrivent (journal, serveur web) */

esp_err_t carte_sd_chemin(const char *nom, char *chemin, size_t taille)
{
    if (!nom || !*nom || strstr(nom, "..") || strchr(nom, '/') || strchr(nom, '\\')) return ESP_ERR_INVALID_ARG;
    int n = snprintf(chemin, taille, SD_POINT_MONTAGE "/%s", nom);
    return (n > 0 && (size_t)n < taille) ? ESP_OK : ESP_ERR_INVALID_SIZE;
}

esp_err_t carte_sd_init(void)
{
    if (carte) return ESP_ERR_INVALID_STATE;
    if (!verrou) verrou = xSemaphoreCreateMutex();
    sdmmc_host_t hote = SDSPI_HOST_DEFAULT();
    hote.max_freq_khz = SD_FREQ_KHZ;
    if (!bus_pret) {
        const spi_bus_config_t bus = {
            .mosi_io_num = SD_MOSI_GPIO, .miso_io_num = SD_MISO_GPIO, .sclk_io_num = SD_SCK_GPIO,
            .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = 4000,
        };
        esp_err_t err = spi_bus_initialize(hote.slot, &bus, SPI_DMA_CH_AUTO);
        if (err != ESP_OK) return err;
        bus_pret = true;
    }
    sdspi_device_config_t dev = SDSPI_DEVICE_CONFIG_DEFAULT();
    dev.gpio_cs = SD_CS_GPIO;
    dev.host_id = hote.slot;
    const esp_vfs_fat_sdmmc_mount_config_t montage = {
        .format_if_mount_failed = false,        /* jamais d'effacement automatique */
        .max_files = SD_FICHIERS_OUVERTS,
        .allocation_unit_size = 16 * 1024,
    };
    esp_err_t err = esp_vfs_fat_sdspi_mount(SD_POINT_MONTAGE, &hote, &dev, &montage, &carte);
    if (err != ESP_OK) {
        carte = NULL;
        ESP_LOGW(TAG, "pas de carte utilisable (%s)", esp_err_to_name(err));
        return ESP_ERR_NOT_FOUND;
    }
    ESP_LOGI(TAG, "carte montee sur " SD_POINT_MONTAGE " : %s, %llu Mo",
             carte->cid.name, (unsigned long long)carte->csd.capacity * carte->csd.sector_size / (1024 * 1024));
    return ESP_OK;
}

bool carte_sd_presente(void) { return carte != NULL; }

void carte_sd_demonter(void)
{
    if (!carte) return;
    xSemaphoreTake(verrou, portMAX_DELAY);
    esp_vfs_fat_sdcard_unmount(SD_POINT_MONTAGE, carte);
    carte = NULL;
    xSemaphoreGive(verrou);
    ESP_LOGI(TAG, "carte demontee : elle peut etre retiree");
}

int carte_sd_lister(carte_sd_fichier_cb_t cb, void *ctx)
{
    if (!carte) return 0;
    xSemaphoreTake(verrou, portMAX_DELAY);
    DIR *d = opendir(SD_POINT_MONTAGE);
    int n = 0;
    if (d) {
        struct dirent *e;
        char chemin[SD_NOM_MAX + sizeof SD_POINT_MONTAGE + 1];
        while ((e = readdir(d)) != NULL) {
            if (e->d_type == DT_DIR) continue;
            struct stat st = { 0 };
            if (carte_sd_chemin(e->d_name, chemin, sizeof chemin) == ESP_OK) stat(chemin, &st);
            if (cb) cb(e->d_name, (uint32_t)st.st_size, st.st_mtime, ctx);
            n++;
        }
        closedir(d);
    }
    xSemaphoreGive(verrou);
    return n;
}

esp_err_t carte_sd_ajouter(const char *nom, const char *ligne)
{
    if (!carte) return ESP_ERR_INVALID_STATE;
    char chemin[SD_NOM_MAX + sizeof SD_POINT_MONTAGE + 1];
    esp_err_t err = carte_sd_chemin(nom, chemin, sizeof chemin);
    if (err != ESP_OK) return err;
    xSemaphoreTake(verrou, portMAX_DELAY);
    FILE *f = fopen(chemin, "a");
    if (f) {
        fputs(ligne, f);
        fputc('\n', f);
        err = fclose(f) == 0 ? ESP_OK : ESP_FAIL;
    } else {
        err = ESP_FAIL;
    }
    xSemaphoreGive(verrou);
    return err;
}

esp_err_t carte_sd_espace(uint64_t *total, uint64_t *libre)
{
    if (!carte) return ESP_ERR_INVALID_STATE;
    return esp_vfs_fat_info(SD_POINT_MONTAGE, total, libre);
}
