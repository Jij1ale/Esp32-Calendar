idf_component_register(
    SRCS
        "dfplayer.c"

    INCLUDE_DIRS
        "."

    REQUIRES
        driver
        nvs_flash
)
