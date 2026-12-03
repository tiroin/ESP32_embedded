// Copyright 2020 Espressif Systems (Shanghai) Co. Ltd.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#ifndef __APP_PRIVATE_H__
#define __APP_PRIVATE_H__

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief Initialize application driver
 */
void app_driver_init(void);

/**
 * @brief Turn LED ON/OFF
 *
 * @param state true = ON, false = OFF
 * @return int
 */
int app_driver_set_state(bool state);

/**
 * @brief Get LED ON/OFF state
 *
 * @return true = ON
 * @return false = OFF
 */
bool app_driver_get_state(void);

/**
 * @brief Set LED brightness
 *
 * @param brightness Brightness from 0 to 100
 * @return int
 */
int app_driver_set_brightness(uint8_t brightness);

/**
 * @brief Toggle LED
 *
 * @return int
 */
int app_driver_toggle(void);

/**
 * @brief Set RGB color
 *
 * @param red Red value from 0 to 255
 * @param green Green value from 0 to 255
 * @param blue Blue value from 0 to 255
 * @return int
 */
int app_driver_set_rgb(
    uint8_t red,
    uint8_t green,
    uint8_t blue
);

/**
 * @brief Start LED breathing effect
 *
 * @param red Red value from 0 to 255
 * @param green Green value from 0 to 255
 * @param blue Blue value from 0 to 255
 * @return int
 */
int app_driver_breath_start(
    uint8_t red,
    uint8_t green,
    uint8_t blue
);

/**
 * @brief Stop LED breathing effect
 *
 * @return int
 */
int app_driver_breath_stop(void);

/**
 * @brief Start LED blinking
 *
 * @param red Red value from 0 to 255
 * @param green Green value from 0 to 255
 * @param blue Blue value from 0 to 255
 * @return int
 */
int app_driver_blink_start(
    uint8_t red,
    uint8_t green,
    uint8_t blue
);

/**
 * @brief Stop LED blinking
 *
 * @return int
 */
int app_driver_blink_stop(void);
int app_driver_set_white(void);
int app_driver_breath_white_start(void);
#endif /**< __APP_PRIVATE_H__ */