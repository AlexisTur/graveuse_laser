# Module etat_machine : etat unique, regles, interface "controleur machine" (cahier des charges 2.3.1, F22)
# Couche application : il depend des pilotes (jamais l'inverse, regle 1).
idf_component_register(SRCS "etat_machine.c"
                       INCLUDE_DIRS "."
                       REQUIRES carte_sd
                       PRIV_REQUIRES moteurs fins_course laser ventilateur eclairage buzzer leds_etat
                                     flamme securite camera wifi veille journal)
