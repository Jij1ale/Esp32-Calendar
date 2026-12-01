idf_component_register(
    SRCS
        "app_control.c"

    INCLUDE_DIRS
        "."

    REQUIRES
        esp_http_server
        json
        RTC
        UI
        clock
        WIFI
        WEATHER
        SMOKE
        SECURITY
        DFPLAYER
)
