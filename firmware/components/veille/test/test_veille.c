/* test_veille.c - test unitaire du module veille (cahier des charges, 7)
 *  [veille] : paliers d'inactivite, sans materiel.
 * La consommation dans chaque palier se mesure a la main (multimetre sur le 12 V, tableau du 6.5). */
#include "unity.h"
#include "veille.h"

TEST_CASE("paliers : actif, drivers coupes, veille complete", "[veille]")
{
    TEST_ASSERT_EQUAL(VEILLE_ACTIF, veille_palier(0));
    TEST_ASSERT_EQUAL(VEILLE_ACTIF, veille_palier(VEILLE_MOTEURS_S - 1));
    TEST_ASSERT_EQUAL(VEILLE_MOTEURS_COUPES, veille_palier(VEILLE_MOTEURS_S));
    TEST_ASSERT_EQUAL(VEILLE_MOTEURS_COUPES, veille_palier(VEILLE_DELAI_S - 1));
    TEST_ASSERT_EQUAL(VEILLE_COMPLETE, veille_palier(VEILLE_DELAI_S));
    TEST_ASSERT_EQUAL(VEILLE_COMPLETE, veille_palier(100000));
}

TEST_CASE("reglages : les drivers sont coupes avant la veille complete", "[veille]")
{
    TEST_ASSERT_TRUE(VEILLE_MOTEURS_S < VEILLE_DELAI_S);
}
