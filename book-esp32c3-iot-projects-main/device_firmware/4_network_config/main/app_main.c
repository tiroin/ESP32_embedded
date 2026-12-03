
/* ESP32-C3 Light Example

   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, software
   distributed under the License is distributed on an "AS IS" BASIS,
   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
*/

#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <stdlib.h>
#include <inttypes.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"

#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_err.h"
#include "esp_netif.h"

#include "nvs_flash.h"

#include "lwip/sockets.h"
#include "lwip/err.h"
#include "lwip/sys.h"

#include "esp_http_server.h"

#include "network_provisioning/manager.h"
#include "network_provisioning/scheme_ble.h"

#include "qrcode.h"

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
 * Provisioning QR configuration
 * ============================================================ */

#define PROV_QR_VERSION     "v1"
#define PROV_TRANSPORT_BLE  "ble"

#define QRCODE_BASE_URL \
    "https://espressif.github.io/esp-jumpstart/qrcode.html"


/* ============================================================
 * TAG
 * ============================================================ */

static const char *TAG = "wifi station";


/* ============================================================
 * Global Wi-Fi state
 * ============================================================ */

static EventGroupHandle_t s_wifi_event_group = NULL;

static int s_retry_num = 0;


/* ============================================================
 * HTTP Web Server
 * ============================================================ */

static httpd_handle_t server = NULL;




static void get_device_service_name(
        char *service_name,
        size_t max)
{
    uint8_t eth_mac[6];

    const char *ssid_prefix = "PROV_";

    ESP_ERROR_CHECK(
        esp_wifi_get_mac(
            WIFI_IF_STA,
            eth_mac
        )
    );

    snprintf(
        service_name,
        max,
        "%s%02X%02X%02X",
        ssid_prefix,
        eth_mac[3],
        eth_mac[4],
        eth_mac[5]
    );
}




static esp_err_t custom_prov_data_handler(
        uint32_t session_id,
        const uint8_t *inbuf,
        ssize_t inlen,
        uint8_t **outbuf,
        ssize_t *outlen,
        void *priv_data)
{
    if (inbuf != NULL) {

        ESP_LOGI(
            TAG,
            "Received custom provisioning data: %.*s",
            (int)inlen,
            (const char *)inbuf
        );
    }

    const char response[] = "SUCCESS";

    *outbuf = (uint8_t *)strdup(response);

    if (*outbuf == NULL) {

        ESP_LOGE(
            TAG,
            "Failed to allocate memory for provisioning response"
        );

        return ESP_ERR_NO_MEM;
    }

    *outlen = strlen(response) + 1;

    return ESP_OK;
}




static void wifi_prov_print_qr(
        const char *name,
        const char *pop,
        const char *transport)
{
    if (name == NULL || transport == NULL) {

        ESP_LOGW(
            TAG,
            "Cannot generate QR code payload"
        );

        return;
    }

    char payload[256] = {0};

    if (pop != NULL) {

        snprintf(
            payload,
            sizeof(payload),
            "{\"ver\":\"%s\",\"name\":\"%s\","
            "\"pop\":\"%s\",\"transport\":\"%s\"}",
            PROV_QR_VERSION,
            name,
            pop,
            transport
        );

    } else {

        snprintf(
            payload,
            sizeof(payload),
            "{\"ver\":\"%s\",\"name\":\"%s\","
            "\"transport\":\"%s\"}",
            PROV_QR_VERSION,
            name,
            transport
        );
    }

    ESP_LOGI(
        TAG,
        "Scan this QR code using the provisioning application"
    );

    esp_qrcode_config_t cfg =
        ESP_QRCODE_CONFIG_DEFAULT();

    esp_qrcode_generate(
        &cfg,
        payload
    );

    ESP_LOGI(
        TAG,
        "If QR code is not visible, copy paste this URL:"
    );

    ESP_LOGI(
        TAG,
        "%s?data=%s",
        QRCODE_BASE_URL,
        payload
    );
}




static esp_err_t web_root_handler(httpd_req_t *req)
{
    const char *response =
        "<!DOCTYPE html>"

        "<html>"

        "<head>"

        "<meta charset='UTF-8'>"

        "<meta name='viewport' "
        "content='width=device-width,initial-scale=1'>"

        "<title>ESP32-C3 LED Control</title>"

        "<style>"

        "body{"
        "font-family:Arial;"
        "text-align:center;"
        "margin:20px;"
        "background:#f2f2f2;"
        "}"

        "h1{"
        "margin-bottom:25px;"
        "}"

        "h2{"
        "margin-top:25px;"
        "}"

        ".section{"
        "background:white;"
        "padding:15px;"
        "margin:15px auto;"
        "max-width:500px;"
        "border-radius:12px;"
        "box-shadow:0 2px 8px rgba(0,0,0,0.15);"
        "}"

        "button{"
        "font-size:20px;"
        "padding:12px 22px;"
        "margin:5px;"
        "border:none;"
        "border-radius:8px;"
        "cursor:pointer;"
        "}"

        ".power{"
        "font-size:22px;"
        "}"

        "#status{"
        "font-size:20px;"
        "font-weight:bold;"
        "margin:20px;"
        "}"

        "</style>"

        "<script>"

        "function sendCommand(url){"

        "fetch(url)"

        ".then(response => response.text())"

        ".then(data => {"

        "document.getElementById('status').innerText=data;"

        "})"

        ".catch(error => {"

        "document.getElementById('status').innerText='ERROR';"

        "});"

        "}"

        "</script>"

        "</head>"

        "<body>"

        "<h1>ESP32-C3 LED Control</h1>"

        "<div id='status'>Ready</div>"



        "<div class='section'>"

        "<h2>Power</h2>"

        "<button class='power' "
        "onclick=\"sendCommand('/on')\">"
        "ON"
        "</button>"

        "<button class='power' "
        "onclick=\"sendCommand('/off')\">"
        "OFF"
        "</button>"

        "<button class='power' "
        "onclick=\"sendCommand('/toggle')\">"
        "TOGGLE"
        "</button>"

        "</div>"


        /* ====================================================
         * RGB Color
         * ==================================================== */

        "<div class='section'>"

        "<h2>RGB Color</h2>"

        "<button "
        "onclick=\"sendCommand('/red')\">"
        "RED"
        "</button>"

        "<button "
        "onclick=\"sendCommand('/green')\">"
        "GREEN"
        "</button>"

        "<button "
        "onclick=\"sendCommand('/blue')\">"
        "BLUE"
        "</button>"

        "<button "
        "onclick=\"sendCommand('/white')\">"
        "WHITE"
        "</button>"

        "</div>"



        "<div class='section'>"

        "<h2>Breath</h2>"

        "<button "
        "onclick=\"sendCommand('/breath_red')\">"
        "BREATH RED"
        "</button>"

        "<button "
        "onclick=\"sendCommand('/breath_green')\">"
        "BREATH GREEN"
        "</button>"

        "<button "
        "onclick=\"sendCommand('/breath_blue')\">"
        "BREATH BLUE"
        "</button>"

        "<button "
        "onclick=\"sendCommand('/breath_white')\">"
        "BREATH WHITE"
        "</button>"

        "<br>"

        "<button "
        "onclick=\"sendCommand('/breath_stop')\">"
        "STOP BREATH"
        "</button>"

        "</div>"


        "</body>"

        "</html>";


    httpd_resp_set_type(
        req,
        "text/html"
    );

    httpd_resp_send(
        req,
        response,
        HTTPD_RESP_USE_STRLEN
    );

    return ESP_OK;
}


/* ============================================================
 * HTTP GET /on
 * ============================================================ */

static esp_err_t led_on_handler(httpd_req_t *req)
{
    esp_err_t ret;

    ret = app_driver_set_state(true);

    if (ret != ESP_OK) {

        ESP_LOGE(
            TAG,
            "Failed to turn LED ON: %s",
            esp_err_to_name(ret)
        );

        httpd_resp_send_err(
            req,
            HTTPD_500_INTERNAL_SERVER_ERROR,
            "Failed to turn LED ON"
        );

        return ESP_FAIL;
    }

    httpd_resp_set_type(
        req,
        "text/plain"
    );

    httpd_resp_send(
        req,
        "LED ON",
        HTTPD_RESP_USE_STRLEN
    );

    ESP_LOGI(
        TAG,
        "HTTP: LED ON"
    );

    return ESP_OK;
}


/* ============================================================
 * HTTP GET /off
 * ============================================================ */

static esp_err_t led_off_handler(httpd_req_t *req)
{
    esp_err_t ret;

    ret = app_driver_set_state(false);

    if (ret != ESP_OK) {

        ESP_LOGE(
            TAG,
            "Failed to turn LED OFF: %s",
            esp_err_to_name(ret)
        );

        httpd_resp_send_err(
            req,
            HTTPD_500_INTERNAL_SERVER_ERROR,
            "Failed to turn LED OFF"
        );

        return ESP_FAIL;
    }

    httpd_resp_set_type(
        req,
        "text/plain"
    );

    httpd_resp_send(
        req,
        "LED OFF",
        HTTPD_RESP_USE_STRLEN
    );

    ESP_LOGI(
        TAG,
        "HTTP: LED OFF"
    );

    return ESP_OK;
}


/* ============================================================
 * HTTP GET /toggle
 * ============================================================ */

static esp_err_t led_toggle_handler(httpd_req_t *req)
{
    esp_err_t ret;

    ret = app_driver_toggle();

    if (ret != ESP_OK) {

        ESP_LOGE(
            TAG,
            "Failed to toggle LED: %s",
            esp_err_to_name(ret)
        );

        httpd_resp_send_err(
            req,
            HTTPD_500_INTERNAL_SERVER_ERROR,
            "Failed to toggle LED"
        );

        return ESP_FAIL;
    }

    bool state = app_driver_get_state();

    const char *response =
        state ? "LED ON" : "LED OFF";

    httpd_resp_set_type(
        req,
        "text/plain"
    );

    httpd_resp_send(
        req,
        response,
        HTTPD_RESP_USE_STRLEN
    );

    ESP_LOGI(
        TAG,
        "HTTP: LED %s",
        state ? "ON" : "OFF"
    );

    return ESP_OK;
}


/* ============================================================
 * HTTP GET /red
 * Set RGB = RED
 * ============================================================ */

static esp_err_t led_red_handler(httpd_req_t *req)
{
    esp_err_t ret;

    ret = app_driver_set_rgb(
        255,
        0,
        0
    );

    if (ret != ESP_OK) {

        httpd_resp_send_err(
            req,
            HTTPD_500_INTERNAL_SERVER_ERROR,
            "Failed to set RED"
        );

        return ESP_FAIL;
    }

    httpd_resp_set_type(
        req,
        "text/plain"
    );

    httpd_resp_send(
        req,
        "RGB = RED",
        HTTPD_RESP_USE_STRLEN
    );

    ESP_LOGI(
        TAG,
        "HTTP: RGB RED"
    );

    return ESP_OK;
}


/* ============================================================
 * HTTP GET /green
 * Set RGB = GREEN
 * ============================================================ */

static esp_err_t led_green_handler(httpd_req_t *req)
{
    esp_err_t ret;

    ret = app_driver_set_rgb(
        0,
        255,
        0
    );

    if (ret != ESP_OK) {

        httpd_resp_send_err(
            req,
            HTTPD_500_INTERNAL_SERVER_ERROR,
            "Failed to set GREEN"
        );

        return ESP_FAIL;
    }

    httpd_resp_set_type(
        req,
        "text/plain"
    );

    httpd_resp_send(
        req,
        "RGB = GREEN",
        HTTPD_RESP_USE_STRLEN
    );

    ESP_LOGI(
        TAG,
        "HTTP: RGB GREEN"
    );

    return ESP_OK;
}


/* ============================================================
 * HTTP GET /blue
 * Set RGB = BLUE
 * ============================================================ */

static esp_err_t led_blue_handler(httpd_req_t *req)
{
    esp_err_t ret;

    ret = app_driver_set_rgb(
        0,
        0,
        255
    );

    if (ret != ESP_OK) {

        httpd_resp_send_err(
            req,
            HTTPD_500_INTERNAL_SERVER_ERROR,
            "Failed to set BLUE"
        );

        return ESP_FAIL;
    }

    httpd_resp_set_type(
        req,
        "text/plain"
    );

    httpd_resp_send(
        req,
        "RGB = BLUE",
        HTTPD_RESP_USE_STRLEN
    );

    ESP_LOGI(
        TAG,
        "HTTP: RGB BLUE"
    );

    return ESP_OK;
}


/* ============================================================
 * HTTP GET /white
 * Set RGB = WHITE
 * ============================================================ */

static esp_err_t led_white_handler(httpd_req_t *req)
{
    esp_err_t ret;

    ret = app_driver_set_white();

    if (ret != ESP_OK) {

        ESP_LOGE(
            TAG,
            "Failed to set WHITE: %s",
            esp_err_to_name(ret)
        );

        httpd_resp_send_err(
            req,
            HTTPD_500_INTERNAL_SERVER_ERROR,
            "Failed to set WHITE"
        );

        return ESP_FAIL;
    }

    httpd_resp_set_type(
        req,
        "text/plain"
    );

    httpd_resp_send(
        req,
        "RGB = WHITE",
        HTTPD_RESP_USE_STRLEN
    );

    ESP_LOGI(
        TAG,
        "HTTP: RGB WHITE"
    );

    return ESP_OK;
}


/* ============================================================
 * HTTP GET /breath_red
 * ============================================================ */

static esp_err_t led_breath_red_handler(httpd_req_t *req)
{
    esp_err_t ret;

    ret = app_driver_breath_start(
        255,
        0,
        0
    );

    if (ret != ESP_OK) {

        httpd_resp_send_err(
            req,
            HTTPD_500_INTERNAL_SERVER_ERROR,
            "Failed to start RED breath"
        );

        return ESP_FAIL;
    }

    httpd_resp_set_type(
        req,
        "text/plain"
    );

    httpd_resp_send(
        req,
        "BREATH RED",
        HTTPD_RESP_USE_STRLEN
    );

    ESP_LOGI(
        TAG,
        "HTTP: BREATH RED"
    );

    return ESP_OK;
}


/* ============================================================
 * HTTP GET /breath_green
 * ============================================================ */

static esp_err_t led_breath_green_handler(httpd_req_t *req)
{
    esp_err_t ret;

    ret = app_driver_breath_start(
        0,
        255,
        0
    );

    if (ret != ESP_OK) {

        httpd_resp_send_err(
            req,
            HTTPD_500_INTERNAL_SERVER_ERROR,
            "Failed to start GREEN breath"
        );

        return ESP_FAIL;
    }

    httpd_resp_set_type(
        req,
        "text/plain"
    );

    httpd_resp_send(
        req,
        "BREATH GREEN",
        HTTPD_RESP_USE_STRLEN
    );

    ESP_LOGI(
        TAG,
        "HTTP: BREATH GREEN"
    );

    return ESP_OK;
}


/* ============================================================
 * HTTP GET /breath_blue
 * ============================================================ */

static esp_err_t led_breath_blue_handler(httpd_req_t *req)
{
    esp_err_t ret;

    ret = app_driver_breath_start(
        0,
        0,
        255
    );

    if (ret != ESP_OK) {

        httpd_resp_send_err(
            req,
            HTTPD_500_INTERNAL_SERVER_ERROR,
            "Failed to start BLUE breath"
        );

        return ESP_FAIL;
    }

    httpd_resp_set_type(
        req,
        "text/plain"
    );

    httpd_resp_send(
        req,
        "BREATH BLUE",
        HTTPD_RESP_USE_STRLEN
    );

    ESP_LOGI(
        TAG,
        "HTTP: BREATH BLUE"
    );

    return ESP_OK;
}


/* ============================================================
 * HTTP GET /breath_white
 * ============================================================ */

static esp_err_t led_breath_white_handler(httpd_req_t *req)
{
    esp_err_t ret;

    ret = app_driver_breath_white_start();

    if (ret != ESP_OK) {

        ESP_LOGE(
            TAG,
            "Failed to start WHITE breath: %s",
            esp_err_to_name(ret)
        );

        httpd_resp_send_err(
            req,
            HTTPD_500_INTERNAL_SERVER_ERROR,
            "Failed to start WHITE breath"
        );

        return ESP_FAIL;
    }

    httpd_resp_set_type(
        req,
        "text/plain"
    );

    httpd_resp_send(
        req,
        "BREATH WHITE",
        HTTPD_RESP_USE_STRLEN
    );

    ESP_LOGI(
        TAG,
        "HTTP: BREATH WHITE"
    );

    return ESP_OK;
}


/* ============================================================
 * HTTP GET /breath_stop
 * ============================================================ */

static esp_err_t led_breath_stop_handler(httpd_req_t *req)
{
    esp_err_t ret;

    ret = app_driver_breath_stop();

    if (ret != ESP_OK) {

        httpd_resp_send_err(
            req,
            HTTPD_500_INTERNAL_SERVER_ERROR,
            "Failed to stop breath"
        );

        return ESP_FAIL;
    }

    httpd_resp_set_type(
        req,
        "text/plain"
    );

    httpd_resp_send(
        req,
        "BREATH STOP",
        HTTPD_RESP_USE_STRLEN
    );

    ESP_LOGI(
        TAG,
        "HTTP: BREATH STOP"
    );

    return ESP_OK;
}


/* ============================================================
 * Start HTTP Web Server
 * ============================================================ */

static void start_webserver(void)
{
    /* --------------------------------------------------------
     * Prevent duplicate server
     * -------------------------------------------------------- */

    if (server != NULL) {

        ESP_LOGI(
            TAG,
            "HTTP server already running"
        );

        return;
    }


    /* --------------------------------------------------------
     * HTTP configuration
     * -------------------------------------------------------- */

    httpd_config_t config =
        HTTPD_DEFAULT_CONFIG();

    config.server_port = 80;

    /*
     * URI:
     *
     * /
     * /on
     * /off
     * /toggle
     * /red
     * /green
     * /blue
     * /white
     * /breath_red
     * /breath_green
     * /breath_blue
     * /breath_white
     * /breath_stop
     *
     * = 13 URI
     */

    config.max_uri_handlers = 25;


    /* --------------------------------------------------------
     * Start server
     * -------------------------------------------------------- */

    esp_err_t ret =
        httpd_start(
            &server,
            &config
        );

    if (ret != ESP_OK) {

        ESP_LOGE(
            TAG,
            "Failed to start HTTP server: %s",
            esp_err_to_name(ret)
        );

        server = NULL;

        return;
    }


    /* ========================================================
     * /
     * ======================================================== */

    httpd_uri_t root_uri = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = web_root_handler,
        .user_ctx = NULL
    };

    ESP_ERROR_CHECK(
        httpd_register_uri_handler(
            server,
            &root_uri
        )
    );


    /* ========================================================
     * /on
     * ======================================================== */

    httpd_uri_t on_uri = {
        .uri = "/on",
        .method = HTTP_GET,
        .handler = led_on_handler,
        .user_ctx = NULL
    };

    ESP_ERROR_CHECK(
        httpd_register_uri_handler(
            server,
            &on_uri
        )
    );


    /* ========================================================
     * /off
     * ======================================================== */

    httpd_uri_t off_uri = {
        .uri = "/off",
        .method = HTTP_GET,
        .handler = led_off_handler,
        .user_ctx = NULL
    };

    ESP_ERROR_CHECK(
        httpd_register_uri_handler(
            server,
            &off_uri
        )
    );


    /* ========================================================
     * /toggle
     * ======================================================== */

    httpd_uri_t toggle_uri = {
        .uri = "/toggle",
        .method = HTTP_GET,
        .handler = led_toggle_handler,
        .user_ctx = NULL
    };

    ESP_ERROR_CHECK(
        httpd_register_uri_handler(
            server,
            &toggle_uri
        )
    );


    /* ========================================================
     * /red
     * ======================================================== */

    httpd_uri_t red_uri = {
        .uri = "/red",
        .method = HTTP_GET,
        .handler = led_red_handler,
        .user_ctx = NULL
    };

    ESP_ERROR_CHECK(
        httpd_register_uri_handler(
            server,
            &red_uri
        )
    );


    /* ========================================================
     * /green
     * ======================================================== */

    httpd_uri_t green_uri = {
        .uri = "/green",
        .method = HTTP_GET,
        .handler = led_green_handler,
        .user_ctx = NULL
    };

    ESP_ERROR_CHECK(
        httpd_register_uri_handler(
            server,
            &green_uri
        )
    );


    /* ========================================================
     * /blue
     * ======================================================== */

    httpd_uri_t blue_uri = {
        .uri = "/blue",
        .method = HTTP_GET,
        .handler = led_blue_handler,
        .user_ctx = NULL
    };

    ESP_ERROR_CHECK(
        httpd_register_uri_handler(
            server,
            &blue_uri
        )
    );


    /* ========================================================
     * /white
     * ======================================================== */

    httpd_uri_t white_uri = {
        .uri = "/white",
        .method = HTTP_GET,
        .handler = led_white_handler,
        .user_ctx = NULL
    };

    ESP_ERROR_CHECK(
        httpd_register_uri_handler(
            server,
            &white_uri
        )
    );


    /* ========================================================
     * /breath_red
     * ======================================================== */

    httpd_uri_t breath_red_uri = {
        .uri = "/breath_red",
        .method = HTTP_GET,
        .handler = led_breath_red_handler,
        .user_ctx = NULL
    };

    ESP_ERROR_CHECK(
        httpd_register_uri_handler(
            server,
            &breath_red_uri
        )
    );


    /* ========================================================
     * /breath_green
     * ======================================================== */

    httpd_uri_t breath_green_uri = {
        .uri = "/breath_green",
        .method = HTTP_GET,
        .handler = led_breath_green_handler,
        .user_ctx = NULL
    };

    ESP_ERROR_CHECK(
        httpd_register_uri_handler(
            server,
            &breath_green_uri
        )
    );


    /* ========================================================
     * /breath_blue
     * ======================================================== */

    httpd_uri_t breath_blue_uri = {
        .uri = "/breath_blue",
        .method = HTTP_GET,
        .handler = led_breath_blue_handler,
        .user_ctx = NULL
    };

    ESP_ERROR_CHECK(
        httpd_register_uri_handler(
            server,
            &breath_blue_uri
        )
    );


    /* ========================================================
     * /breath_white
     * ======================================================== */

    httpd_uri_t breath_white_uri = {
        .uri = "/breath_white",
        .method = HTTP_GET,
        .handler = led_breath_white_handler,
        .user_ctx = NULL
    };

    ESP_ERROR_CHECK(
        httpd_register_uri_handler(
            server,
            &breath_white_uri
        )
    );


    /* ========================================================
     * /breath_stop
     * ======================================================== */

    httpd_uri_t breath_stop_uri = {
        .uri = "/breath_stop",
        .method = HTTP_GET,
        .handler = led_breath_stop_handler,
        .user_ctx = NULL
    };

    ESP_ERROR_CHECK(
        httpd_register_uri_handler(
            server,
            &breath_stop_uri
        )
    );


    /* --------------------------------------------------------
     * Server information
     * -------------------------------------------------------- */

    ESP_LOGI(
        TAG,
        "========================================"
    );

    ESP_LOGI(
        TAG,
        "HTTP Web Server started"
    );

    ESP_LOGI(
        TAG,
        "Port: 80"
    );

    ESP_LOGI(
        TAG,
        "Available controls:"
    );

    ESP_LOGI(
        TAG,
        "/on"
    );

    ESP_LOGI(
        TAG,
        "/off"
    );

    ESP_LOGI(
        TAG,
        "/toggle"
    );

    ESP_LOGI(
        TAG,
        "/red"
    );

    ESP_LOGI(
        TAG,
        "/green"
    );

    ESP_LOGI(
        TAG,
        "/blue"
    );

    ESP_LOGI(
        TAG,
        "/white"
    );

    ESP_LOGI(
        TAG,
        "/breath_red"
    );

    ESP_LOGI(
        TAG,
        "/breath_green"
    );

    ESP_LOGI(
        TAG,
        "/breath_blue"
    );

    ESP_LOGI(
        TAG,
        "/breath_white"
    );

    ESP_LOGI(
        TAG,
        "/breath_stop"
    );

    ESP_LOGI(
        TAG,
        "========================================"
    );
}


/* ============================================================
 * Wi-Fi / Provisioning event handler
 * ============================================================ */

static void event_handler(
        void *arg,
        esp_event_base_t event_base,
        int32_t event_id,
        void *event_data)
{
    /* ========================================================
     * Wi-Fi started
     * ======================================================== */

    if (event_base == WIFI_EVENT &&
        event_id == WIFI_EVENT_STA_START) {

        ESP_LOGI(
            TAG,
            "Wi-Fi STA started"
        );
    }


    /* ========================================================
     * Wi-Fi disconnected
     * ======================================================== */

    else if (
        event_base == WIFI_EVENT &&
        event_id == WIFI_EVENT_STA_DISCONNECTED
    ) {

        if (s_retry_num < LIGHT_ESP_MAXIMUM_RETRY) {

            esp_wifi_connect();

            s_retry_num++;

            ESP_LOGI(
                TAG,
                "Retry to connect to AP (%d/%d)",
                s_retry_num,
                LIGHT_ESP_MAXIMUM_RETRY
            );

        } else {

            if (s_wifi_event_group != NULL) {

                xEventGroupSetBits(
                    s_wifi_event_group,
                    WIFI_FAIL_BIT
                );
            }
        }

        ESP_LOGW(
            TAG,
            "Disconnected from AP"
        );
    }


    /* ========================================================
     * Got IP
     * ======================================================== */

    else if (
        event_base == IP_EVENT &&
        event_id == IP_EVENT_STA_GOT_IP
    ) {

        ip_event_got_ip_t *event =
            (ip_event_got_ip_t *)event_data;


        ESP_LOGI(
            TAG,
            "========================================"
        );

        ESP_LOGI(
            TAG,
            "Got IP: " IPSTR,
            IP2STR(&event->ip_info.ip)
        );

        ESP_LOGI(
            TAG,
            "Open browser:"
        );

        ESP_LOGI(
            TAG,
            "http://" IPSTR "/",
            IP2STR(&event->ip_info.ip)
        );

        ESP_LOGI(
            TAG,
            "========================================"
        );


        s_retry_num = 0;


        if (s_wifi_event_group != NULL) {

            xEventGroupSetBits(
                s_wifi_event_group,
                WIFI_CONNECTED_BIT
            );
        }


        /* ----------------------------------------------------
         * Start HTTP server
         * ---------------------------------------------------- */

        start_webserver();
    }


    else if (
        event_base == NETWORK_PROV_EVENT
    ) {

        ESP_LOGI(
            TAG,
            "Provisioning event: %" PRIi32,
            event_id
        );


        switch (event_id) {

        case NETWORK_PROV_START:

            ESP_LOGI(
                TAG,
                "Provisioning started"
            );

            break;


        case NETWORK_PROV_WIFI_CRED_RECV:

            ESP_LOGI(
                TAG,
                "Wi-Fi credentials received"
            );

            break;


        case NETWORK_PROV_WIFI_CRED_SUCCESS:

            ESP_LOGI(
                TAG,
                "Wi-Fi provisioning successful"
            );

            break;


        case NETWORK_PROV_WIFI_CRED_FAIL:

            ESP_LOGE(
                TAG,
                "Wi-Fi provisioning failed"
            );

            break;


        case NETWORK_PROV_END:

            ESP_LOGI(
                TAG,
                "Provisioning ended"
            );

            break;


        default:

            break;
        }
    }
}




static void wifi_initialize(void)
{
    ESP_LOGI(
        TAG,
        "Initializing Wi-Fi"
    );


    /* --------------------------------------------------------
     * Create event group
     * -------------------------------------------------------- */

    s_wifi_event_group =
        xEventGroupCreate();

    if (s_wifi_event_group == NULL) {

        ESP_LOGE(
            TAG,
            "Failed to create Wi-Fi event group"
        );

        abort();
    }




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


 

    ESP_ERROR_CHECK(
        esp_event_handler_register(
            WIFI_EVENT,
            ESP_EVENT_ANY_ID,
            &event_handler,
            NULL
        )
    );




    ESP_ERROR_CHECK(
        esp_event_handler_register(
            IP_EVENT,
            IP_EVENT_STA_GOT_IP,
            &event_handler,
            NULL
        )
    );


    /* --------------------------------------------------------
     * Register provisioning events
     * -------------------------------------------------------- */

    ESP_ERROR_CHECK(
        esp_event_handler_register(
            NETWORK_PROV_EVENT,
            ESP_EVENT_ANY_ID,
            &event_handler,
            NULL
        )
    );


    ESP_LOGI(
        TAG,
        "Wi-Fi initialization finished"
    );
}


/* ============================================================
 * Start Wi-Fi station
 * ============================================================ */

static void wifi_station_initialize(void)
{
    ESP_LOGI(
        TAG,
        "Starting Wi-Fi station"
    );



    ESP_ERROR_CHECK(
        esp_wifi_set_mode(
            WIFI_MODE_STA
        )
    );




    ESP_ERROR_CHECK(
        esp_wifi_start()
    );



    ESP_ERROR_CHECK(
        esp_wifi_connect()
    );


    /* --------------------------------------------------------
     * Wait for connection
     * -------------------------------------------------------- */

    EventBits_t bits =
        xEventGroupWaitBits(
            s_wifi_event_group,
            WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
            pdFALSE,
            pdFALSE,
            portMAX_DELAY
        );


    /* --------------------------------------------------------
     * Connected
     * -------------------------------------------------------- */

    if (bits & WIFI_CONNECTED_BIT) {

        ESP_LOGI(
            TAG,
            "Connected to Wi-Fi SSID: %s",
            LIGHT_ESP_WIFI_SSID
        );
    }




    else if (bits & WIFI_FAIL_BIT) {

        ESP_LOGE(
            TAG,
            "Failed to connect to Wi-Fi SSID: %s",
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




static void wifi_prov_mgr_initialize(void)
{
    ESP_LOGI(
        TAG,
        "Initializing Network Provisioning Manager"
    );


    network_prov_mgr_config_t config = {

        .scheme = network_prov_scheme_ble,

        .scheme_event_handler =
            NETWORK_PROV_SCHEME_BLE_EVENT_HANDLER_FREE_BLE
    };




    ESP_ERROR_CHECK(
        network_prov_mgr_init(config)
    );


   

    bool provisioned = false;

    ESP_ERROR_CHECK(
        network_prov_mgr_is_wifi_provisioned(
            &provisioned
        )
    );



    if (!provisioned) {

        ESP_LOGI(
            TAG,
            "Device is NOT provisioned"
        );

        ESP_LOGI(
            TAG,
            "Starting BLE provisioning"
        );



        char service_name[20] = {0};

        get_device_service_name(
            service_name,
            sizeof(service_name)
        );


        /* ----------------------------------------------------
         * Security
         * ---------------------------------------------------- */

        network_prov_security_t security =
            NETWORK_PROV_SECURITY_1;


        /* ----------------------------------------------------
         * Proof of Possession
         * ---------------------------------------------------- */

        const char *pop =
            "abcd1234";


        /* ----------------------------------------------------
         * Service key
         * ---------------------------------------------------- */

        const char *service_key = NULL;


        /* ----------------------------------------------------
         * Custom UUID
         * ---------------------------------------------------- */

        uint8_t custom_service_uuid[] = {

            0xb4, 0xdf, 0x5a, 0x1c,
            0x3f, 0x6b, 0xf4, 0xbf,
            0xea, 0x4a, 0x82, 0x03,
            0x04, 0x90, 0x1a, 0x02
        };



        ESP_ERROR_CHECK(
            network_prov_scheme_ble_set_service_uuid(
                custom_service_uuid
            )
        );



        ESP_ERROR_CHECK(
            network_prov_mgr_endpoint_create(
                "custom-data"
            )
        );




        ESP_ERROR_CHECK(
            network_prov_mgr_start_provisioning(
                security,
                (const void *)pop,
                service_name,
                service_key
            )
        );




        ESP_ERROR_CHECK(
            network_prov_mgr_endpoint_register(
                "custom-data",
                custom_prov_data_handler,
                NULL
            )
        );




        wifi_prov_print_qr(
            service_name,
            pop,
            PROV_TRANSPORT_BLE
        );


        ESP_LOGI(
            TAG,
            "Waiting for Wi-Fi provisioning..."
        );
    }



    else {

        ESP_LOGI(
            TAG,
            "Device already provisioned"
        );



        ESP_ERROR_CHECK(
            network_prov_mgr_deinit()
        );




        wifi_station_initialize();
    }
}


/* ============================================================
 * Main application
 * ============================================================ */

void app_main(void)
{
    int i = 0;


    /* ========================================================
     * Banner
     * ======================================================== */

    ESP_LOGI(
        TAG,
        "========================================"
    );

    ESP_LOGI(
        TAG,
        "          ESP32-C3 LIGHT"
    );

    ESP_LOGI(
        TAG,
        "========================================"
    );


    /* ========================================================
     * NVS / Application storage
     * ======================================================== */

    ESP_LOGI(
        TAG,
        "NVS Flash initialization"
    );

    app_storage_init();


    /* ========================================================
     * Application driver
     * ======================================================== */

    ESP_LOGI(
        TAG,
        "Application driver initialization"
    );

    app_driver_init();


    /* ========================================================
     * Wi-Fi
     * ======================================================== */

    ESP_LOGI(
        TAG,
        "Wi-Fi initialization"
    );

    wifi_initialize();


    /* ========================================================
     * BLE / Wi-Fi Provisioning
     * ======================================================== */

    ESP_LOGI(
        TAG,
        "Network Provisioning initialization"
    );

    wifi_prov_mgr_initialize();


    /* ========================================================
     * Main loop
     * ======================================================== */

    while (1) {

        ESP_LOGI(
            TAG,
            "[%02d] Hello world!",
            i++
        );

        vTaskDelay(
            pdMS_TO_TICKS(5000)
        );
    }
}
