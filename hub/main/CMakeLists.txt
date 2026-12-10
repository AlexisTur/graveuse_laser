idf_component_register(SRCS "main.c" "journal.c" "wifi.c" "camera.c" "etat_machine.c" "serveur_web.c"
                    INCLUDE_DIRS "."
                    # pages web integrees au firmware (modifiables et previsualisables sur PC, mode demo)
                    EMBED_TXTFILES "pages/principale.html" "pages/fichiers.html" "pages/journal.html"
                                   "pages/style.css" "pages/commun.js")
