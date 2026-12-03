#include "light_driver_final.h"
#include "led_strip.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_check.h"

static const char *TAG = "light_final";

static led_strip_handle_t strip;
static SemaphoreHandle_t lock;
static uint32_t led_count;
static uint32_t max_pct = 100;
static bool on = false;
static uint32_t H = 0, S = 100, V = 25;

static void hsv2rgb(uint32_t h, uint32_t s, uint32_t v, uint8_t *r, uint8_t *g, uint8_t *b)
{
    h %= 360;
    uint32_t region = h / 60;
    uint32_t rem = (h % 60) * 255 / 60;
    uint32_t vv = v * 255 / 100, ss = s * 255 / 100;
    uint32_t p = vv * (255 - ss) / 255;
    uint32_t q = vv * (255 - ss * rem / 255) / 255;
    uint32_t t = vv * (255 - ss * (255 - rem) / 255) / 255;
    switch (region) {
    case 0:  *r = vv; *g = t;  *b = p;  break;
    case 1:  *r = q;  *g = vv; *b = p;  break;
    case 2:  *r = p;  *g = vv; *b = t;  break;
    case 3:  *r = p;  *g = q;  *b = vv; break;
    case 4:  *r = t;  *g = p;  *b = vv; break;
    default: *r = vv; *g = p;  *b = q;  break;
    }
}

/* Ghi mau dong nhat (theo H,S,V,on) len ca day roi day ra den. Goi khi dang giu khoa. */
static esp_err_t refresh(void)
{
    uint8_t r = 0, g = 0, b = 0;
    if (on) {
        hsv2rgb(H, S, V * max_pct / 100, &r, &g, &b);
    }
    for (uint32_t i = 0; i < led_count; i++) {
        led_strip_set_pixel(strip, i, r, g, b);
    }
    return led_strip_refresh(strip);
}

/* Cap nhat trang thai + day ra day, co khoa vi nhieu task cung goi */
#define UPDATE(stmt) do { \
    if (!strip || !lock) { return ESP_ERR_INVALID_STATE; } \
    xSemaphoreTake(lock, portMAX_DELAY); \
    stmt; \
    esp_err_t e_ = refresh(); \
    xSemaphoreGive(lock); \
    return e_; \
} while (0)

esp_err_t light_final_init(const light_driver_final_config_t *cfg)
{
    ESP_RETURN_ON_FALSE(cfg && cfg->led_count > 0, ESP_ERR_INVALID_ARG, TAG, "bad config");
    ESP_RETURN_ON_FALSE(strip == NULL, ESP_ERR_INVALID_STATE, TAG, "already initialized");

    led_count = cfg->led_count;
    max_pct = (cfg->max_percent >= 1 && cfg->max_percent <= 100) ? cfg->max_percent : 100;

    lock = xSemaphoreCreateMutex();
    ESP_RETURN_ON_FALSE(lock, ESP_ERR_NO_MEM, TAG, "no mem for mutex");

    led_strip_config_t strip_cfg = {
        .strip_gpio_num = cfg->gpio,
        .max_leds = led_count,
        .led_pixel_format = cfg->rgb_order ? LED_PIXEL_FORMAT_RGB : LED_PIXEL_FORMAT_GRB,
        .led_model = LED_MODEL_WS2812,              /* WS2815 cung giao thuc 800kHz */
    };
    /* SPI + DMA: on dinh hon RMT khi Wi-Fi hoat dong (RMT cua ESP32-C3 khong co DMA) */
    led_strip_spi_config_t spi_cfg = {
        .clk_src = SPI_CLK_SRC_DEFAULT,
        .flags.with_dma = true,
        .spi_bus = SPI2_HOST,
    };
    ESP_RETURN_ON_ERROR(led_strip_new_spi_device(&strip_cfg, &spi_cfg, &strip), TAG, "init strip fail");
    return led_strip_clear(strip);
}

/* ---------------- API cho ca day ---------------- */

esp_err_t light_final_set_switch(bool v)         { UPDATE(on = v); }
esp_err_t light_final_set_hsv(uint32_t h, uint32_t s, uint32_t v) { UPDATE(H = h; S = s; V = v); }
esp_err_t light_final_set_value(uint32_t v)      { UPDATE(V = v); }
esp_err_t light_final_set_hue(uint32_t h)        { UPDATE(H = h); }
esp_err_t light_final_set_saturation(uint32_t s) { UPDATE(S = s); }

/* ---------------- API cho tung bong ---------------- */

int light_final_count(void)
{
    return (int)led_count;
}

esp_err_t light_final_pixel_hsv(int index, uint32_t h, uint32_t s, uint32_t v)
{
    if (!strip || !lock) {
        return ESP_ERR_INVALID_STATE;
    }
    if (index < 0 || (uint32_t)index >= led_count) {
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t r, g, b;
    hsv2rgb(h, s, v * max_pct / 100, &r, &g, &b);
    xSemaphoreTake(lock, portMAX_DELAY);
    esp_err_t e = led_strip_set_pixel(strip, index, r, g, b);
    xSemaphoreGive(lock);
    return e;
}

esp_err_t light_final_fill_hsv(uint32_t h, uint32_t s, uint32_t v)
{
    if (!strip || !lock) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t r, g, b;
    hsv2rgb(h, s, v * max_pct / 100, &r, &g, &b);
    xSemaphoreTake(lock, portMAX_DELAY);
    for (uint32_t i = 0; i < led_count; i++) {
        led_strip_set_pixel(strip, i, r, g, b);
    }
    xSemaphoreGive(lock);
    return ESP_OK;
}

esp_err_t light_final_show(void)
{
    if (!strip || !lock) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    esp_err_t e = led_strip_refresh(strip);
    xSemaphoreGive(lock);
    return e;
}
