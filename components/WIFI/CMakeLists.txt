idf_component_register(
    SRCS
        "app_wifi.c"

    INCLUDE_DIRS
        "."

    REQUIRES
        esp_event
        esp_netif
        esp_wifi
        nvs_flash
        UI
        WEATHER
)