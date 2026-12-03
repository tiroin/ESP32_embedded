/* ESP32-C3 HTTPS Light Control
 *
 * ESP-IDF 5.4.2
 *
 * Wi-Fi
 *   ↓
 * HTTPS Server
 *   ↓
 * Browser
 *   ↓
 * ON / OFF
 *   ↓
 * app_driver_set_state()
 */

#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"

#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"

#include "esp_https_server.h"

#include "app_storage.h"
#include "app_priv.h"


/* ============================================================
 * Wi-Fi configuration
 * ============================================================ */

#define LIGHT_ESP_WIFI_SSID       "Ryan"
#define LIGHT_ESP_WIFI_PASS       "quy43200411"
#define LIGHT_ESP_MAXIMUM_RETRY   5


/* ============================================================
 * Wi-Fi event bits
 * ============================================================ */

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1


/* ============================================================
 * TAG
 * ============================================================ */

static const char *TAG = "HTTPS_LIGHT";


/* ============================================================
 * Wi-Fi event group
 * ============================================================ */

static EventGroupHandle_t s_wifi_event_group = NULL;

static int s_retry_num = 0;


/* ============================================================
 * HTTPS handler prototypes
 * ============================================================ */

static esp_err_t root_get_handler(httpd_req_t *req);

static esp_err_t on_get_handler(httpd_req_t *req);

static esp_err_t off_get_handler(httpd_req_t *req);

static void https_server_start(void);


/* ============================================================
 * Wi-Fi event handler
 * ============================================================ */

static void event_handler(
        void *arg,
        esp_event_base_t event_base,
        int32_t event_id,
        void *event_data)
{
    if (event_base == WIFI_EVENT &&
        event_id == WIFI_EVENT_STA_START) {

        ESP_LOGI(TAG, "Wi-Fi started");

        esp_wifi_connect();
    }

    else if (event_base == WIFI_EVENT &&
             event_id == WIFI_EVENT_STA_DISCONNECTED) {

        if (s_retry_num < LIGHT_ESP_MAXIMUM_RETRY) {

            esp_wifi_connect();

            s_retry_num++;

            ESP_LOGI(
                TAG,
                "Retry to connect to AP (%d/%d)",
                s_retry_num,
                LIGHT_ESP_MAXIMUM_RETRY
            );
        }

        else {

            xEventGroupSetBits(
                s_wifi_event_group,
                WIFI_FAIL_BIT
            );

            ESP_LOGE(
                TAG,
                "Failed to connect to AP"
            );
        }
    }

    else if (event_base == IP_EVENT &&
             event_id == IP_EVENT_STA_GOT_IP) {

        ip_event_got_ip_t *event =
            (ip_event_got_ip_t *)event_data;

        ESP_LOGI(
            TAG,
            "Got IP: " IPSTR,
            IP2STR(&event->ip_info.ip)
        );

        s_retry_num = 0;

        xEventGroupSetBits(
            s_wifi_event_group,
            WIFI_CONNECTED_BIT
        );
    }
}


/* ============================================================
 * Wi-Fi initialization
 * ============================================================ */

static void wifi_initialize(void)
{
    ESP_LOGI(TAG, "Initializing Wi-Fi");

    s_wifi_event_group = xEventGroupCreate();

    if (s_wifi_event_group == NULL) {

        ESP_LOGE(
            TAG,
            "Failed to create Wi-Fi event group"
        );

        return;
    }


    /* Initialize TCP/IP */

    ESP_ERROR_CHECK(
        esp_netif_init()
    );


    /* Initialize default event loop */

    ESP_ERROR_CHECK(
        esp_event_loop_create_default()
    );


    /* Create default Wi-Fi station */

    esp_netif_create_default_wifi_sta();


    /* Initialize Wi-Fi */

    wifi_init_config_t cfg =
        WIFI_INIT_CONFIG_DEFAULT();

    ESP_ERROR_CHECK(
        esp_wifi_init(&cfg)
    );


    /* Register Wi-Fi event handler */

    ESP_ERROR_CHECK(
        esp_event_handler_register(
            WIFI_EVENT,
            ESP_EVENT_ANY_ID,
            &event_handler,
            NULL
        )
    );


    /* Register IP event handler */

    ESP_ERROR_CHECK(
        esp_event_handler_register(
            IP_EVENT,
            IP_EVENT_STA_GOT_IP,
            &event_handler,
            NULL
        )
    );
}


/* ============================================================
 * Wi-Fi station initialization
 * ============================================================ */

static void wifi_station_initialize(void)
{
    ESP_LOGI(
        TAG,
        "Connecting to Wi-Fi SSID: %s",
        LIGHT_ESP_WIFI_SSID
    );


    wifi_config_t wifi_config = {
        .sta = {
            .ssid = LIGHT_ESP_WIFI_SSID,

            .password = LIGHT_ESP_WIFI_PASS,

            .threshold.authmode =
                WIFI_AUTH_WPA2_PSK,

            .pmf_cfg = {
                .capable = true,
                .required = false
            },
        },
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
        "Wi-Fi station started"
    );


    /* Wait for connection */

    EventBits_t bits =
        xEventGroupWaitBits(
            s_wifi_event_group,

            WIFI_CONNECTED_BIT |
            WIFI_FAIL_BIT,

            pdFALSE,

            pdFALSE,

            portMAX_DELAY
        );


    if (bits & WIFI_CONNECTED_BIT) {

        ESP_LOGI(
            TAG,
            "Connected to AP"
        );

        ESP_LOGI(
            TAG,
            "SSID: %s",
            LIGHT_ESP_WIFI_SSID
        );
    }

    else if (bits & WIFI_FAIL_BIT) {

        ESP_LOGE(
            TAG,
            "Failed to connect to SSID: %s",
            LIGHT_ESP_WIFI_SSID
        );
    }

    else {

        ESP_LOGE(
            TAG,
            "Unexpected Wi-Fi event"
        );
    }
}


/* ============================================================
 * ROOT /
 *
 * Browser:
 *
 * https://ESP32_IP/
 *
 * ============================================================ */

static esp_err_t root_get_handler(httpd_req_t *req)
{
    const char *html =
        "<!DOCTYPE html>"

        "<html>"

        "<head>"

        "<meta charset='UTF-8'>"

        "<meta name='viewport' "
        "content='width=device-width, initial-scale=1'>"

        "<title>ESP32 Light</title>"

        "<style>"

        "body {"
        "font-family: Arial;"
        "text-align: center;"
        "margin-top: 50px;"
        "}"

        "button {"
        "font-size: 25px;"
        "padding: 15px 30px;"
        "margin: 10px;"
        "}"

        "</style>"

        "</head>"


        "<body>"

        "<h1>ESP32 Light Control</h1>"

        "<p>Control LED</p>"


        "<p>"

        "<a href='/on'>"

        "<button>ON</button>"

        "</a>"


        "<a href='/off'>"

        "<button>OFF</button>"

        "</a>"

        "</p>"


        "</body>"

        "</html>";


    httpd_resp_set_type(
        req,
        "text/html"
    );


    httpd_resp_send(
        req,
        html,
        HTTPD_RESP_USE_STRLEN
    );


    return ESP_OK;
}


/* ============================================================
 * /on
 * ============================================================ */

static esp_err_t on_get_handler(httpd_req_t *req)
{
    ESP_LOGI(
        TAG,
        "HTTP request: /on"
    );


    /* Turn light ON */

    app_driver_set_state(true);


    httpd_resp_set_type(
        req,
        "text/plain"
    );


    httpd_resp_send(
        req,
        "Light ON",
        HTTPD_RESP_USE_STRLEN
    );


    return ESP_OK;
}


/* ============================================================
 * /off
 * ============================================================ */

static esp_err_t off_get_handler(httpd_req_t *req)
{
    ESP_LOGI(
        TAG,
        "HTTP request: /off"
    );


    /* Turn light OFF */

    app_driver_set_state(false);


    httpd_resp_set_type(
        req,
        "text/plain"
    );


    httpd_resp_send(
        req,
        "Light OFF",
        HTTPD_RESP_USE_STRLEN
    );


    return ESP_OK;
}


/* ============================================================
 * HTTPS SERVER
 * ============================================================ */

static void https_server_start(void)
{
    httpd_ssl_config_t config = HTTPD_SSL_CONFIG_DEFAULT();

    extern const unsigned char cacert_pem_start[]
        asm("_binary_cacert_pem_start");

    extern const unsigned char cacert_pem_end[]
        asm("_binary_cacert_pem_end");

    extern const unsigned char prvtkey_pem_start[]
        asm("_binary_prvtkey_pem_start");

    extern const unsigned char prvtkey_pem_end[]
        asm("_binary_prvtkey_pem_end");

    config.servercert = cacert_pem_start;
    config.servercert_len =
        cacert_pem_end - cacert_pem_start;

    config.prvtkey_pem = prvtkey_pem_start;
    config.prvtkey_len =
        prvtkey_pem_end - prvtkey_pem_start;

    httpd_handle_t server = NULL;

    ESP_LOGI(TAG, "cert start = %p", cacert_pem_start);
    ESP_LOGI(TAG, "cert len   = %d", (int)(cacert_pem_end - cacert_pem_start));

    ESP_LOGI(TAG, "key start  = %p", prvtkey_pem_start);
    ESP_LOGI(TAG, "key len    = %d", (int)(prvtkey_pem_end - prvtkey_pem_start));

    ESP_ERROR_CHECK(
        httpd_ssl_start(&server, &config)
    );

    ESP_LOGI(TAG, "HTTPS server started");

    httpd_uri_t root_uri = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = root_get_handler,
        .user_ctx = NULL
    };

    httpd_uri_t on_uri = {
        .uri = "/on",
        .method = HTTP_GET,
        .handler = on_get_handler,
        .user_ctx = NULL
    };

    httpd_uri_t off_uri = {
        .uri = "/off",
        .method = HTTP_GET,
        .handler = off_get_handler,
        .user_ctx = NULL
    };

    ESP_ERROR_CHECK(
        httpd_register_uri_handler(server, &root_uri)
    );

    ESP_ERROR_CHECK(
        httpd_register_uri_handler(server, &on_uri)
    );

    ESP_ERROR_CHECK(
        httpd_register_uri_handler(server, &off_uri)
    );
}


/* ============================================================
 * APP MAIN
 * ============================================================ */

void app_main(void)
{
    esp_log_level_set("esp-tls-mbedtls", ESP_LOG_NONE);
    esp_log_level_set("esp_https_server", ESP_LOG_NONE);
    esp_log_level_set("httpd", ESP_LOG_NONE);
    ESP_LOGI(
        TAG,
        "================================"
    );

    ESP_LOGI(
        TAG,
        "ESP32-C3 HTTPS Light"
    );

    ESP_LOGI(
        TAG,
        "================================"
    );


    /* ========================================================
     * NVS
     * ======================================================== */

    ESP_LOGI(
        TAG,
        "Initializing NVS..."
    );

    app_storage_init();


    /* ========================================================
     * Application driver
     * ======================================================== */

    ESP_LOGI(
        TAG,
        "Initializing application driver..."
    );

    app_driver_init();


    /* ========================================================
     * Wi-Fi initialization
     * ======================================================== */

    ESP_LOGI(
        TAG,
        "Initializing Wi-Fi..."
    );

    wifi_initialize();


    /* ========================================================
     * Connect Wi-Fi
     * ======================================================== */

    ESP_LOGI(
        TAG,
        "Connecting to Wi-Fi..."
    );

    wifi_station_initialize();


    /* ========================================================
     * Start HTTPS server
     * ======================================================== */

    https_server_start();


    /* ========================================================
     * Main loop
     * ======================================================== */

    int i = 0;


    while (1) {

        ESP_LOGI(
            TAG,
            "[%02d] HTTPS server running",
            i++
        );


        vTaskDelay(
            pdMS_TO_TICKS(5000)
        );
    }
}