/* carte_sd.h - interface du module carte_sd (cahier des charges V0.6, 2.3.1)
 * Pilote : montage FAT32, lecture/ecriture, liste des fichiers (F7, F25)
 *
 * Role : rendre la micro-SD accessible comme un dossier ("/sd") avec les fonctions C habituelles
 * (fopen, fprintf...), et offrir deux raccourcis : lister les fichiers, ajouter une ligne a un fichier.
 * La carte peut etre absente : carte_sd_init() renvoie alors ESP_ERR_NOT_FOUND, sans bloquer le reste.
 *
 * Utilisation :
 *     if (carte_sd_init() == ESP_OK) carte_sd_ajouter("journal.txt", "bonjour");
 *     carte_sd_lister(afficher, NULL);
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>
#include "esp_err.h"
#include "driver/gpio.h"

/* ========================================================================================
 * BROCHAGE - schema electrique du 2026-12-15 (pull-up 10 kOhm sur chaque ligne, R29 a R33)
 * Broches routees par la matrice GPIO (et non les broches natives du SPI) : debit limite a ~26 MHz,
 * largement suffisant ici. Ce sont aussi les broches JTAG : le debogage JTAG n'est plus possible.
 * ======================================================================================== */
#define SD_CS_GPIO          GPIO_NUM_39     /* SPI_CS_SD */
#define SD_MOSI_GPIO        GPIO_NUM_40     /* SPI_MOSI_SD */
#define SD_SCK_GPIO         GPIO_NUM_41     /* SPI_CLK_SD */
#define SD_MISO_GPIO        GPIO_NUM_42     /* SPI_MISO_SD */

/* ========================================================================================
 * REGLAGES
 * ======================================================================================== */
#define SD_POINT_MONTAGE    "/sd"
#define SD_FREQ_KHZ         20000       /* 20 MHz ; descendre a 4000 si erreurs (fils longs) */
#define SD_FICHIERS_OUVERTS 4
#define SD_NOM_MAX          64          /* longueur max d'un nom de fichier (chemin compris) */

/* ========================================================================================
 * INTERFACE
 * ======================================================================================== */
/* Fonction appelee pour chaque fichier liste */
typedef void (*carte_sd_fichier_cb_t)(const char *nom, uint32_t taille, time_t date, void *ctx);

esp_err_t carte_sd_init(void);              /* monte la carte ; ESP_ERR_NOT_FOUND si absente */
bool carte_sd_presente(void);
void carte_sd_demonter(void);               /* avant de retirer la carte */

/* Liste les fichiers du dossier racine (sans les sous-dossiers). Renvoie le nombre de fichiers. */
int carte_sd_lister(carte_sd_fichier_cb_t cb, void *ctx);

/* Ajoute une ligne (un "\n" est ajoute) a la fin d'un fichier de la racine, cree s'il manque. */
esp_err_t carte_sd_ajouter(const char *nom, const char *ligne);

/* Chemin complet d'un fichier : "/sd/<nom>". ESP_ERR_INVALID_ARG si le nom est dangereux ("..", "/"). */
esp_err_t carte_sd_chemin(const char *nom, char *chemin, size_t taille);

/* Espace total et libre en octets */
esp_err_t carte_sd_espace(uint64_t *total, uint64_t *libre);
