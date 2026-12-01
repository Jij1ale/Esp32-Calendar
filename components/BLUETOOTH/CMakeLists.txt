idf_component_register(
    SRCS
        "app_bluetooth.c"

    INCLUDE_DIRS
        "."

    REQUIRES
        bt
        nvs_flash
        APP_CONTROL
        UI
        clock
        SMOKE
)
