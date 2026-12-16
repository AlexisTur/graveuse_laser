# Module journal : lignes horodatees, page journal, carte SD (cahier des charges 2.3.1, F26)
idf_component_register(SRCS "journal.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES carte_sd esp_timer log)
