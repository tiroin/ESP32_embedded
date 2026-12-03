
/*
 * This example code is in the Public Domain (or CC0 licensed, at your option.)
 *
 * Unless required by applicable law or agreed to in writing, this
 * software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
 * CONDITIONS OF ANY KIND, either express or implied.
 */

#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>

#include "esp_log.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "iot_button.h"
#include "light_driver.h"

#include DEVELOPMENT_BOARD
#include "app_priv.h"

#define TAG "app_driver"

static bool g_output_state = true;


/* ============================================================
 * BUTTON CALLBACK
 * ============================================================ */

static void push_btn_cb(void *arg)
{
    /*
     * Toggle LED state
     *
     * ON  -> OFF
     * OFF -> ON + Breath
     */
    app_driver_set_state(!g_output_state);
}


/* ============================================================
 * INITIALIZATION
 * ============================================================ */

void app_driver_init(void)
{
    /* ========================================================
     * Configure push button
     * ======================================================== */

    button_config_t btn_cfg = {
        .type = BUTTON_TYPE_GPIO,

        .gpio_button_config = {
            .gpio_num     = LIGHT_BUTTON_GPIO,
            .active_level = LIGHT_BUTTON_ACTIVE_LEVEL,
        },
    };

    button_handle_t btn_handle = iot_button_create(&btn_cfg);

    if (btn_handle) {

        iot_button_register_cb(
            btn_handle,
            BUTTON_SINGLE_CLICK,
            push_btn_cb
        );

        ESP_LOGI(TAG, "Button initialized");
    } else {

        ESP_LOGE(TAG, "Failed to initialize button");
    }


    /* ========================================================
     * Configure light driver
     * ======================================================== */

    light_driver_config_t driver_config = {

        .gpio_red        = LIGHT_GPIO_RED,
        .gpio_green      = LIGHT_GPIO_GREEN,
        .gpio_blue       = LIGHT_GPIO_BLUE,

        .gpio_cold       = LIGHT_GPIO_COLD,
        .gpio_warm       = LIGHT_GPIO_WARM,

        .fade_period_ms  = LIGHT_FADE_PERIOD_MS,
        .blink_period_ms = LIGHT_BLINK_PERIOD_MS,

        .freq_hz         = LIGHT_FREQ_HZ,

        .clk_cfg         = LEDC_USE_APB_CLK,

        .duty_resolution = LEDC_TIMER_11_BIT,
    };


    /* Initialize light driver */
    ESP_ERROR_CHECK(
        light_driver_init(&driver_config)
    );


   

    g_output_state = true;


    
    light_driver_set_switch(true);


    
    light_driver_breath_start(
        255,
        255,
        255
    );


    ESP_LOGI(
        TAG,
        "Light initialized - White breath started"
    );
}


/* ============================================================
 * SET LED STATE
 * ============================================================ */

int IRAM_ATTR app_driver_set_state(bool state)
{
    if (g_output_state != state) {

        g_output_state = state;


        /* ====================================================
         * LED ON
         * ==================================================== */

        if (g_output_state) {

            ESP_LOGI(
                TAG,
                "Light ON - Breath started"
            );


            /* Turn LED ON */
            light_driver_set_switch(true);


            /*
             * Start breathing again.
             *
             * RGB = White
             */
            light_driver_breath_start(
                255,
                255,
                255
            );
        }


        /* ====================================================
         * LED OFF
         * ==================================================== */

        else {

            ESP_LOGI(
                TAG,
                "Light OFF"
            );


            /*
             * Turn LED OFF
             */
            light_driver_set_switch(false);
        }
    }

    return ESP_OK;
}


/* ============================================================
 * GET LED STATE
 * ============================================================ */

bool app_driver_get_state(void)
{
    return g_output_state;
}
