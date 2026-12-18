#include "unity.h"
#include "micro_sd.h"

// Chaque test monte la carte au debut et la demonte a la fin :
// ainsi les tests ne dependent pas de l'ordre dans lequel on les lance.

TEST_CASE("Carte micro SD : montage et demontage", "[Carte micro SD]")
{
    TEST_ASSERT_EQUAL(ESP_OK, micro_sd_init());
    TEST_ASSERT_EQUAL(ESP_OK, micro_sd_deinit());
}

TEST_CASE("Carte micro SD : un fichier hello_world.txt doit être créé", "[Carte micro SD]")
{
    char lu[32];

    TEST_ASSERT_EQUAL(ESP_OK, micro_sd_init());
    TEST_ASSERT_EQUAL(ESP_OK, micro_sd_write("hello_world.txt", "Bonjour graveuse"));
    TEST_ASSERT_EQUAL(ESP_OK, micro_sd_read("hello_world.txt", lu, sizeof(lu)));
    TEST_ASSERT_EQUAL_STRING("Bonjour graveuse", lu);
    TEST_ASSERT_EQUAL(ESP_OK, micro_sd_deinit());
}

TEST_CASE("Carte micro SD : lire un fichier absent renvoie une erreur", "[Carte micro SD]")
{
    char lu[32];

    TEST_ASSERT_EQUAL(ESP_OK, micro_sd_init());
    TEST_ASSERT_EQUAL(ESP_ERR_NOT_FOUND, micro_sd_read("absent.txt", lu, sizeof(lu)));
    TEST_ASSERT_EQUAL(ESP_OK, micro_sd_deinit());
}

TEST_CASE("Carte micro SD : remontage apres demontage", "[Carte micro SD]")
{
    // Detecte un bus SPI mal libere : le 2e init echouerait
    TEST_ASSERT_EQUAL(ESP_OK, micro_sd_init());
    TEST_ASSERT_EQUAL(ESP_OK, micro_sd_deinit());
    TEST_ASSERT_EQUAL(ESP_OK, micro_sd_init());
    TEST_ASSERT_EQUAL(ESP_OK, micro_sd_deinit());
}

// Test manuel : a lancer SANS carte inseree. Doit echouer proprement, sans redemarrer l'ESP.
TEST_CASE("Carte micro SD : sans carte, init renvoie une erreur (retirer la carte)", "[Carte micro SD][manuel]")
{
    TEST_ASSERT_NOT_EQUAL(ESP_OK, micro_sd_init());
}
