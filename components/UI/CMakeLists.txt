idf_component_register(
    SRCS
        "ui.c"
        "ui_clock.c"
        "ui_events.c"
        "ui_menu.c"
        "ui_lunar_calendar.c"

    INCLUDE_DIRS
        "."

    REQUIRES
        lvgl
        BSP
        esp_lvgl_port
        clock
        DFPLAYER
        WIFI
        RTC
        SECURITY
        ASSISTANT
        VOICE
)
