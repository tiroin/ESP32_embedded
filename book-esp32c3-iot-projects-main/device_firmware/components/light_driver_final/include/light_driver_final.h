#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

/* Driver day LED co dia chi (WS2815 12V / WS2812B 5V) cho bai 8.
 * Ten ham dung tien to light_final_ de khong trung voi light_driver cu. */

typedef struct {
    int      gpio;          /* chan data (qua 74AHCT125 -> 330R -> DI) */
    uint32_t led_count;     /* so bong tren day */
    uint8_t  max_percent;   /* gioi han do sang toi da 1-100 (ngoai khoang -> 100) */
    bool     rgb_order;     /* false = GRB (WS2812/WS2815), true = RGB */
} light_driver_final_config_t;

/* ---- API cho ca day (cung tinh nang voi light_driver cu) ---- */
esp_err_t light_final_init(const light_driver_final_config_t *cfg);
esp_err_t light_final_set_switch(bool on);
esp_err_t light_final_set_hsv(uint32_t h, uint32_t s, uint32_t v);   /* h 0-359, s,v 0-100 */
esp_err_t light_final_set_value(uint32_t v);
esp_err_t light_final_set_hue(uint32_t h);
esp_err_t light_final_set_saturation(uint32_t s);

/* ---- API cho tung bong (dung trong hieu ung Noel) ----
 * pixel_hsv / fill_hsv chi ghi vao bo dem, phai goi light_final_show() de day ra den. */
int       light_final_count(void);
esp_err_t light_final_pixel_hsv(int index, uint32_t h, uint32_t s, uint32_t v);
esp_err_t light_final_fill_hsv(uint32_t h, uint32_t s, uint32_t v);
esp_err_t light_final_show(void);
