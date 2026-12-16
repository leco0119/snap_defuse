idf_component_register(SRCS "app_link.c" "snap_mag.c" "snap_dock.c"
    INCLUDE_DIRS "include"
    REQUIRES snap_link
    PRIV_REQUIRES esp-mosaico-bsp mosaico_interaction mosaico_peer_link esp_timer freertos log)
