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

#ifndef __BOARD_ESP32C3_DEVKITC_H__
#define __BOARD_ESP32C3_DEVKITC_H__

#define LIGHT_BUTTON_GPIO          9    /* This is the button that is used for toggling the output */
#define LIGHT_BUTTON_ACTIVE_LEVEL  0

/* BAI 8: khong dung light_driver (den RGB PWM) nen bo cac LIGHT_GPIO_RED/GREEN/BLUE/COLD/WARM,
 * LIGHT_FADE_PERIOD_MS, LIGHT_BLINK_PERIOD_MS, LIGHT_FREQ_HZ. Cac chan duoi day khong trung chan nao
 * cua bai 1-7 (3, 4, 5, 7, 10) va nut nhan (9). */

/**
 * @brief Day LED WS2815 12V (light_driver_final)
 */
#define XMAS_GPIO           6       /* chan data (qua 74AHCT125 -> 330R -> DI) */
#define XMAS_LED_COUNT      180     /* 30 LED/m x 6m. Day 60 LED/m: 360 */
#define XMAS_MAX_PERCENT    50      /* gioi han do sang de nguon va day do nong */
#define XMAS_RGB_ORDER      false   /* false = GRB. Neu sai mau doi thanh true */

/**
 * @brief Ban xoay L298N (motor_driver_final)
 */
#define MOTOR_GPIO_EN       0       /* ENA (PWM). Thao jumper ENA tren module L298N */
#define MOTOR_GPIO_IN1      1
#define MOTOR_GPIO_IN2      2       /* GPIO2 la chan strapping nhung ngo vao L298N khong anh huong luc boot */
#define MOTOR_PWM_FREQ_HZ   5000    /* motor ru/ken: tang len 20000; yeu hoac nong L298N: ha xuong 1000 */
#define MOTOR_MIN_DUTY_PCT  30      /* duty thap nhat ma motor con quay: DO THUC TE roi chinh */
#define MOTOR_MAX_DUTY_PCT  100

#endif /**< __BOARD_ESP32C3_DEVKITC_H__ */