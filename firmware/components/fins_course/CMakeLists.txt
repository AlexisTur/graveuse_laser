# Module fins_course : pilote des fins de course X/Y/Z (cahier des charges 2.3.1)
idf_component_register(SRCS "fins_course.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_driver_gpio esp_timer)
