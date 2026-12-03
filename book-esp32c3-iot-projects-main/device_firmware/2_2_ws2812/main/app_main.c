#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_log.h"

#include "app_storage.h"
#include "app_priv.h"

static const char *TAG = "app_main";

void app_main(void)
{
    ESP_LOGI(
        TAG,
        "Starting WS2812 Light Application"
    );

    /*
     * NVS
     */

    ESP_LOGI(
        TAG,
        "NVS Flash initialization"
    );

    ESP_ERROR_CHECK(
        app_storage_init()
    );

    /*
     * Application driver
     */

    ESP_LOGI(
        TAG,
        "Application driver initialization"
    );

    app_driver_init();

    /*
     * Demo
     */

    while (1) {

        ESP_LOGI(
            TAG,
            "WS2812 application running"
        );

        vTaskDelay(
            pdMS_TO_TICKS(5000)
        );
    }
}