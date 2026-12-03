/*
   BAI 8 - cay thong Noel (WS2815 12V + ban xoay L298N).
   Thay light_driver (den RGB PWM) bang light_driver_final, them motor_driver_final.
   Chan va thong so nam trong board_esp32c3_devkitc.h.

   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/

#include <stdio.h>
#include "esp_log.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "iot_button.h"
#include "light_driver_final.h"     /* thay cho light_driver.h */
#include "motor_driver_final.h"     /* ban xoay cay thong */

#include <esp_rmaker_utils.h>

#include DEVELOPMENT_BOARD
#include "app_priv.h"

#define TAG "app_driver"

#define REBOOT_DELAY        2

static bool g_output_state = true;

static void push_btn_cb(void *arg)
{
    app_driver_set_state(!g_output_state);
}

static void factory_reset_trigger(void *arg)
{
    esp_rmaker_factory_reset(0, REBOOT_DELAY);
}

void app_driver_init()
{
    /* Configure push button */
    button_config_t btn_cfg = {
        .type = BUTTON_TYPE_GPIO,
        .gpio_button_config = {
            .gpio_num     = LIGHT_BUTTON_GPIO,
            .active_level = LIGHT_BUTTON_ACTIVE_LEVEL,
        },
    };
    button_handle_t btn_handle = iot_button_create(&btn_cfg);
    if (btn_handle) {
        /* Register a callback for a button short press event */
        iot_button_register_cb(btn_handle, BUTTON_SINGLE_CLICK, push_btn_cb);
        /* Register a callback for a button long press event */
        iot_button_register_cb(btn_handle, BUTTON_LONG_PRESS_START, factory_reset_trigger);
    }

    /**
     * @brief Day LED WS2815 (thay cho light_driver_config_t + light_driver_init)
     */
    light_driver_final_config_t lcfg = {
        .gpio        = XMAS_GPIO,
        .led_count   = XMAS_LED_COUNT,
        .max_percent = XMAS_MAX_PERCENT,
        .rgb_order   = XMAS_RGB_ORDER,
    };
    ESP_ERROR_CHECK(light_final_init(&lcfg));
    app_light_set_power(true);

    /**
     * @brief Ban xoay: khoi tao o trang thai dung, bat tu app RainMaker
     */
    motor_driver_final_config_t mcfg = {
        .gpio_en      = MOTOR_GPIO_EN,
        .gpio_in1     = MOTOR_GPIO_IN1,
        .gpio_in2     = MOTOR_GPIO_IN2,
        .pwm_freq_hz  = MOTOR_PWM_FREQ_HZ,
        .min_duty_pct = MOTOR_MIN_DUTY_PCT,
        .max_duty_pct = MOTOR_MAX_DUTY_PCT,
    };
    ESP_ERROR_CHECK(motor_final_init(&mcfg));
}

/* Bo IRAM_ATTR so voi bai 7: light_final_set_switch dung mutex va SPI */
int app_driver_set_state(bool state)
{
    if (g_output_state != state) {
        g_output_state = state;
        if (g_output_state) {
            // light on
            ESP_LOGI(TAG, "Light ON");
            light_final_set_switch(true);
        } else {
            // light off
            ESP_LOGI(TAG, "Light OFF");
            light_final_set_switch(false);
        }
    }
    return ESP_OK;
}

bool app_driver_get_state(void)
{
    return g_output_state;
}

esp_err_t app_light_set_power(bool power)
{
    if (power) {
        // PM Lock
        app_pm_lock_acquire();
        // light on
        light_final_set_switch(true);
    } else {
        // light off
        light_final_set_switch(false);
        // PM UnLock
        app_pm_lock_release();
    }
    return ESP_OK;
}

esp_err_t app_light_set(uint32_t hue, uint32_t saturation, uint32_t brightness)
{
    return light_final_set_hsv(hue, saturation, brightness);
}

esp_err_t app_light_set_brightness(uint16_t brightness)
{
    return light_final_set_value(brightness);
}

esp_err_t app_light_set_hue(uint16_t hue)
{
    return light_final_set_hue(hue);
}

esp_err_t app_light_set_saturation(uint16_t saturation)
{
    return light_final_set_saturation(saturation);
}