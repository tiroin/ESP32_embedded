#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "driver/ledc.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/timers.h"

#include "iot_led.h"

#define LEDC_FIXED_Q        8
#define LEDC_FADE_MARGIN    10

#define FLOATINT_2_FIXED(X, Q) ((int)((X) * (0x1U << (Q))))
#define FIXED_2_FLOATING(X, Q) ((int)((X) / (0x1U << (Q))))
#define GET_FIXED_INTEGER_PART(X, Q) ((X) >> (Q))
#define GET_FIXED_DECIMAL_PART(X, Q) ((X) & ((0x1U << (Q)) - 1))

#define LEDC_VALUE_TO_DUTY(value) \
    ((uint32_t)(value) * ((1U << LEDC_TIMER_11_BIT)) / UINT16_MAX)

typedef struct {
    int cur;
    int final;
    int step;
    int cycle;
    size_t num;
} ledc_fade_data_t;

typedef struct {
    ledc_fade_data_t fade_data[LEDC_CHANNEL_MAX];
    ledc_mode_t speed_mode;
    ledc_timer_t timer_num;
    TimerHandle_t timer;
} iot_light_t;

static const char *TAG = "iot_light";

static iot_light_t *g_light_config = NULL;
static uint16_t *g_gamma_table = NULL;


/* ============================================================
 * Gamma table
 * ============================================================ */

static void gamma_table_create(uint16_t *gamma_table, float correction)
{
    float value_tmp = 0;

    for (int i = 0; i < GAMMA_TABLE_SIZE; i++) {

        value_tmp = (float)i / (GAMMA_TABLE_SIZE - 1);

        value_tmp = powf(value_tmp, 1.0f / correction);

        gamma_table[i] =
            (uint16_t)FLOATINT_2_FIXED(
                value_tmp * GAMMA_TABLE_SIZE,
                LEDC_FIXED_Q
            );
    }

    if (gamma_table[GAMMA_TABLE_SIZE - 1] == 0) {
        gamma_table[GAMMA_TABLE_SIZE - 1] = UINT16_MAX;
    }
}


static uint32_t gamma_value_to_duty(int value)
{
    if (g_gamma_table == NULL) {
        return 0;
    }

    if (value < 0) {
        value = 0;
    }

    int max_value =
        (GAMMA_TABLE_SIZE - 1) << LEDC_FIXED_Q;

    if (value > max_value) {
        value = max_value;
    }

    uint32_t integer_part =
        GET_FIXED_INTEGER_PART(value, LEDC_FIXED_Q);

    uint32_t decimal_part =
        GET_FIXED_DECIMAL_PART(value, LEDC_FIXED_Q);

    uint32_t cur =
        LEDC_VALUE_TO_DUTY(g_gamma_table[integer_part]);

    uint32_t next =
        (integer_part < (GAMMA_TABLE_SIZE - 1))
        ? LEDC_VALUE_TO_DUTY(g_gamma_table[integer_part + 1])
        : cur;

    return cur +
           ((next - cur) * decimal_part /
            (1U << LEDC_FIXED_Q));
}


/* ============================================================
 * Software timer
 * ============================================================ */

static void fade_timer_callback(TimerHandle_t xTimer)
{
    (void)xTimer;

    if (g_light_config == NULL) {
        return;
    }

    int idle_channel_num = 0;

    for (int channel = 0;
         channel < LEDC_CHANNEL_MAX;
         channel++) {

        ledc_fade_data_t *fade =
            &g_light_config->fade_data[channel];

        if (fade->num > 0) {

            fade->num--;

            if (fade->step != 0) {

                fade->cur += fade->step;

                uint32_t duty =
                    gamma_value_to_duty(fade->cur);

                if (fade->num != 0) {

                    ledc_set_fade_time_and_start(
                        g_light_config->speed_mode,
                        channel,
                        duty,
                        DUTY_SET_CYCLE - LEDC_FADE_MARGIN,
                        LEDC_FADE_NO_WAIT
                    );

                } else {

                    ledc_set_duty(
                        g_light_config->speed_mode,
                        channel,
                        duty
                    );

                    ledc_update_duty(
                        g_light_config->speed_mode,
                        channel
                    );
                }

            } else {

                uint32_t duty =
                    gamma_value_to_duty(fade->cur);

                ledc_set_duty(
                    g_light_config->speed_mode,
                    channel,
                    duty
                );

                ledc_update_duty(
                    g_light_config->speed_mode,
                    channel
                );
            }

        } else if (fade->cycle > 0) {

            fade->num = fade->cycle - 1;

            if (fade->step != 0) {

                fade->step *= -1;
                fade->cur += fade->step;

            } else {

                if (fade->cur == fade->final) {
                    fade->cur = 0;
                } else {
                    fade->cur = fade->final;
                }
            }

            uint32_t duty =
                gamma_value_to_duty(fade->cur);

            ledc_set_fade_time_and_start(
                g_light_config->speed_mode,
                channel,
                duty,
                DUTY_SET_CYCLE - LEDC_FADE_MARGIN,
                LEDC_FADE_NO_WAIT
            );

        } else {

            idle_channel_num++;
        }
    }

    if (idle_channel_num >= LEDC_CHANNEL_MAX) {

        if (g_light_config->timer != NULL) {
            xTimerStop(
                g_light_config->timer,
                0
            );
        }
    }
}


/* ============================================================
 * LED initialization
 * ============================================================ */

esp_err_t iot_led_init(
    ledc_timer_t timer_num,
    ledc_mode_t speed_mode,
    uint32_t freq_hz,
    ledc_clk_cfg_t clk_cfg,
    ledc_timer_bit_t duty_resolution)
{
    esp_err_t ret;

    const ledc_timer_config_t timer_config = {
        .speed_mode       = speed_mode,
        .duty_resolution  = duty_resolution,
        .timer_num        = timer_num,
        .freq_hz          = freq_hz,
        .clk_cfg          = clk_cfg,
    };

    ret = ledc_timer_config(&timer_config);

    if (ret != ESP_OK) {
        ESP_LOGE(TAG,
                "LEDC timer configuration failed: %s",
                esp_err_to_name(ret));
        return ret;
    }

    ret = ledc_fade_func_install(0);

    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG,
                "LEDC fade service install failed: %s",
                esp_err_to_name(ret));
        return ret;
    }


    /* Gamma table */

    if (g_gamma_table == NULL) {

        g_gamma_table =
            calloc(
                GAMMA_TABLE_SIZE + 1,
                sizeof(uint16_t)
            );

        if (g_gamma_table == NULL) {
            return ESP_ERR_NO_MEM;
        }

        gamma_table_create(
            g_gamma_table,
            GAMMA_CORRECTION
        );
    }


    /* Light configuration */

    if (g_light_config == NULL) {

        g_light_config =
            calloc(
                1,
                sizeof(iot_light_t)
            );

        if (g_light_config == NULL) {
            free(g_gamma_table);
            g_gamma_table = NULL;

            return ESP_ERR_NO_MEM;
        }

        g_light_config->timer_num = timer_num;
        g_light_config->speed_mode = speed_mode;


        /*
         * FreeRTOS software timer.
         *
         * The old project used the ESP32 hardware timer
         * TIMERG0. We replace it with a FreeRTOS timer.
         */

        g_light_config->timer =
            xTimerCreate(
                "led_fade",
                pdMS_TO_TICKS(DUTY_SET_CYCLE),
                pdTRUE,
                NULL,
                fade_timer_callback
            );

        if (g_light_config->timer == NULL) {

            free(g_light_config);
            g_light_config = NULL;

            free(g_gamma_table);
            g_gamma_table = NULL;

            return ESP_ERR_NO_MEM;
        }
    }

    return ESP_OK;
}


/* ============================================================
 * Deinitialization
 * ============================================================ */

esp_err_t iot_led_deinit(void)
{
    if (g_light_config != NULL) {

        if (g_light_config->timer != NULL) {

            xTimerStop(
                g_light_config->timer,
                0
            );

            xTimerDelete(
                g_light_config->timer,
                0
            );
        }

        free(g_light_config);
        g_light_config = NULL;
    }

    if (g_gamma_table != NULL) {

        free(g_gamma_table);
        g_gamma_table = NULL;
    }

    return ESP_OK;
}


/* ============================================================
 * Register LED channel
 * ============================================================ */

esp_err_t iot_led_regist_channel(
    ledc_channel_t channel,
    gpio_num_t gpio_num)
{
    if (g_light_config == NULL) {

        return ESP_ERR_INVALID_ARG;
    }

    const ledc_channel_config_t channel_config = {

        .gpio_num   = gpio_num,
        .speed_mode = g_light_config->speed_mode,
        .channel    = channel,
        .intr_type  = LEDC_INTR_DISABLE,
        .timer_sel  = g_light_config->timer_num,
        .duty       = 0,
        .hpoint     = 0,
    };

    esp_err_t ret =
        ledc_channel_config(
            &channel_config
        );

    if (ret != ESP_OK) {

        ESP_LOGE(
            TAG,
            "LEDC channel configuration failed: %s",
            esp_err_to_name(ret)
        );
    }

    return ret;
}


/* ============================================================
 * Get channel value
 * ============================================================ */

esp_err_t iot_led_get_channel(
    ledc_channel_t channel,
    uint8_t *dst)
{
    if (g_light_config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (dst == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (channel >= LEDC_CHANNEL_MAX) {
        return ESP_ERR_INVALID_ARG;
    }

    int cur =
        g_light_config->fade_data[channel].cur;

    *dst =
        (uint8_t)FIXED_2_FLOATING(
            cur,
            LEDC_FIXED_Q
        );

    return ESP_OK;
}


/* ============================================================
 * Set LED brightness
 * ============================================================ */

esp_err_t iot_led_set_channel(
    ledc_channel_t channel,
    uint8_t value,
    uint32_t fade_ms)
{
    if (g_light_config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (channel >= LEDC_CHANNEL_MAX) {
        return ESP_ERR_INVALID_ARG;
    }

    ledc_fade_data_t *fade =
        &g_light_config->fade_data[channel];


    fade->final =
        FLOATINT_2_FIXED(
            value,
            LEDC_FIXED_Q
        );


    if (fade_ms < DUTY_SET_CYCLE) {

        fade->num = 1;

    } else {

        fade->num =
            fade_ms / DUTY_SET_CYCLE;
    }


    if (fade->num == 0) {
        fade->num = 1;
    }


    fade->step =
        abs(
            fade->cur -
            fade->final
        ) /
        (int)fade->num;


    if (fade->cur > fade->final) {
        fade->step *= -1;
    }


    if (fade->cycle != 0) {
        fade->cycle = 0;
    }


    if (fade_ms == 0) {

        fade->cur = fade->final;

        uint32_t duty =
            gamma_value_to_duty(fade->cur);

        ledc_set_duty(
            g_light_config->speed_mode,
            channel,
            duty
        );

        ledc_update_duty(
            g_light_config->speed_mode,
            channel
        );

        return ESP_OK;
    }


    if (g_light_config->timer != NULL) {

        xTimerStart(
            g_light_config->timer,
            0
        );
    }

    return ESP_OK;
}


/* ============================================================
 * Blink
 * ============================================================ */

esp_err_t iot_led_start_blink(
    ledc_channel_t channel,
    uint8_t value,
    uint32_t period_ms,
    bool fade_flag)
{
    if (g_light_config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (channel >= LEDC_CHANNEL_MAX) {
        return ESP_ERR_INVALID_ARG;
    }

    ledc_fade_data_t *fade =
        &g_light_config->fade_data[channel];


    fade->final =
        FLOATINT_2_FIXED(
            value,
            LEDC_FIXED_Q
        );

    fade->cur = fade->final;


    uint32_t half_period =
        period_ms / 2;


    fade->cycle =
        half_period / DUTY_SET_CYCLE;


    if (fade->cycle == 0) {
        fade->cycle = 1;
    }


    if (fade_flag) {

        fade->num =
            half_period / DUTY_SET_CYCLE;

        if (fade->num == 0) {
            fade->num = 1;
        }

        fade->step =
            fade->cur /
            (int)fade->num;

        fade->step *= -1;

    } else {

        fade->num = 0;
        fade->step = 0;
    }


    if (g_light_config->timer != NULL) {

        xTimerStart(
            g_light_config->timer,
            0
        );
    }

    return ESP_OK;
}


/* ============================================================
 * Stop blink
 * ============================================================ */

esp_err_t iot_led_stop_blink(
    ledc_channel_t channel)
{
    if (g_light_config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (channel >= LEDC_CHANNEL_MAX) {
        return ESP_ERR_INVALID_ARG;
    }

    ledc_fade_data_t *fade =
        &g_light_config->fade_data[channel];

    fade->cycle = 0;
    fade->num = 0;
    fade->step = 0;

    return ESP_OK;
}


/* ============================================================
 * Gamma table
 * ============================================================ */

esp_err_t iot_led_set_gamma_table(
    const uint16_t gamma_table[GAMMA_TABLE_SIZE])
{
    if (g_gamma_table == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (gamma_table == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memcpy(
        g_gamma_table,
        gamma_table,
        GAMMA_TABLE_SIZE * sizeof(uint16_t)
    );

    return ESP_OK;
}