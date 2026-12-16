# Module wifi : client, point d'acces de configuration, mDNS, heure (cahier des charges 2.3.1, F8, F21)
idf_component_register(SRCS "wifi.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES esp_wifi esp_netif esp_event esp_timer nvs_flash espressif__mdns)
