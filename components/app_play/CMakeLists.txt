idf_component_register(SRCS "app_play.c" "sound.c" "motion.c" INCLUDE_DIRS "include"
    PRIV_REQUIRES app_game_runtime app_game_sync app_link app_display esp_iris esp-mosaico-bsp
        esp_timer esp_hw_support freertos log)
