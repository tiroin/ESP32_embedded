#ifndef __APP_PRIVATE_H__
#define __APP_PRIVATE_H__

#include <stdbool.h>
#include <stdint.h>

void app_driver_init(void);

int app_driver_set_state(bool state);
bool app_driver_get_state(void);

int app_driver_toggle(void);

int app_driver_set_rgb(uint8_t red, uint8_t green, uint8_t blue);
int app_driver_set_white(void);

int app_driver_breath_start(uint8_t red, uint8_t green, uint8_t blue);
int app_driver_breath_white_start(void);
int app_driver_breath_stop(void);

int app_driver_blink_start(uint8_t red, uint8_t green, uint8_t blue);
int app_driver_blink_stop(void);

#endif