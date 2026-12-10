# Projet "hub" : l'ESP32 classique cree le reseau Wi-Fi, heberge la page web
# et relaie vers les navigateurs le flux envoye par l'ESP32-CAM.
cmake_minimum_required(VERSION 3.16)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(esp32_hub)
