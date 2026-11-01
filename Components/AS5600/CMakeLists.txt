idf_component_register(
    SRCS "AS5600.c"
    INCLUDE_DIRS "include"
    REQUIRES driver esp_driver_i2c esp_driver_gpio
    PRIV_REQUIRES log
)