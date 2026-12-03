#include <stdio.h>
#include <stdbool.h>

#include "esp_log.h"
#include "esp_err.h"

#include "iot_button.h"
#include "ws2812_ld.h"

#include "app_priv.h"

#define TAG "app_driver"

/* ============================================================
 * Effect index
 * ============================================================ */

typedef enum {
    EFFECT_RED = 0,
    EFFECT_GREEN,
    EFFECT_BLUE,
    EFFECT_YELLOW,
    EFFECT_PURPLE,
    EFFECT_CYAN,
    EFFECT_WHITE,

    EFFECT_RAINBOW,

    EFFECT_BLINK_RED,

    EFFECT_BREATH_GREEN,

    EFFECT_CHASE_BLUE,

    EFFECT_COLOR_WIPE,

    EFFECT_POLICE,

    EFFECT_OFF,

    EFFECT_MAX
} app_effect_t;


/* ============================================================
 * Global state
 * ============================================================ */

static app_effect_t g_effect = EFFECT_RED;
static bool g_output_state = true;


/* ============================================================
 * Apply effect
 * ============================================================ */

static void apply_effect(app_effect_t effect)
{
    /*
     * Stop effect currently running
     */

    light_driver_effect_stop();


    switch (effect) {

    /* ========================================================
     * SOLID COLORS
     * ======================================================== */

    case EFFECT_RED:

        ESP_LOGI(TAG, "Effect: SOLID RED");

        light_driver_set_rgb(
            255,
            0,
            0
        );

        light_driver_set_switch(true);

        break;


    case EFFECT_GREEN:

        ESP_LOGI(TAG, "Effect: SOLID GREEN");

        light_driver_set_rgb(
            0,
            255,
            0
        );

        light_driver_set_switch(true);

        break;


    case EFFECT_BLUE:

        ESP_LOGI(TAG, "Effect: SOLID BLUE");

        light_driver_set_rgb(
            0,
            0,
            255
        );

        light_driver_set_switch(true);

        break;


    case EFFECT_YELLOW:

        ESP_LOGI(TAG, "Effect: SOLID YELLOW");

        light_driver_set_rgb(
            255,
            255,
            0
        );

        light_driver_set_switch(true);

        break;


    case EFFECT_PURPLE:

        ESP_LOGI(TAG, "Effect: SOLID PURPLE");

        light_driver_set_rgb(
            255,
            0,
            255
        );

        light_driver_set_switch(true);

        break;


    case EFFECT_CYAN:

        ESP_LOGI(TAG, "Effect: SOLID CYAN");

        light_driver_set_rgb(
            0,
            255,
            255
        );

        light_driver_set_switch(true);

        break;


    case EFFECT_WHITE:

        ESP_LOGI(TAG, "Effect: SOLID WHITE");

        light_driver_set_rgb(
            255,
            255,
            255
        );

        light_driver_set_switch(true);

        break;


    /* ========================================================
     * RAINBOW
     * ======================================================== */

    case EFFECT_RAINBOW:

        ESP_LOGI(TAG, "Effect: RAINBOW");

        light_driver_rainbow_start();

        break;


    /* ========================================================
     * BLINK RED
     * ======================================================== */

    case EFFECT_BLINK_RED:

        ESP_LOGI(TAG, "Effect: BLINK RED");

        light_driver_blink_start(
            255,
            0,
            0
        );

        break;


    /* ========================================================
     * BREATH GREEN
     * ======================================================== */

    case EFFECT_BREATH_GREEN:

        ESP_LOGI(TAG, "Effect: BREATH GREEN");

        light_driver_breath_start(
            0,
            255,
            0
        );

        break;


    /* ========================================================
     * CHASE BLUE
     * ======================================================== */

    case EFFECT_CHASE_BLUE:

        ESP_LOGI(TAG, "Effect: CHASE BLUE");

        light_driver_chase_start(
            0,
            0,
            255
        );

        break;


    /* ========================================================
     * COLOR WIPE
     * ======================================================== */

    case EFFECT_COLOR_WIPE:

        ESP_LOGI(TAG, "Effect: COLOR WIPE");

        light_driver_color_wipe_start(
            255,
            100,
            0
        );

        break;


    /* ========================================================
     * POLICE
     * ======================================================== */

    case EFFECT_POLICE:

        ESP_LOGI(TAG, "Effect: POLICE");

        light_driver_police_start();

        break;


    /* ========================================================
     * OFF
     * ======================================================== */

    case EFFECT_OFF:

        ESP_LOGI(TAG, "Effect: OFF");

        light_driver_set_switch(false);

        break;


    default:

        break;
    }
}


/* ============================================================
 * Button callback
 * ============================================================ */

static void push_btn_cb(void *arg)
{
    (void)arg;

    /*
     * Move to next effect
     */

    g_effect++;

    if (g_effect >= EFFECT_MAX) {
        g_effect = EFFECT_RED;
    }

    ESP_LOGI(
        TAG,
        "Button -> Effect %d",
        g_effect
    );

    apply_effect(g_effect);
}


/* ============================================================
 * Initialization
 * ============================================================ */

void app_driver_init(void)
{
    /* ========================================================
     * BUTTON
     * ======================================================== */

    button_config_t btn_cfg = {
        .type = BUTTON_TYPE_GPIO,

        .gpio_button_config = {
            .gpio_num =
                LIGHT_BUTTON_GPIO,

            .active_level =
                LIGHT_BUTTON_ACTIVE_LEVEL,
        },
    };


    button_handle_t btn_handle =
        iot_button_create(
            &btn_cfg
        );


    if (btn_handle != NULL) {

        iot_button_register_cb(
            btn_handle,
            BUTTON_SINGLE_CLICK,
            push_btn_cb
        );

        ESP_LOGI(
            TAG,
            "Button initialized"
        );
    }


    /* ========================================================
     * WS2812
     * ======================================================== */

    light_driver_config_t config = {
        .gpio_num =
            WS2812_GPIO,

        .led_count =
            WS2812_LED_COUNT,

        .blink_period_ms =
            500,
    };


    ESP_ERROR_CHECK(
        light_driver_init(
            &config
        )
    );


    /* ========================================================
     * Brightness
     * ======================================================== */

    light_driver_set_brightness(
        128
    );


    /* ========================================================
     * Initial effect
     * ======================================================== */

    g_effect = EFFECT_RED;

    apply_effect(
        g_effect
    );


    ESP_LOGI(
        TAG,
        "WS2812 driver initialized"
    );
}


/* ============================================================
 * ON / OFF
 * ============================================================ */

int app_driver_set_state(bool state)
{
    g_output_state = state;

    light_driver_set_switch(
        state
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