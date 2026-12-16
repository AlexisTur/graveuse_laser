# Module veille : coupures apres inactivite (cahier des charges 2.3.1, F13)
idf_component_register(SRCS "veille.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES moteurs camera eclairage wifi esp_timer)
