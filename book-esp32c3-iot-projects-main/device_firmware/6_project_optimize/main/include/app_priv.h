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
#include "esp_err.h"

#define DEFAULT_POWER       true
#define DEFAULT_HUE         180
#define DEFAULT_SATURATION  100
#define DEFAULT_BRIGHTNESS  25

/**
 * @brief Khởi tạo nút nhấn + driver đèn
 */
void app_driver_init(void);

/**
 * @brief Đặt trạng thái đèn (dùng cho nút nhấn)
 *
 * @param state true = bật, false = tắt
 * @return int
 */
int app_driver_set_state(bool state);

/**
 * @brief Đọc trạng thái đèn
 *
 * @return true  đèn đang bật
 * @return false đèn đang tắt
 */
bool app_driver_get_state(void);

/**
 * @brief Đặt hue / saturation / brightness cùng lúc
 *
 * @param hue
 * @param saturation
 * @param brightness
 * @return esp_err_t
 */
esp_err_t app_light_set(uint32_t hue, uint32_t saturation, uint32_t brightness);

/**
 * @brief Bật/tắt đèn (kèm giữ/nhả PM lock)
 *
 * @param power
 * @return esp_err_t
 */
esp_err_t app_light_set_power(bool power);

/**
 * @brief
 *
 * @param brightness
 * @return esp_err_t
 */
esp_err_t app_light_set_brightness(uint16_t brightness);

/**
 * @brief
 *
 * @param hue
 * @return esp_err_t
 */
esp_err_t app_light_set_hue(uint16_t hue);

/**
 * @brief
 *
 * @param saturation
 * @return esp_err_t
 */
esp_err_t app_light_set_saturation(uint16_t saturation);

/**
 * @brief Power management (chương 12): cấu hình DFS + Light-sleep
 *
 * @return esp_err_t
 */
esp_err_t app_pm_init();

/**
 * @brief Giữ PM lock APB
 *
 * @return esp_err_t
 */
esp_err_t app_pm_lock_acquire();

/**
 * @brief Nhả PM lock APB
 *
 * @return esp_err_t
 */
esp_err_t app_pm_lock_release();

#endif /**< __APP_PRIVATE_H__ */