idf_component_register(
    SRCS
       "light_driver.c"
       "iot_led.c"
      # #(của ws2812 nhớ đổi thì coment lại)
      #

    INCLUDE_DIRS
        "."
        "include"

    REQUIRES
        app_storage
        esp_driver_ledc
        esp_driver_gpio
        esp_timer
      # led_strip #của ws2812
      # esp_driver_rmt
      # freertos
     #  esp_driver_gpio
)