/* test_serveur_web.c - test unitaire du module serveur_web (cahier des charges, 7)
 *  [serveur_web] : echappement des textes JSON, sans materiel.
 * Les pages se testent sur PC en mode demo (ouvrir pages/principale.html dans un navigateur). */
#include <string.h>
#include "unity.h"
#include "serveur_web.h"

TEST_CASE("json : texte simple entre guillemets", "[serveur_web]")
{
    char b[32];
    size_t n = json_texte(b, 0, sizeof b, "MaBox");
    TEST_ASSERT_EQUAL_STRING("\"MaBox\"", b);
    TEST_ASSERT_EQUAL(7, n);
}

TEST_CASE("json : guillemets, barre oblique et retour a la ligne echappes", "[serveur_web]")
{
    char b[48];
    json_texte(b, 0, sizeof b, "a\"b\\c\nd");
    TEST_ASSERT_EQUAL_STRING("\"a\\\"b\\\\c\\u000ad\"", b);
}

TEST_CASE("json : pas de debordement si le tampon est trop petit", "[serveur_web]")
{
    char b[12];
    memset(b, 'Z', sizeof b);
    size_t n = json_texte(b, 0, 10, "un texte beaucoup trop long");
    TEST_ASSERT_TRUE(n <= 10);
    TEST_ASSERT_EQUAL_CHAR('Z', b[11]);
}
