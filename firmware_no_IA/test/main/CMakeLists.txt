idf_component_register(SRCS "test_main.c" "test_buzzer.c" "test_spi_sd_card.c"
                       INCLUDE_DIRS "."
                       REQUIRES unity buzzer micro_sd
                       WHOLE_ARCHIVE)
