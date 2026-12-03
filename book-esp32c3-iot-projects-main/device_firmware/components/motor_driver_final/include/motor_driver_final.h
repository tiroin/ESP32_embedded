#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

/* Driver motor DC qua L298N (1 kenh: ENA + IN1 + IN2) cho ban xoay cay thong, bai 8.
 * - PWM bang LEDC, tang/giam toc tu tu (khong giat, do giat day LED va co khi)
 * - Dao chieu an toan: ha toc ve 0 roi moi dao
 * - Khi dung han thi task ngu (khong danh thuc chip), de Light-sleep van hoat dong */

typedef struct {
    int      gpio_en;        /* ENA  (PWM) */
    int      gpio_in1;       /* IN1 */
    int      gpio_in2;       /* IN2 */
    uint32_t pwm_freq_hz;    /* tan so PWM, 0 = mac dinh 5000 */
    uint8_t  min_duty_pct;   /* duty (%) khi toc do = 1: duty thap nhat ma motor van quay duoc */
    uint8_t  max_duty_pct;   /* duty (%) khi toc do = 100 (0 hoac >100 -> 100) */
} motor_driver_final_config_t;

esp_err_t motor_final_init(const motor_driver_final_config_t *cfg);

/* Bat/tat ban xoay */
esp_err_t motor_final_set_enabled(bool on);

/* Toc do 0-100 (0 = dung). Duoc anh xa vao khoang min_duty..max_duty */
esp_err_t motor_final_set_speed(uint8_t pct);

/* false = chieu thuan (IN1=1, IN2=0), true = chieu nguoc */
esp_err_t motor_final_set_reverse(bool reverse);

bool motor_final_is_enabled(void);
