idf_component_register(SRCS "app_display.c" "game_display.c"
    INCLUDE_DIRS "include"
    REQUIRES esp-gsp
    PRIV_REQUIRES esp-mosaico-bsp esp_lcd esp_display_present esp_iris freertos log)
