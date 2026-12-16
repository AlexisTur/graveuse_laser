/* test_fins_course.c - test unitaire du module fins_course (cahier des charges, 7)
 *
 * Deux familles de tests (framework Unity d'ESP-IDF) :
 *  [fins_course]           : le filtre anti-rebond, verifie sans materiel ;
 *  [fins_course][materiel] : sur la carte, avec les interrupteurs branches.
 * Lancement : depuis le programme de test (firmware/test), choisir les tests "[fins_course]". */
#include "unity.h"
#include "fins_course.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* ---------- Filtre anti-rebond (sans materiel) ---------- */

TEST_CASE("filtre : un changement est valide apres FDC_ANTIREBOND_NB lectures", "[fins_course]")
{
    fdc_filtre_t f = { .stable = false };
    for (int i = 0; i < FDC_ANTIREBOND_NB - 1; i++) {
        TEST_ASSERT_FALSE(fdc_filtrer(&f, true));       /* pas encore assez de lectures */
        TEST_ASSERT_FALSE(f.stable);
    }
    TEST_ASSERT_TRUE(fdc_filtrer(&f, true));            /* la derniere valide le changement */
    TEST_ASSERT_TRUE(f.stable);
}

TEST_CASE("filtre : un rebond plus court que le filtre est ignore", "[fins_course]")
{
    fdc_filtre_t f = { .stable = false };
    for (int essai = 0; essai < 10; essai++) {
        for (int i = 0; i < FDC_ANTIREBOND_NB - 1; i++) TEST_ASSERT_FALSE(fdc_filtrer(&f, true));
        TEST_ASSERT_FALSE(fdc_filtrer(&f, false));      /* retour au repos : le compteur repart a 0 */
    }
    TEST_ASSERT_FALSE(f.stable);
}

TEST_CASE("filtre : le relachement est filtre de la meme facon", "[fins_course]")
{
    fdc_filtre_t f = { .stable = true };
    for (int i = 0; i < FDC_ANTIREBOND_NB - 1; i++) TEST_ASSERT_FALSE(fdc_filtrer(&f, false));
    TEST_ASSERT_TRUE(fdc_filtrer(&f, false));
    TEST_ASSERT_FALSE(f.stable);
    TEST_ASSERT_FALSE(fdc_filtrer(&f, false));          /* etat inchange : plus d'evenement */
}

TEST_CASE("axe invalide : reponses neutres", "[fins_course]")
{
    TEST_ASSERT_FALSE(fins_course_appuye(FDC_NB_AXES));
    TEST_ASSERT_EQUAL_INT(-1, fins_course_niveau_brut(FDC_NB_AXES));
    TEST_ASSERT_EQUAL_STRING("?", fins_course_nom(FDC_NB_AXES));
    TEST_ASSERT_EQUAL_STRING("X", fins_course_nom(FDC_AXE_X));
}

/* ---------- Sur la carte ---------- */

static volatile int nb_evenements = 0;
static volatile fdc_axe_t dernier_axe;
static volatile bool dernier_appuye;

static void compter(fdc_axe_t axe, bool appuye, void *ctx)
{
    dernier_axe = axe;
    dernier_appuye = appuye;
    nb_evenements++;
}

TEST_CASE("materiel : init, puis etat coherent avec le niveau electrique", "[fins_course][materiel]")
{
    esp_err_t err = fins_course_init();
    TEST_ASSERT_TRUE(err == ESP_OK || err == ESP_ERR_INVALID_STATE);    /* deja fait par un autre test */
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_STATE, fins_course_init());       /* une seule initialisation */

    vTaskDelay(pdMS_TO_TICKS(20));
    for (fdc_axe_t axe = 0; axe < FDC_NB_AXES; axe++) {
        if (!FDC_Z_PRESENT && axe == FDC_AXE_Z) continue;
        bool attendu = fins_course_niveau_brut(axe) == FDC_NIVEAU_APPUYE;
        printf("%s_MIN : niveau %d -> %s\n", fins_course_nom(axe), fins_course_niveau_brut(axe),
               fins_course_appuye(axe) ? "appuye" : "libre");
        TEST_ASSERT_EQUAL(attendu, fins_course_appuye(axe));
    }
}

TEST_CASE("materiel : appuyer puis relacher X_MIN dans les 10 s", "[fins_course][materiel][manuel]")
{
    esp_err_t err = fins_course_init();
    TEST_ASSERT_TRUE(err == ESP_OK || err == ESP_ERR_INVALID_STATE);
    TEST_ASSERT_EQUAL(ESP_OK, fins_course_abonner(compter, NULL));

    nb_evenements = 0;
    printf("Appuyer puis relacher le fin de course X...\n");
    for (int t = 0; t < 1000 && nb_evenements < 2; t++) vTaskDelay(pdMS_TO_TICKS(10));

    TEST_ASSERT_EQUAL_INT_MESSAGE(2, nb_evenements, "attendu : un appui puis un relachement");
    TEST_ASSERT_EQUAL(FDC_AXE_X, dernier_axe);
    TEST_ASSERT_FALSE(dernier_appuye);
}
