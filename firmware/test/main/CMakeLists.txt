# Composant main du programme de test : le menu (test_tous.c) et les tests de chaque module.
# Un nouveau module avec un fichier test/test_<module>.c est pris automatiquement ; ajouter son nom a REQUIRES.
file(GLOB TESTS "${CMAKE_CURRENT_LIST_DIR}/../../components/*/test/test_*.c")
idf_component_register(SRCS "../test_tous.c" ${TESTS}
                       INCLUDE_DIRS "."
                       REQUIRES unity nvs_flash journal laser ventilateur eclairage leds_etat moteurs buzzer
                                fins_course flamme securite carte_sd camera wifi etat_machine veille serveur_web
                       WHOLE_ARCHIVE)
