// Copyright 2020 Espressif Systems (Shanghai) Co. Ltd.
//
// Licensed under the Apache License, Version 2.0
//
// Ported to ESP-IDF 5.x ADC Oneshot + Calibration API

#include <string.h>
#include <stdbool.h>
#include <stdint.h>

#include "esp_log.h"
#include "esp_err.h"
#include "esp_timer.h"

#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"

#include "soc/soc_caps.h"

#include "button_adc.h"


static const char *TAG = "adc button";


#define NO_OF_SAMPLES \
    CONFIG_ADC_BUTTON_SAMPLE_TIMES


/*
 * ESP32-C3 ADC
 */
#define ADC_BUTTON_ADC_UNIT    ADC_UNIT_1
#define ADC_BUTTON_ATTEN       ADC_ATTEN_DB_12
#define ADC_BUTTON_BITWIDTH   ADC_BITWIDTH_DEFAULT


#define ADC_BUTTON_MAX_CHANNEL \
    CONFIG_ADC_BUTTON_MAX_CHANNEL

#define ADC_BUTTON_MAX_BUTTON \
    CONFIG_ADC_BUTTON_MAX_BUTTON_PER_CHANNEL


/*
 * Check macro
 */
#define ADC_BTN_CHECK(a, str, ret_val)                         \
    do {                                                       \
        if (!(a)) {                                            \
            ESP_LOGE(TAG, "%s(%d): %s",                       \
                     __FUNCTION__, __LINE__, str);             \
            return (ret_val);                                  \
        }                                                      \
    } while (0)


/*
 * Button voltage range
 */
typedef struct {

    uint16_t min;
    uint16_t max;

} button_data_t;


/*
 * ADC channel information
 */
typedef struct {

    adc_channel_t channel;

    uint8_t is_init;

    button_data_t btns[ADC_BUTTON_MAX_BUTTON];

    uint64_t last_time;

} btn_adc_channel_t;


/*
 * ADC button manager
 */
typedef struct {

    bool is_configured;

    adc_oneshot_unit_handle_t adc_handle;

    adc_cali_handle_t cali_handle;

    bool cali_enabled;

    btn_adc_channel_t ch[ADC_BUTTON_MAX_CHANNEL];

    uint8_t ch_num;

} adc_button_t;


static adc_button_t g_button = {0};


/*
 * ============================================================
 * Find unused channel slot
 * ============================================================
 */
static int find_unused_channel(void)
{
    for (size_t i = 0;
         i < ADC_BUTTON_MAX_CHANNEL;
         i++) {

        if (g_button.ch[i].is_init == 0) {
            return (int)i;
        }
    }

    return -1;
}


/*
 * ============================================================
 * Find channel
 * ============================================================
 */
static int find_channel(adc_channel_t channel)
{
    for (size_t i = 0;
         i < ADC_BUTTON_MAX_CHANNEL;
         i++) {

        if (g_button.ch[i].is_init &&
            g_button.ch[i].channel == channel) {

            return (int)i;
        }
    }

    return -1;
}


/*
 * ============================================================
 * Initialize ADC button
 * ============================================================
 */
esp_err_t button_adc_init(
    const button_adc_config_t *config
)
{
    ADC_BTN_CHECK(
        config != NULL,
        "Pointer of config is invalid",
        ESP_ERR_INVALID_ARG
    );


    /*
     * ESP-IDF 5.x:
     *
     * Do NOT use ADC_CHANNEL_MAX.
     *
     * Use SOC_ADC_CHANNEL_NUM().
     */
    ADC_BTN_CHECK(
        config->adc_channel <
        SOC_ADC_CHANNEL_NUM(ADC_BUTTON_ADC_UNIT),

        "channel out of range",

        ESP_ERR_NOT_SUPPORTED
    );


    ADC_BTN_CHECK(
        config->button_index <
        ADC_BUTTON_MAX_BUTTON,

        "button_index out of range",

        ESP_ERR_NOT_SUPPORTED
    );


    ADC_BTN_CHECK(
        config->max > config->min,

        "invalid button voltage range",

        ESP_ERR_INVALID_ARG
    );


    /*
     * Find existing channel
     */
    int ch_index =
        find_channel(config->adc_channel);


    /*
     * Channel already exists
     */
    if (ch_index >= 0) {

        ADC_BTN_CHECK(
            g_button.ch[ch_index]
                .btns[config->button_index]
                .max == 0,

            "The button_index has been used",

            ESP_ERR_INVALID_STATE
        );

    }

    /*
     * New channel
     */
    else {

        int unused_ch_index =
            find_unused_channel();


        ADC_BTN_CHECK(
            unused_ch_index >= 0,

            "exceed max channel number",

            ESP_ERR_INVALID_STATE
        );


        ch_index = unused_ch_index;
    }


    /*
     * ========================================================
     * Initialize ADC unit
     * ========================================================
     */
    if (!g_button.is_configured) {

        adc_oneshot_unit_init_cfg_t init_config = {

            .unit_id = ADC_BUTTON_ADC_UNIT,

            .ulp_mode = ADC_ULP_MODE_DISABLE,

        };


        esp_err_t ret =
            adc_oneshot_new_unit(
                &init_config,
                &g_button.adc_handle
            );


        ADC_BTN_CHECK(
            ret == ESP_OK,

            "Failed to initialize ADC unit",

            ret
        );


        /*
         * ====================================================
         * ADC calibration
         * ====================================================
         */
        adc_cali_curve_fitting_config_t cali_config = {

            .unit_id = ADC_BUTTON_ADC_UNIT,

            .atten = ADC_BUTTON_ATTEN,

            .bitwidth = ADC_BUTTON_BITWIDTH,

        };


        ret =
            adc_cali_create_scheme_curve_fitting(
                &cali_config,
                &g_button.cali_handle
            );


        if (ret == ESP_OK) {

            g_button.cali_enabled = true;

            ESP_LOGI(
                TAG,
                "ADC calibration enabled"
            );

        }

        else {

            g_button.cali_enabled = false;

            ESP_LOGW(
                TAG,
                "ADC calibration unavailable"
            );
        }


        g_button.is_configured = true;
    }


    /*
     * ========================================================
     * Configure ADC channel
     * ========================================================
     */
    if (!g_button.ch[ch_index].is_init) {

        adc_oneshot_chan_cfg_t config_chan = {

            .atten = ADC_BUTTON_ATTEN,

            .bitwidth = ADC_BUTTON_BITWIDTH,

        };


        esp_err_t ret =
            adc_oneshot_config_channel(

                g_button.adc_handle,

                config->adc_channel,

                &config_chan
            );


        ADC_BTN_CHECK(
            ret == ESP_OK,

            "Failed to configure ADC channel",

            ret
        );


        g_button.ch[ch_index].channel =
            config->adc_channel;


        g_button.ch[ch_index].is_init = 1;


        g_button.ch[ch_index].last_time = 0;
    }


    /*
     * ========================================================
     * Store button voltage range
     * ========================================================
     */
    g_button.ch[ch_index]
        .btns[config->button_index]
        .min = config->min;


    g_button.ch[ch_index]
        .btns[config->button_index]
        .max = config->max;


    /*
     * Count only when a new button is added
     */
    g_button.ch_num++;


    ESP_LOGI(
        TAG,
        "ADC button initialized: channel=%d index=%d min=%d max=%d",

        config->adc_channel,

        config->button_index,

        config->min,

        config->max
    );


    return ESP_OK;
}


/*
 * ============================================================
 * Deinitialize ADC button
 * ============================================================
 */
esp_err_t button_adc_deinit(
    adc_channel_t channel,
    int button_index
)
{
    ADC_BTN_CHECK(
        channel <
        SOC_ADC_CHANNEL_NUM(ADC_BUTTON_ADC_UNIT),

        "channel out of range",

        ESP_ERR_INVALID_ARG
    );


    ADC_BTN_CHECK(
        button_index >= 0 &&
        button_index < ADC_BUTTON_MAX_BUTTON,

        "button_index out of range",

        ESP_ERR_INVALID_ARG
    );


    int ch_index =
        find_channel(channel);


    ADC_BTN_CHECK(
        ch_index >= 0,

        "can't find the channel",

        ESP_ERR_INVALID_ARG
    );


    /*
     * Remove button
     */
    g_button.ch[ch_index]
        .btns[button_index]
        .max = 0;


    g_button.ch[ch_index]
        .btns[button_index]
        .min = 0;


    /*
     * ========================================================
     * Check if channel has any buttons left
     * ========================================================
     */
    uint8_t unused_button = 0;


    for (size_t i = 0;
         i < ADC_BUTTON_MAX_BUTTON;
         i++) {

        if (g_button.ch[ch_index]
                .btns[i]
                .max == 0) {

            unused_button++;
        }
    }


    /*
     * All buttons on this channel removed
     */
    if (unused_button ==
            ADC_BUTTON_MAX_BUTTON &&

        g_button.ch[ch_index].is_init) {

        g_button.ch[ch_index].is_init = 0;

        g_button.ch[ch_index].channel =
            (adc_channel_t)
            SOC_ADC_CHANNEL_NUM(ADC_BUTTON_ADC_UNIT);


        ESP_LOGD(
            TAG,
            "All buttons unused on channel %d",
            channel
        );
    }


    /*
     * ========================================================
     * Check ADC channel usage
     * ========================================================
     */
    uint8_t unused_ch = 0;


    for (size_t i = 0;
         i < ADC_BUTTON_MAX_CHANNEL;
         i++) {

        if (g_button.ch[i].is_init == 0) {
            unused_ch++;
        }
    }


    /*
     * All channels unused
     */
    if (unused_ch ==
            ADC_BUTTON_MAX_CHANNEL &&

        g_button.is_configured) {


        /*
         * Delete calibration
         */
        if (g_button.cali_enabled) {

            adc_cali_delete_scheme_curve_fitting(
                g_button.cali_handle
            );

            g_button.cali_handle = NULL;

            g_button.cali_enabled = false;
        }


        /*
         * Delete ADC unit
         */
        if (g_button.adc_handle != NULL) {

            adc_oneshot_del_unit(
                g_button.adc_handle
            );

            g_button.adc_handle = NULL;
        }


        memset(
            &g_button,
            0,
            sizeof(adc_button_t)
        );


        ESP_LOGD(
            TAG,
            "All channels unused, ADC deinitialized"
        );
    }


    return ESP_OK;
}


/*
 * ============================================================
 * Read ADC voltage
 * ============================================================
 */
static uint32_t get_adc_voltage(
    adc_channel_t channel
)
{
    int adc_reading = 0;

    int total = 0;


    /*
     * Multisampling
     */
    for (int i = 0;
         i < NO_OF_SAMPLES;
         i++) {

        int raw = 0;


        esp_err_t ret =
            adc_oneshot_read(
                g_button.adc_handle,

                channel,

                &raw
            );


        if (ret != ESP_OK) {

            ESP_LOGE(
                TAG,

                "ADC read failed: %s",

                esp_err_to_name(ret)
            );


            return 0;
        }


        total += raw;
    }


    /*
     * Average
     */
    adc_reading =
        total / NO_OF_SAMPLES;


    /*
     * ========================================================
     * Convert ADC raw -> mV
     * ========================================================
     */
    uint32_t voltage = 0;


    if (g_button.cali_enabled) {

        int voltage_mv = 0;


        esp_err_t ret =
            adc_cali_raw_to_voltage(

                g_button.cali_handle,

                adc_reading,

                &voltage_mv
            );


        if (ret == ESP_OK) {

            voltage =
                (uint32_t)voltage_mv;
        }

        else {

            ESP_LOGW(
                TAG,

                "ADC calibration failed"
            );


            /*
             * Fallback
             */
            voltage =
                (uint32_t)adc_reading;
        }
    }

    else {

        /*
         * No calibration
         */
        voltage =
            (uint32_t)adc_reading;
    }


    ESP_LOGV(
        TAG,

        "Raw: %d\tVoltage: %lu mV",

        adc_reading,

        (unsigned long)voltage
    );


    return voltage;
}


/*
 * ============================================================
 * Get ADC button level
 * ============================================================
 */
uint8_t button_adc_get_key_level(
    void *button_index
)
{
    static uint16_t vol = 0;


    /*
     * Extract channel and button index
     */
    uint32_t ch =
        ADC_BUTTON_SPLIT_CHANNEL(
            button_index
        );


    uint32_t index =
        ADC_BUTTON_SPLIT_INDEX(
            button_index
        );


    /*
     * Validate channel
     */
    ADC_BTN_CHECK(
        ch <
        SOC_ADC_CHANNEL_NUM(ADC_BUTTON_ADC_UNIT),

        "channel out of range",

        0
    );


    /*
     * Validate button index
     */
    ADC_BTN_CHECK(
        index <
        ADC_BUTTON_MAX_BUTTON,

        "button_index out of range",

        0
    );


    /*
     * Find channel
     */
    int ch_index =
        find_channel(
            (adc_channel_t)ch
        );


    ADC_BTN_CHECK(
        ch_index >= 0,

        "The button_index is not init",

        0
    );


    /*
     * ========================================================
     * Read ADC every 1 ms
     * ========================================================
     */
    uint64_t now =
        esp_timer_get_time();


    if ((now -
         g_button.ch[ch_index].last_time) > 1000) {


        vol =
            (uint16_t)get_adc_voltage(
                (adc_channel_t)ch
            );


        g_button.ch[ch_index].last_time =
            now;
    }


    /*
     * ========================================================
     * Check button voltage range
     * ========================================================
     */
    if (
        vol <=
            g_button.ch[ch_index]
                .btns[index]
                .max

        &&

        vol >
            g_button.ch[ch_index]
                .btns[index]
                .min
    ) {

        return 1;
    }


    return 0;
}