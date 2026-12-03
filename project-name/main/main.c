#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "sdkconfig.h"
static const char *TAG = "example";

// Các GPIO của LED:
#define BLINK_GPIO1 1
#define BLINK_GPIO2 2
#define BLINK_GPIO3 3

// Lắp đặt trạng thái LED:
static uint8_t s1_led_state = 0;
static uint8_t s2_led_state = 0;
static uint8_t s3_led_state = 0;

// Nhấp nháy LED:
static void blink_led(void) {
    gpio_set_level(BLINK_GPIO1, s1_led_state);
    gpio_set_level(BLINK_GPIO2, s2_led_state);
    gpio_set_level(BLINK_GPIO3, s3_led_state);
}

static void configure_led(void) {
    // Lắp đặt chân vào chân ra cho các pin:
    gpio_reset_pin(BLINK_GPIO1);
    gpio_set_direction(BLINK_GPIO1, GPIO_MODE_OUTPUT);
    gpio_reset_pin(BLINK_GPIO2);
    gpio_set_direction(BLINK_GPIO2, GPIO_MODE_OUTPUT);
    gpio_reset_pin(BLINK_GPIO3);
    gpio_set_direction(BLINK_GPIO3, GPIO_MODE_OUTPUT);
}

void app_main(void) {
    // Setup:
    configure_led();
    // Loop:
    while (1) {
        /* Toggle the LED state */
        s1_led_state = !s1_led_state;
        s2_led_state = !s2_led_state;
        s3_led_state = !s3_led_state;
        blink_led();
        // Tạo trễ:
        vTaskDelay(CONFIG_BLINK_PERIOD / portTICK_PERIOD_MS);
    }
}