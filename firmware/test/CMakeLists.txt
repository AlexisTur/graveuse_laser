# Programme de test : tests unitaires de tous les modules (cahier des charges, 7)
# Les modules sont pris dans ../components ; leurs tests (components/<module>/test/test_<module>.c)
# sont compiles dans le composant main de ce programme.
cmake_minimum_required(VERSION 3.16)
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../components")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(graveuse_tests)
