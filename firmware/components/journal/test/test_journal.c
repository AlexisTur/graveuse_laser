/* test_journal.c - test unitaire du module journal (cahier des charges, 7)
 *  [journal] : filtrage des lignes de console, puis ecriture et relecture (sans materiel). */
#include <string.h>
#include "unity.h"
#include "journal.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

TEST_CASE("filtre : message d'un module de la graveuse garde", "[journal]")
{
    char s[JOURNAL_LONGUEUR];
    TEST_ASSERT_TRUE(journal_filtrer("I (1234) moteurs: X+10 mm\n", s, sizeof s));
    TEST_ASSERT_EQUAL_STRING("[moteurs] X+10 mm", s);
}

TEST_CASE("filtre : informations d'ESP-IDF ignorees, erreurs gardees", "[journal]")
{
    char s[JOURNAL_LONGUEUR];
    TEST_ASSERT_FALSE(journal_filtrer("I (604) wifi:wifi driver task: 3ffc\n", s, sizeof s));
    TEST_ASSERT_FALSE(journal_filtrer("I (10) cpu_start: Pro cpu up.\n", s, sizeof s));
    TEST_ASSERT_TRUE(journal_filtrer("E (99) httpd: erreur de socket\n", s, sizeof s));
    TEST_ASSERT_EQUAL_STRING("ERREUR [httpd] erreur de socket", s);
    TEST_ASSERT_FALSE(journal_filtrer("texte libre sans format\n", s, sizeof s));
}

static int trouve;
static void chercher(const char *ligne, void *ctx)
{
    if (strstr(ligne, (const char *)ctx)) trouve++;
}

TEST_CASE("ecriture puis relecture dans le tampon", "[journal]")
{
    esp_err_t err = journal_init();
    TEST_ASSERT_TRUE(err == ESP_OK || err == ESP_ERR_INVALID_STATE);
    journal_ecrire("journal", "ligne de test %d", 42);
    vTaskDelay(pdMS_TO_TICKS(100));                     /* la tache range la ligne */
    trouve = 0;
    journal_parcourir(chercher, "[journal] ligne de test 42");
    TEST_ASSERT_EQUAL_INT(1, trouve);
}
