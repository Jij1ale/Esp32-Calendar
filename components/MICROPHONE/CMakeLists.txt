idf_component_register(
    SRCS
        "app_microphone.c"

    INCLUDE_DIRS
        "."

    REQUIRES
        esp_driver_i2s
        esp_driver_gpio
        esp_system
)
