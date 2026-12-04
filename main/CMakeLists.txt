idf_component_register(
    SRCS
        "main.c"
        "hardware.c"
        "pump.c"
        "commands.c"
        "safety.c"
        "settings.c"
    INCLUDE_DIRS "."
    REQUIRES driver nvs_flash esp_timer
)