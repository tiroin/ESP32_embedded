/*
   ESP32-C3 Light Application Driver
*/

#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>

#include "esp_log.h"
#include "esp_err.h"

#include "iot_button.h"
#include "light_driver.h"

#include DEVELOPMENT_BOARD
#include "app_priv.h"

#define TAG "app_driver"

static bool g_output_state = false;
static bool g_breath_state = false;


/* ============================================================
 * Button callback
 * ============================================================ */

static void push_btn_cb(void *arg)
{
    if (!g_breath_state) {

        // Lần 1: bắt đầu BREATH
        ESP_LOGI(TAG, "Button: BREATH START");

        if (app_driver_breath_white_start() == ESP_OK) {
            g_breath_state = true;
            g_output_state = true;
        }

    } else {

        // Lần 2: STOP BREATH + TẮT LED
        ESP_LOGI(TAG, "Button: BREATH STOP -> LED OFF");

        if (app_driver_breath_stop() == ESP_OK) {

            g_breath_state = false;

            // Tắt LED hoàn toàn
            light_driver_set_switch(false);

            g_output_state = false;
        }
    }
}


/* ============================================================
 * Initialize
 * ============================================================ */

void app_driver_init(void)
{
    /* --------------------------------------------------------
     * Button
     * -------------------------------------------------------- */

    button_config_t btn_cfg = {
        .type = BUTTON_TYPE_GPIO,

        .gpio_button_config = {
            .gpio_num = LIGHT_BUTTON_GPIO,
            .active_level = LIGHT_BUTTON_ACTIVE_LEVEL,
        },
    };

    button_handle_t btn_handle =
        iot_button_create(&btn_cfg);

    if (btn_handle) {

        iot_button_register_cb(
            btn_handle,
            BUTTON_SINGLE_CLICK,
            push_btn_cb
        );
    }


    /* --------------------------------------------------------
     * Light driver configuration
     * -------------------------------------------------------- */

    light_driver_config_t driver_config = {

        .gpio_red =
            LIGHT_GPIO_RED,

        .gpio_green =
            LIGHT_GPIO_GREEN,

        .gpio_blue =
            LIGHT_GPIO_BLUE,

        .gpio_cold =
            LIGHT_GPIO_COLD,

        .gpio_warm =
            LIGHT_GPIO_WARM,

        .fade_period_ms =
            LIGHT_FADE_PERIOD_MS,

        .blink_period_ms =
            LIGHT_BLINK_PERIOD_MS,

        .freq_hz =
            LIGHT_FREQ_HZ,

        .clk_cfg =
            LEDC_USE_APB_CLK,

        .duty_resolution =
            LEDC_TIMER_11_BIT,
    };


    ESP_ERROR_CHECK(
        light_driver_init(
            &driver_config
        )
    );


    /* --------------------------------------------------------
     * Default state
     * -------------------------------------------------------- */

    g_output_state = true;

    ESP_ERROR_CHECK(
        light_driver_set_switch(true)
    );


    ESP_LOGI(
        TAG,
        "Application driver initialized"
    );

    ESP_LOGI(
        TAG,
        "Initial state = ON"
    );
}


/* ============================================================
 * ON / OFF
 * ============================================================ */

int app_driver_set_state(bool state)
{
    esp_err_t ret;

    ret = light_driver_set_switch(state);

    if (ret != ESP_OK) {

        ESP_LOGE(
            TAG,
            "light_driver_set_switch failed: %s",
            esp_err_to_name(ret)
        );

        return ret;
    }

    g_output_state = state;

    ESP_LOGI(
        TAG,
        "LED = %s",
        state ? "ON" : "OFF"
    );

    return ESP_OK;
}


/* ============================================================
 * Get state
 * ============================================================ */

bool app_driver_get_state(void)
{
    return g_output_state;
}


/* ============================================================
 * Toggle
 * ============================================================ */

int app_driver_toggle(void)
{
    bool old_state = g_output_state;
    bool new_state = !old_state;

    ESP_LOGI(
        TAG,
        "TOGGLE: %s -> %s",
        old_state ? "ON" : "OFF",
        new_state ? "ON" : "OFF"
    );

    return app_driver_set_state(new_state);
}




/* ============================================================
 * RGB color
 * ============================================================ */

int app_driver_set_rgb(
    uint8_t red,
    uint8_t green,
    uint8_t blue
)
{
    esp_err_t ret;

    ESP_LOGI(
        TAG,
        "RGB = R:%u G:%u B:%u",
        red,
        green,
        blue
    );

    ret = light_driver_set_rgb(
        red,
        green,
        blue
    );

    if (ret != ESP_OK) {

        ESP_LOGE(
            TAG,
            "Failed to set RGB: %s",
            esp_err_to_name(ret)
        );

        return ret;
    }

    /*
     * Có màu thì coi như LED đang ON
     */
    g_output_state = true;

    return ESP_OK;
}


/* ============================================================
 * BREATH START
 * ============================================================ */

int app_driver_breath_start(
    uint8_t red,
    uint8_t green,
    uint8_t blue
)
{
    ESP_LOGI(
        TAG,
        "BREATH START: R=%u G=%u B=%u",
        red,
        green,
        blue
    );

    esp_err_t ret =
        light_driver_breath_start(
            red,
            green,
            blue
        );

    if (ret != ESP_OK) {

        ESP_LOGE(
            TAG,
            "Breath start failed: %s",
            esp_err_to_name(ret)
        );

        return ret;
    }

    g_output_state = true;

    return ESP_OK;
}


/* ============================================================
 * BREATH STOP
 * ============================================================ */

int app_driver_breath_stop(void)
{
    ESP_LOGI(TAG, "BREATH STOP");

    esp_err_t ret = light_driver_breath_stop();

    if (ret != ESP_OK) {
        ESP_LOGE(
            TAG,
            "Breath stop failed: %s",
            esp_err_to_name(ret)
        );
        return ret;
    }

    g_breath_state = false;
    g_output_state = false;

    return ESP_OK;
}

/* ============================================================
 * BLINK START
 * ============================================================ */

int app_driver_blink_start(
    uint8_t red,
    uint8_t green,
    uint8_t blue
)
{
    ESP_LOGI(
        TAG,
        "BLINK START: R=%u G=%u B=%u",
        red,
        green,
        blue
    );

    esp_err_t ret =
        light_driver_blink_start(
            red,
            green,
            blue
        );

    if (ret != ESP_OK) {

        ESP_LOGE(
            TAG,
            "Blink start failed: %s",
            esp_err_to_name(ret)
        );

        return ret;
    }

    g_output_state = true;

    return ESP_OK;
}


/* ============================================================
 * BLINK STOP
 * ============================================================ */

int app_driver_blink_stop(void)
{
    ESP_LOGI(
        TAG,
        "BLINK STOP"
    );

    return light_driver_blink_stop();
}
/* ============================================================
 * WHITE
 * RGB = 255,255,255
 * ============================================================ */

int app_driver_set_white(void)
{
    ESP_LOGI(
        TAG,
        "RGB = WHITE"
    );

    esp_err_t ret = light_driver_set_rgb(
        255,
        255,
        255
    );

    if (ret != ESP_OK) {

        ESP_LOGE(
            TAG,
            "Failed to set WHITE: %s",
            esp_err_to_name(ret)
        );

        return ret;
    }

    g_output_state = true;

    return ESP_OK;
}


/* ============================================================
 * BREATH WHITE
 * ============================================================ */

int app_driver_breath_white_start(void)
{
    ESP_LOGI(
        TAG,
        "BREATH START: WHITE"
    );

    esp_err_t ret =
        light_driver_breath_start(
            255,
            255,
            255
        );

    if (ret != ESP_OK) {

        ESP_LOGE(
            TAG,
            "White breath start failed: %s",
            esp_err_to_name(ret)
        );

        return ret;
    }

    g_output_state = true;

    return ESP_OK;
}