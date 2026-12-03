idf_component_register(
    SRCS
        "iot_button.c"
        "button_adc.c"
        "button_gpio.c"

    INCLUDE_DIRS
        "include"

    REQUIRES
        driver
        esp_adc
        esp_timer
        esp_driver_gpio
)