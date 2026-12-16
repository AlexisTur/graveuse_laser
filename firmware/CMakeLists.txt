# Firmware de la graveuse laser (ESP32-S3-WROOM-1-N16), architecture modulaire du cahier des charges 2.3.1.
# Compilation : idf.py set-target esp32s3 (une fois), puis idf.py build flash monitor
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(graveuse)
