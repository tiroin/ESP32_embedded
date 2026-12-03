set(srcs
    "app_main.c"
    "app_driver.c"
)

set(include_dirs
    "include"
)

set(DEVELOPMENT_BOARD
    "board_esp32c3_devkitc.h"
)

idf_component_register(
    SRCS ${srcs}
    INCLUDE_DIRS ${include_dirs}
    PRIV_REQUIRES
        mdns
        esp_local_ctrl
        esp_https_server
        esp_wifi
        nvs_flash
        esp_event
        app_storage
        light_driver
        button
    EMBED_TXTFILES
        "cacert.pem"
        "prvtkey.pem"
)

idf_build_set_property(
    COMPILE_DEFINITIONS
    "-DDEVELOPMENT_BOARD=\"${DEVELOPMENT_BOARD}\""
    APPEND
)