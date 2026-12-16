/* test_carte_sd.c - test unitaire du module carte_sd (cahier des charges, 7)
 *  [carte_sd]           : verification des noms de fichiers, sans materiel ;
 *  [carte_sd][materiel] : ecriture d'un journal puis relecture (F7), carte FAT32 inseree. */
#include <stdio.h>
#include <string.h>
#include "unity.h"
#include "carte_sd.h"

TEST_CASE("chemin : noms acceptes et refuses", "[carte_sd]")
{
    char c[80];
    TEST_ASSERT_EQUAL(ESP_OK, carte_sd_chemin("piece.gcode", c, sizeof c));
    TEST_ASSERT_EQUAL_STRING(SD_POINT_MONTAGE "/piece.gcode", c);
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, carte_sd_chemin("../secret", c, sizeof c));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, carte_sd_chemin("dossier/f.txt", c, sizeof c));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, carte_sd_chemin("", c, sizeof c));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_SIZE, carte_sd_chemin("nom_beaucoup_trop_long.txt", c, 8));
}

static void compter(const char *nom, uint32_t taille, time_t date, void *ctx)
{
    printf("  %-32s %8lu octets\n", nom, (unsigned long)taille);
    if (!strcmp(nom, "TEST_SD.TXT") || !strcmp(nom, "test_sd.txt")) (*(int *)ctx)++;
}

TEST_CASE("materiel : ecrire une ligne, la relire, lister", "[carte_sd][materiel]")
{
    esp_err_t err = carte_sd_init();
    TEST_ASSERT_TRUE_MESSAGE(err == ESP_OK || err == ESP_ERR_INVALID_STATE, "carte absente ou illisible");
    TEST_ASSERT_TRUE(carte_sd_presente());
    TEST_ASSERT_EQUAL(ESP_OK, carte_sd_ajouter("test_sd.txt", "ligne de test"));

    char chemin[80], lu[64] = "", derniere[64] = "";
    TEST_ASSERT_EQUAL(ESP_OK, carte_sd_chemin("test_sd.txt", chemin, sizeof chemin));
    FILE *f = fopen(chemin, "r");
    TEST_ASSERT_NOT_NULL(f);
    while (fgets(lu, sizeof lu, f)) strcpy(derniere, lu);
    fclose(f);
    TEST_ASSERT_EQUAL_STRING("ligne de test\n", derniere);

    int trouve = 0;
    TEST_ASSERT_TRUE(carte_sd_lister(compter, &trouve) >= 1);
    TEST_ASSERT_EQUAL_INT(1, trouve);
    remove(chemin);
}
