idf_component_register(
    SRCS
        "app_security.c"

    INCLUDE_DIRS
        "."

    REQUIRES
        BSP
        DFPLAYER
        nvs_flash
)