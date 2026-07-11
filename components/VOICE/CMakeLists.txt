idf_component_register(
    SRCS
        "app_voice.c"
        "app_voice_cmd.c"

    INCLUDE_DIRS
        "."

    REQUIRES
        esp-sr
        MICROPHONE
        clock
        heap
)
