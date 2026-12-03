idf_component_register(SRCS "light_driver_final.c"
                       INCLUDE_DIRS "include"
                       PRIV_REQUIRES led_strip esp_driver_spi)