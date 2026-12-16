/* test_moteurs.c - test unitaire du module moteurs (cahier des charges, 7)
 *  [moteurs]           : le generateur de pas tourne "a vide" dans un tableau : on compte les impulsions ;
 *  [moteurs][materiel] : deplacements reels (drivers branches, axes libres de bouger !). */
#include <stdlib.h>
#include <string.h>
#include "unity.h"
#include "moteurs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* Execute un deplacement dans le generateur et compte, pour chaque axe, les fronts montants de STEP.
 * Verifie aussi qu'il y a au moins 2 echantillons a 0 entre deux impulsions. */
typedef struct { int impulsions[MOT_NB_AXES]; int32_t pos[MOT_NB_AXES]; size_t echantillons; uint8_t dir; } bilan_t;

static bilan_t executer(float dx, float dy, float dz, float vitesse)
{
    static const uint8_t STEP[MOT_NB_AXES] = { 1u << MOT_BIT_X_STEP, 1u << MOT_BIT_Y_STEP, 1u << MOT_BIT_Z_STEP };
    bilan_t b = { 0 };
    const float d[MOT_NB_AXES] = { dx, dy, dz };
    mot_segment_t s;
    TEST_ASSERT_EQUAL(ESP_OK, moteurs_preparer(d, vitesse, &s));
    mot_gen_t g;
    memset(&g, 0, sizeof g);
    moteurs_gen_charger(&g, &s);
    volatile int32_t pos[MOT_NB_AXES] = { 0 };
    uint8_t ech[256], avant = 0;
    int depuis[MOT_NB_AXES] = { 99, 99, 99 };
    while (g.actif) {
        memset(ech, 0, sizeof ech);
        size_t n = moteurs_gen_remplir(&g, ech, sizeof ech, pos);
        for (size_t k = 0; k < n; k++) {
            for (int i = 0; i < MOT_NB_AXES; i++) {
                if ((ech[k] & STEP[i]) && !(avant & STEP[i])) {
                    TEST_ASSERT_TRUE_MESSAGE(depuis[i] >= 3, "impulsions trop rapprochees");
                    b.impulsions[i]++;
                    depuis[i] = 0;
                }
                depuis[i]++;
            }
            avant = ech[k];
        }
        b.echantillons += n;
        TEST_ASSERT_TRUE_MESSAGE(b.echantillons < 20 * MOT_FREQ_ECH, "deplacement sans fin");
    }
    for (int i = 0; i < MOT_NB_AXES; i++) b.pos[i] = pos[i];
    b.dir = g.dir;
    return b;
}

TEST_CASE("generateur : X + 1 mm = MOT_X_PAS_MM impulsions, rien sur Y et Z", "[moteurs]")
{
    bilan_t b = executer(1, 0, 0, 20);
    TEST_ASSERT_EQUAL_INT((int)MOT_X_PAS_MM, b.impulsions[MOT_X]);
    TEST_ASSERT_EQUAL_INT(0, b.impulsions[MOT_Y]);
    TEST_ASSERT_EQUAL_INT(0, b.impulsions[MOT_Z]);
    TEST_ASSERT_EQUAL_INT32((int32_t)MOT_X_PAS_MM, b.pos[MOT_X]);
}

TEST_CASE("generateur : diagonale 3 x 4 mm, les deux axes arrivent ensemble", "[moteurs]")
{
    bilan_t b = executer(3, -4, 0, 50);
    TEST_ASSERT_EQUAL_INT((int)(3 * MOT_X_PAS_MM), b.impulsions[MOT_X]);
    TEST_ASSERT_EQUAL_INT((int)(4 * MOT_Y_PAS_MM), b.impulsions[MOT_Y]);
    TEST_ASSERT_EQUAL_INT32((int32_t)(-4 * MOT_Y_PAS_MM), b.pos[MOT_Y]);
}

TEST_CASE("generateur : sens Y negatif -> bit DIR Y selon MOT_Y_INVERSE", "[moteurs]")
{
    bilan_t b = executer(0, -1, 0, 10);
    bool dir_y = b.dir & (1u << MOT_BIT_Y_DIR);
    TEST_ASSERT_EQUAL(MOT_Y_INVERSE ? 1 : 0, dir_y);
}

TEST_CASE("generateur : duree coherente avec la vitesse (10 mm a 20 mm/s ~ 0,5 s)", "[moteurs]")
{
    bilan_t b = executer(10, 0, 0, 20);
    float duree = (float)b.echantillons / MOT_FREQ_ECH;
    printf("10 mm a 20 mm/s : %.3f s\n", duree);
    TEST_ASSERT_TRUE(duree > 0.5f && duree < 0.6f);       /* 0,5 s + rampes */
}

TEST_CASE("preparer : deplacement nul refuse", "[moteurs]")
{
    const float d[MOT_NB_AXES] = { 0, 0.001f, 0 };      /* moins d'un pas */
    mot_segment_t s;
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, moteurs_preparer(d, 10, &s));
}

TEST_CASE("materiel : aller-retour de 10 mm sur chaque axe", "[moteurs][materiel]")
{
    esp_err_t err = moteurs_init();
    TEST_ASSERT_TRUE(err == ESP_OK || err == ESP_ERR_INVALID_STATE);
    const float vit[MOT_NB_AXES] = { 20, 20, 2 };
    for (mot_axe_t a = 0; a < MOT_NB_AXES; a++) {
        float d[MOT_NB_AXES] = { 0 };
        d[a] = a == MOT_Z ? 1 : 10;
        float avant = moteurs_position(a);
        printf("%s + %.0f mm puis retour\n", moteurs_nom(a), d[a]);
        TEST_ASSERT_EQUAL(ESP_OK, moteurs_deplacer(d[0], d[1], d[2], vit[a]));
        TEST_ASSERT_EQUAL(ESP_OK, moteurs_deplacer(-d[0], -d[1], -d[2], vit[a]));
        while (moteurs_occupe()) vTaskDelay(pdMS_TO_TICKS(10));
        TEST_ASSERT_FLOAT_WITHIN(0.01f, avant, moteurs_position(a));
    }
    moteurs_activer(false);
}
