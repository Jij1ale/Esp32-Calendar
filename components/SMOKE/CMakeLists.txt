idf_component_register(
    SRCS
        "app_smoke.c"

    INCLUDE_DIRS
        "."

    REQUIRES
        esp_adc
        UI
        BSP
        DFPLAYER
        lvgl
        esp_lvgl_port
)
