#ifndef APP_PRIV_H
#define APP_PRIV_H

#include "esp_err.h"
#include <stdbool.h>

#define LIGHT_BUTTON_GPIO           GPIO_NUM_9
#define LIGHT_BUTTON_ACTIVE_LEVEL   0

#define WS2812_GPIO                 GPIO_NUM_8
#define WS2812_LED_COUNT            16

void app_driver_init(void);

int app_driver_set_state(bool state);

bool app_driver_get_state(void);

#endif