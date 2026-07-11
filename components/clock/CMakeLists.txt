idf_component_register(
    SRCS
        "clock.c"

    INCLUDE_DIRS
        "."

    REQUIRES
        BSP
        UI
        lvgl
        esp_lvgl_port
        DFPLAYER
        nvs_flash
)