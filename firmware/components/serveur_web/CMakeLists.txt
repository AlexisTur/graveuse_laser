# Module serveur_web : pages integrees, WebSocket, adresse de la camera (cahier des charges 2.3.1, F21, F22)
# Les pages de pages/ sont copiees dans le firmware (modifiables et previsualisables sur PC en mode demo).
idf_component_register(SRCS "serveur_web.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES esp_http_server json etat_machine journal wifi carte_sd
                       EMBED_TXTFILES "pages/principale.html" "pages/fichiers.html" "pages/journal.html"
                                      "pages/config.html" "pages/style.css" "pages/commun.js")
