idf_component_register(
    SRCS "motors.c"
    INCLUDE_DIRS "include"
    REQUIRES driver esp_timer esp_driver_gpio esp_driver_ledc
)
