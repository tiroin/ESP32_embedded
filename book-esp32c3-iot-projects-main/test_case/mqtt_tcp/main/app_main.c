
/*
 * ESP32-C3 MQTT over TCP RGB LED Control
 *
 * ESP-IDF 5.4.2
 *
 * Wi-Fi
 *    ↓
 * MQTT over TCP
 *    ↓
 * MQTT Broker
 *    ↓
 * Topic: esp32/light
 *
 * MQTT commands:
 *    RED
 *    GREEN
 *    BLUE
 *    WHITE
 *    OFF
 *    BREATH
 *    BLINK
 *
 * Physical button:
 *    GPIO9
 *    1 press -> ON
 *    1 press -> OFF
 */

#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <math.h>

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"

#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "nvs_flash.h"

#include "driver/gpio.h"
#include "driver/ledc.h"

#include "mqtt_client.h"


/* ============================================================
 * Configuration
 * ============================================================ */

#define WIFI_SSID       "Ryan"
#define WIFI_PASSWORD   "quy43200411"

#define MQTT_BROKER_URI "mqtt://172.20.10.3:1883"
#define MQTT_TOPIC      "esp32/light"


/* ============================================================
 * RGB LED GPIO
 * ============================================================ */

#define RED_GPIO        GPIO_NUM_3
#define GREEN_GPIO      GPIO_NUM_4
#define BLUE_GPIO       GPIO_NUM_5


/* ============================================================
 * Physical Button
 * ============================================================ */

#define BUTTON_GPIO     GPIO_NUM_9


/* ============================================================
 * LEDC Configuration
 * ============================================================ */

#define LEDC_TIMER              LEDC_TIMER_0
#define LEDC_MODE               LEDC_LOW_SPEED_MODE
#define LEDC_DUTY_RES           LEDC_TIMER_10_BIT
#define LEDC_FREQUENCY          5000

#define RED_CHANNEL              LEDC_CHANNEL_0
#define GREEN_CHANNEL            LEDC_CHANNEL_1
#define BLUE_CHANNEL             LEDC_CHANNEL_2

#define MAX_DUTY                 1023


/* ============================================================
 * TAG
 * ============================================================ */

static const char *TAG = "MQTT_RGB";


/* ============================================================
 * Wi-Fi
 * ============================================================ */

static EventGroupHandle_t wifi_event_group;

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1

static int retry_count = 0;

#define MAX_RETRY 5


/* ============================================================
 * LED MODE
 * ============================================================ */

typedef enum
{
    LED_MODE_OFF = 0,
    LED_MODE_STATIC,
    LED_MODE_BREATH,
    LED_MODE_BLINK

} led_mode_t;


static volatile led_mode_t led_mode = LED_MODE_OFF;


/* ============================================================
 * RGB State
 * ============================================================ */

static bool red_state = false;
static bool green_state = false;
static bool blue_state = false;

static bool led_is_on = false;


/* ============================================================
 * Wi-Fi Event Handler
 * ============================================================ */

static void wifi_event_handler(
    void *arg,
    esp_event_base_t event_base,
    int32_t event_id,
    void *event_data)
{
    if (event_base == WIFI_EVENT &&
        event_id == WIFI_EVENT_STA_START)
    {
        ESP_LOGI(TAG, "Wi-Fi started");

        esp_wifi_connect();
    }

    else if (event_base == WIFI_EVENT &&
             event_id == WIFI_EVENT_STA_DISCONNECTED)
    {
        if (retry_count < MAX_RETRY)
        {
            esp_wifi_connect();

            retry_count++;

            ESP_LOGW(
                TAG,
                "Retry Wi-Fi (%d/%d)",
                retry_count,
                MAX_RETRY
            );
        }
        else
        {
            xEventGroupSetBits(
                wifi_event_group,
                WIFI_FAIL_BIT
            );
        }
    }

    else if (event_base == IP_EVENT &&
             event_id == IP_EVENT_STA_GOT_IP)
    {
        ip_event_got_ip_t *event =
            (ip_event_got_ip_t *)event_data;

        ESP_LOGI(
            TAG,
            "Got IP: " IPSTR,
            IP2STR(&event->ip_info.ip)
        );

        retry_count = 0;

        xEventGroupSetBits(
            wifi_event_group,
            WIFI_CONNECTED_BIT
        );
    }
}


/* ============================================================
 * Wi-Fi Initialization
 * ============================================================ */

static void wifi_init(void)
{
    ESP_LOGI(TAG, "Initializing Wi-Fi...");

    wifi_event_group = xEventGroupCreate();

    ESP_ERROR_CHECK(
        esp_netif_init()
    );

    ESP_ERROR_CHECK(
        esp_event_loop_create_default()
    );

    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg =
        WIFI_INIT_CONFIG_DEFAULT();

    ESP_ERROR_CHECK(
        esp_wifi_init(&cfg)
    );


    /* Register Wi-Fi events */

    ESP_ERROR_CHECK(
        esp_event_handler_register(
            WIFI_EVENT,
            ESP_EVENT_ANY_ID,
            wifi_event_handler,
            NULL
        )
    );


    /* Register IP event */

    ESP_ERROR_CHECK(
        esp_event_handler_register(
            IP_EVENT,
            IP_EVENT_STA_GOT_IP,
            wifi_event_handler,
            NULL
        )
    );


    /* Wi-Fi configuration */

    wifi_config_t wifi_config = {
        .sta = {
            .ssid = WIFI_SSID,
            .password = WIFI_PASSWORD,

            .threshold.authmode =
                WIFI_AUTH_WPA2_PSK,

            .pmf_cfg = {
                .capable = true,
                .required = false
            }
        }
    };


    ESP_ERROR_CHECK(
        esp_wifi_set_mode(WIFI_MODE_STA)
    );

    ESP_ERROR_CHECK(
        esp_wifi_set_config(
            WIFI_IF_STA,
            &wifi_config
        )
    );

    ESP_ERROR_CHECK(
        esp_wifi_start()
    );


    ESP_LOGI(
        TAG,
        "Connecting to Wi-Fi: %s",
        WIFI_SSID
    );


    /* Wait for Wi-Fi */

    EventBits_t bits =
        xEventGroupWaitBits(
            wifi_event_group,
            WIFI_CONNECTED_BIT |
            WIFI_FAIL_BIT,
            pdFALSE,
            pdFALSE,
            portMAX_DELAY
        );


    if (bits & WIFI_CONNECTED_BIT)
    {
        ESP_LOGI(
            TAG,
            "Wi-Fi connected"
        );
    }
    else
    {
        ESP_LOGE(
            TAG,
            "Wi-Fi connection failed"
        );
    }
}


/* ============================================================
 * LEDC Initialization
 * ============================================================ */

static void ledc_init(void)
{
    /* Timer */

    ledc_timer_config_t ledc_timer = {
        .speed_mode       = LEDC_MODE,
        .timer_num        = LEDC_TIMER,
        .duty_resolution  = LEDC_DUTY_RES,
        .freq_hz          = LEDC_FREQUENCY,
        .clk_cfg          = LEDC_AUTO_CLK
    };

    ESP_ERROR_CHECK(
        ledc_timer_config(&ledc_timer)
    );


    /* RED */

    ledc_channel_config_t red_channel = {
        .gpio_num       = RED_GPIO,
        .speed_mode     = LEDC_MODE,
        .channel        = RED_CHANNEL,
        .intr_type      = LEDC_INTR_DISABLE,
        .timer_sel      = LEDC_TIMER,
        .duty           = 0,
        .hpoint         = 0
    };

    ESP_ERROR_CHECK(
        ledc_channel_config(&red_channel)
    );


    /* GREEN */

    ledc_channel_config_t green_channel = {
        .gpio_num       = GREEN_GPIO,
        .speed_mode     = LEDC_MODE,
        .channel        = GREEN_CHANNEL,
        .intr_type      = LEDC_INTR_DISABLE,
        .timer_sel      = LEDC_TIMER,
        .duty           = 0,
        .hpoint         = 0
    };

    ESP_ERROR_CHECK(
        ledc_channel_config(&green_channel)
    );


    /* BLUE */

    ledc_channel_config_t blue_channel = {
        .gpio_num       = BLUE_GPIO,
        .speed_mode     = LEDC_MODE,
        .channel        = BLUE_CHANNEL,
        .intr_type      = LEDC_INTR_DISABLE,
        .timer_sel      = LEDC_TIMER,
        .duty           = 0,
        .hpoint         = 0
    };

    ESP_ERROR_CHECK(
        ledc_channel_config(&blue_channel)
    );


    ESP_LOGI(TAG, "LEDC initialized");
}


/* ============================================================
 * Set PWM
 * ============================================================ */

static void set_channel_duty(
    ledc_channel_t channel,
    uint32_t duty)
{
    if (duty > MAX_DUTY)
        duty = MAX_DUTY;

    ESP_ERROR_CHECK(
        ledc_set_duty(
            LEDC_MODE,
            channel,
            duty
        )
    );

    ESP_ERROR_CHECK(
        ledc_update_duty(
            LEDC_MODE,
            channel
        )
    );
}


/* ============================================================
 * Set RGB PWM
 * ============================================================ */

static void rgb_led_set_pwm(
    uint32_t red,
    uint32_t green,
    uint32_t blue)
{
    set_channel_duty(
        RED_CHANNEL,
        red
    );

    set_channel_duty(
        GREEN_CHANNEL,
        green
    );

    set_channel_duty(
        BLUE_CHANNEL,
        blue
    );
}


/* ============================================================
 * RGB Static Control
 * ============================================================ */

static void rgb_led_set(
    bool red,
    bool green,
    bool blue)
{
    red_state = red;
    green_state = green;
    blue_state = blue;

    led_is_on =
        red || green || blue;

    led_mode =
        led_is_on
        ? LED_MODE_STATIC
        : LED_MODE_OFF;


    rgb_led_set_pwm(
        red ? MAX_DUTY : 0,
        green ? MAX_DUTY : 0,
        blue ? MAX_DUTY : 0
    );
}


/* ============================================================
 * LED OFF
 * ============================================================ */

static void rgb_led_off(void)
{
    red_state = false;
    green_state = false;
    blue_state = false;

    led_is_on = false;

    led_mode = LED_MODE_OFF;

    rgb_led_set_pwm(
        0,
        0,
        0
    );
}


/* ============================================================
 * LED ON - WHITE
 * ============================================================ */

static void rgb_led_on(void)
{
    red_state = true;
    green_state = true;
    blue_state = true;

    led_is_on = true;

    led_mode = LED_MODE_STATIC;

    rgb_led_set_pwm(
        MAX_DUTY,
        MAX_DUTY,
        MAX_DUTY
    );
}


/* ============================================================
 * BREATH MODE
 * ============================================================ */

static void breath_mode(void)
{
    static int duty = 0;
    static int direction = 1;

    duty += direction * 15;

    if (duty >= MAX_DUTY)
    {
        duty = MAX_DUTY;
        direction = -1;
    }

    if (duty <= 0)
    {
        duty = 0;
        direction = 1;
    }

    rgb_led_set_pwm(
        duty,
        duty,
        duty
    );
}


/* ============================================================
 * BLINK MODE
 * ============================================================ */

static bool blink_state = false;

static void blink_mode(void)
{
    blink_state = !blink_state;

    if (blink_state)
    {
        rgb_led_set_pwm(
            MAX_DUTY,
            MAX_DUTY,
            MAX_DUTY
        );
    }
    else
    {
        rgb_led_set_pwm(
            0,
            0,
            0
        );
    }
}


/* ============================================================
 * LED Effect Task
 * ============================================================ */

static void led_effect_task(void *arg)
{
    while (1)
    {
        switch (led_mode)
        {
            case LED_MODE_BREATH:

                breath_mode();

                vTaskDelay(
                    pdMS_TO_TICKS(30)
                );

                break;


            case LED_MODE_BLINK:

                blink_mode();

                vTaskDelay(
                    pdMS_TO_TICKS(500)
                );

                break;


            case LED_MODE_STATIC:

                vTaskDelay(
                    pdMS_TO_TICKS(50)
                );

                break;


            case LED_MODE_OFF:

            default:

                vTaskDelay(
                    pdMS_TO_TICKS(50)
                );

                break;
        }
    }
}


/* ============================================================
 * Physical Button Task
 * ============================================================ */

static void button_task(void *arg)
{
    bool last_state = true;

    while (1)
    {
        bool current_state =
            gpio_get_level(BUTTON_GPIO);


        /* Detect button press
         *
         * GPIO9:
         * HIGH = released
         * LOW  = pressed
         */

        if (last_state == true &&
            current_state == false)
        {
            vTaskDelay(
                pdMS_TO_TICKS(50)
            );

            if (gpio_get_level(BUTTON_GPIO) == false)
            {
                if (led_is_on ||
                    led_mode == LED_MODE_BREATH ||
                    led_mode == LED_MODE_BLINK)
                {
                    /* Button -> OFF */

                    rgb_led_off();

                    ESP_LOGI(
                        TAG,
                        "BUTTON -> OFF"
                    );
                }
                else
                {
                    /* Button -> ON */

                    rgb_led_on();

                    ESP_LOGI(
                        TAG,
                        "BUTTON -> ON"
                    );
                }

                /* Wait until button released */

                while (
                    gpio_get_level(BUTTON_GPIO) == false
                )
                {
                    vTaskDelay(
                        pdMS_TO_TICKS(10)
                    );
                }
            }
        }

        last_state = current_state;

        vTaskDelay(
            pdMS_TO_TICKS(20)
        );
    }
}


/* ============================================================
 * Button Initialization
 * ============================================================ */

static void button_init(void)
{
    gpio_config_t button_config = {
        .pin_bit_mask =
            (1ULL << BUTTON_GPIO),

        .mode =
            GPIO_MODE_INPUT,

        .pull_up_en =
            GPIO_PULLUP_ENABLE,

        .pull_down_en =
            GPIO_PULLDOWN_DISABLE,

        .intr_type =
            GPIO_INTR_DISABLE
    };

    ESP_ERROR_CHECK(
        gpio_config(&button_config)
    );


    ESP_LOGI(
        TAG,
        "Physical button initialized"
    );

    ESP_LOGI(
        TAG,
        "BUTTON = GPIO%d",
        BUTTON_GPIO
    );
}


/* ============================================================
 * MQTT Event Handler
 * ============================================================ */

static void mqtt_event_handler(
    void *handler_args,
    esp_event_base_t base,
    int32_t event_id,
    void *event_data)
{
    esp_mqtt_event_handle_t event =
        event_data;

    esp_mqtt_client_handle_t client =
        event->client;


    switch (event_id)
    {

        /* ----------------------------------------------------
         * MQTT Connected
         * ---------------------------------------------------- */

        case MQTT_EVENT_CONNECTED:

            ESP_LOGI(
                TAG,
                "MQTT connected"
            );

            ESP_LOGI(
                TAG,
                "Broker: %s",
                MQTT_BROKER_URI
            );


            int msg_id =
                esp_mqtt_client_subscribe(
                    client,
                    MQTT_TOPIC,
                    0
                );

            ESP_LOGI(
                TAG,
                "Subscribe sent, msg_id=%d",
                msg_id
            );

            break;


        /* ----------------------------------------------------
         * MQTT Disconnected
         * ---------------------------------------------------- */

        case MQTT_EVENT_DISCONNECTED:

            ESP_LOGW(
                TAG,
                "MQTT disconnected"
            );

            break;


        /* ----------------------------------------------------
         * MQTT Data
         * ---------------------------------------------------- */

        case MQTT_EVENT_DATA:

            ESP_LOGI(
                TAG,
                "MQTT message received"
            );


            printf(
                "TOPIC=%.*s\n",
                event->topic_len,
                event->topic
            );


            printf(
                "DATA=%.*s\n",
                event->data_len,
                event->data
            );


            /* Check topic */

            if (event->topic_len ==
                    strlen(MQTT_TOPIC) &&

                strncmp(
                    event->topic,
                    MQTT_TOPIC,
                    event->topic_len
                ) == 0)
            {

                /* --------------------------------------------
                 * RED
                 * -------------------------------------------- */

                if (
                    event->data_len == 3 &&
                    strncmp(
                        event->data,
                        "RED",
                        3
                    ) == 0
                )
                {
                    rgb_led_set(
                        true,
                        false,
                        false
                    );

                    ESP_LOGI(
                        TAG,
                        "RGB -> RED"
                    );
                }


                /* --------------------------------------------
                 * GREEN
                 * -------------------------------------------- */

                else if (
                    event->data_len == 5 &&
                    strncmp(
                        event->data,
                        "GREEN",
                        5
                    ) == 0
                )
                {
                    rgb_led_set(
                        false,
                        true,
                        false
                    );

                    ESP_LOGI(
                        TAG,
                        "RGB -> GREEN"
                    );
                }


                /* --------------------------------------------
                 * BLUE
                 * -------------------------------------------- */

                else if (
                    event->data_len == 4 &&
                    strncmp(
                        event->data,
                        "BLUE",
                        4
                    ) == 0
                )
                {
                    rgb_led_set(
                        false,
                        false,
                        true
                    );

                    ESP_LOGI(
                        TAG,
                        "RGB -> BLUE"
                    );
                }


                /* --------------------------------------------
                 * WHITE
                 * -------------------------------------------- */

                else if (
                    event->data_len == 5 &&
                    strncmp(
                        event->data,
                        "WHITE",
                        5
                    ) == 0
                )
                {
                    rgb_led_on();

                    ESP_LOGI(
                        TAG,
                        "RGB -> WHITE"
                    );
                }


                /* --------------------------------------------
                 * OFF
                 * -------------------------------------------- */

                else if (
                    event->data_len == 3 &&
                    strncmp(
                        event->data,
                        "OFF",
                        3
                    ) == 0
                )
                {
                    rgb_led_off();

                    ESP_LOGI(
                        TAG,
                        "RGB -> OFF"
                    );
                }


                /* --------------------------------------------
                 * BREATH
                 * -------------------------------------------- */

                else if (
    event->data_len == 6 &&
    strncmp(
        event->data,
        "BREATH",
        6
    ) == 0
)
{
    led_mode = LED_MODE_BREATH;
    led_is_on = true;

    ESP_LOGI(
        TAG,
        "RGB -> BREATH"
    );
}


                /* --------------------------------------------
                 * BLINK
                 * -------------------------------------------- */

                else if (
                    event->data_len == 5 &&
                    strncmp(
                        event->data,
                        "BLINK",
                        5
                    ) == 0
                )
                {
                    blink_state = false;

                    led_mode = LED_MODE_BLINK;
                    led_is_on = true;

                    ESP_LOGI(
                        TAG,
                        "RGB -> BLINK"
                    );
                }


                /* --------------------------------------------
                 * Unknown command
                 * -------------------------------------------- */

                else
                {
                    ESP_LOGW(
                        TAG,
                        "Unknown command: %.*s",
                        event->data_len,
                        event->data
                    );
                }
            }

            break;


        /* ----------------------------------------------------
         * MQTT Subscribed
         * ---------------------------------------------------- */

        case MQTT_EVENT_SUBSCRIBED:

            ESP_LOGI(
                TAG,
                "MQTT subscribed, msg_id=%d",
                event->msg_id
            );

            break;


        /* ----------------------------------------------------
         * MQTT Published
         * ---------------------------------------------------- */

        case MQTT_EVENT_PUBLISHED:

            ESP_LOGI(
                TAG,
                "MQTT published, msg_id=%d",
                event->msg_id
            );

            break;


        /* ----------------------------------------------------
         * MQTT Error
         * ---------------------------------------------------- */

        case MQTT_EVENT_ERROR:

            ESP_LOGE(
                TAG,
                "MQTT error"
            );

            break;


        default:

            ESP_LOGI(
                TAG,
                "MQTT event id: %ld",
                event_id
            );

            break;
    }
}


/* ============================================================
 * MQTT Start
 * ============================================================ */

static void mqtt_start(void)
{
    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri =
            MQTT_BROKER_URI,
    };


    esp_mqtt_client_handle_t client =
        esp_mqtt_client_init(
            &mqtt_cfg
        );


    if (client == NULL)
    {
        ESP_LOGE(
            TAG,
            "Failed to create MQTT client"
        );

        return;
    }


    ESP_ERROR_CHECK(
        esp_mqtt_client_register_event(
            client,
            ESP_EVENT_ANY_ID,
            mqtt_event_handler,
            NULL
        )
    );


    ESP_ERROR_CHECK(
        esp_mqtt_client_start(
            client
        )
    );


    ESP_LOGI(
        TAG,
        "MQTT client started"
    );
}


/* ============================================================
 * Main
 * ============================================================ */

void app_main(void)
{
    ESP_LOGI(
        TAG,
        "================================"
    );

    ESP_LOGI(
        TAG,
        "ESP32-C3 MQTT RGB Light"
    );

    ESP_LOGI(
        TAG,
        "================================"
    );


    /* --------------------------------------------------------
     * NVS
     * -------------------------------------------------------- */

    esp_err_t ret =
        nvs_flash_init();

    if (
        ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        ret == ESP_ERR_NVS_NEW_VERSION_FOUND
    )
    {
        ESP_ERROR_CHECK(
            nvs_flash_erase()
        );

        ret = nvs_flash_init();
    }

    ESP_ERROR_CHECK(ret);


    /* --------------------------------------------------------
     * LEDC
     * -------------------------------------------------------- */

    ledc_init();


    /* --------------------------------------------------------
     * Button
     * -------------------------------------------------------- */

    button_init();


    /* --------------------------------------------------------
     * Start LED effect task
     * -------------------------------------------------------- */

    xTaskCreate(
        led_effect_task,
        "led_effect_task",
        2048,
        NULL,
        5,
        NULL
    );


    /* --------------------------------------------------------
     * Start button task
     * -------------------------------------------------------- */

    xTaskCreate(
        button_task,
        "button_task",
        2048,
        NULL,
        5,
        NULL
    );


    /* --------------------------------------------------------
     * Initial LED = OFF
     * -------------------------------------------------------- */

    rgb_led_off();


    /* --------------------------------------------------------
     * Wi-Fi
     * -------------------------------------------------------- */

    wifi_init();


    /* --------------------------------------------------------
     * MQTT
     * -------------------------------------------------------- */

    mqtt_start();


    ESP_LOGI(
        TAG,
        "Application started"
    );
}

