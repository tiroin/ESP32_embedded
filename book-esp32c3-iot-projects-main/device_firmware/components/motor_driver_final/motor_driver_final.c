#include "motor_driver_final.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "motor_final";

/* Dung timer 1 / channel 5 de khong dung voi light_driver cu (timer 0 / channel 0-4) */
#define MOTOR_LEDC_MODE      LEDC_LOW_SPEED_MODE
#define MOTOR_LEDC_TIMER     LEDC_TIMER_1
#define MOTOR_LEDC_CHANNEL   LEDC_CHANNEL_5
#define MOTOR_LEDC_RES       LEDC_TIMER_10_BIT
#define MOTOR_LEDC_MAX       1023

#define MOTOR_TICK_MS        20     /* chu ky cap nhat khi dang quay */
#define MOTOR_RAMP_STEP_PCT  1      /* moi tick tang/giam 1% duty: 0->100% mat ~2 giay */

static motor_driver_final_config_t s_cfg;
static TaskHandle_t s_task;

static volatile bool    s_enabled = false;
static volatile bool    s_reverse = false;
static volatile uint8_t s_speed   = 0;

static int  s_cur_duty = 0;             /* duty hien tai (%), chi task motor dung */
static bool s_applied_reverse = false;  /* chieu dang ap len chan IN1/IN2 */

#if CONFIG_PM_ENABLE
static esp_pm_lock_handle_t s_pm_lock;  /* lock rieng cua motor, khong dung chung voi den */
static bool s_pm_held = false;
#endif

/* Duty (%) mong muon theo toc do 0-100 */
static int target_duty(void)
{
    if (!s_enabled || s_speed == 0) {
        return 0;
    }
    uint32_t sp = (s_speed > 100) ? 100 : s_speed;
    return (int)(s_cfg.min_duty_pct + (uint32_t)(s_cfg.max_duty_pct - s_cfg.min_duty_pct) * (sp - 1) / 99);
}

/* Ghi ra chan IN1/IN2, PWM, va giu/nha PM lock */
static void apply_outputs(void)
{
    bool run = s_cur_duty > 0;
    gpio_set_level(s_cfg.gpio_in1, (run && !s_applied_reverse) ? 1 : 0);
    gpio_set_level(s_cfg.gpio_in2, (run && s_applied_reverse) ? 1 : 0);
    ledc_set_duty(MOTOR_LEDC_MODE, MOTOR_LEDC_CHANNEL, (uint32_t)s_cur_duty * MOTOR_LEDC_MAX / 100);
    ledc_update_duty(MOTOR_LEDC_MODE, MOTOR_LEDC_CHANNEL);

#if CONFIG_PM_ENABLE
    /* Dang quay thi giu APB o muc cao, de PWM on dinh va khong vao Light-sleep */
    if (s_pm_lock) {
        if (run && !s_pm_held) {
            if (esp_pm_lock_acquire(s_pm_lock) == ESP_OK) {
                s_pm_held = true;
            }
        } else if (!run && s_pm_held) {
            esp_pm_lock_release(s_pm_lock);
            s_pm_held = false;
        }
    }
#endif
}

static void motor_task(void *arg)
{
    for (;;) {
        bool want_rev = s_reverse;

        /* Dao chieu: chi dao khi motor da dung han */
        if (s_cur_duty == 0) {
            s_applied_reverse = want_rev;
        }
        int target = (want_rev != s_applied_reverse) ? 0 : target_duty();

        /* Dung han va khong co viec: ngu cho den khi co lenh moi (khong danh thuc chip) */
        if (s_cur_duty == 0 && target == 0) {
            apply_outputs();
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            continue;
        }

        if (target > s_cur_duty) {
            if (s_cur_duty < s_cfg.min_duty_pct) {
                s_cur_duty = s_cfg.min_duty_pct;        /* nhay qua vung chet, tranh motor ket */
            } else {
                s_cur_duty += MOTOR_RAMP_STEP_PCT;
            }
            if (s_cur_duty > target) {
                s_cur_duty = target;
            }
        } else if (target < s_cur_duty) {
            s_cur_duty -= MOTOR_RAMP_STEP_PCT;
            if (target == 0 && s_cur_duty < s_cfg.min_duty_pct) {
                s_cur_duty = 0;                         /* duoi min_duty motor cung khong quay, tat luon */
            } else if (s_cur_duty < target) {
                s_cur_duty = target;
            }
        }

        apply_outputs();
        vTaskDelay(pdMS_TO_TICKS(MOTOR_TICK_MS));
    }
}

esp_err_t motor_final_init(const motor_driver_final_config_t *cfg)
{
    ESP_RETURN_ON_FALSE(cfg, ESP_ERR_INVALID_ARG, TAG, "null config");
    ESP_RETURN_ON_FALSE(s_task == NULL, ESP_ERR_INVALID_STATE, TAG, "already initialized");

    s_cfg = *cfg;
    if (s_cfg.pwm_freq_hz == 0) {
        s_cfg.pwm_freq_hz = 5000;
    }
    if (s_cfg.max_duty_pct == 0 || s_cfg.max_duty_pct > 100) {
        s_cfg.max_duty_pct = 100;
    }
    if (s_cfg.min_duty_pct > s_cfg.max_duty_pct) {
        s_cfg.min_duty_pct = s_cfg.max_duty_pct;
    }

    /* IN1, IN2: ngo ra, mac dinh muc thap (motor dung) */
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << s_cfg.gpio_in1) | (1ULL << s_cfg.gpio_in2),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&io), TAG, "gpio config fail");
    gpio_set_level(s_cfg.gpio_in1, 0);
    gpio_set_level(s_cfg.gpio_in2, 0);

    /* ENA: PWM bang LEDC */
    ledc_timer_config_t timer = {
        .speed_mode = MOTOR_LEDC_MODE,
        .duty_resolution = MOTOR_LEDC_RES,
        .timer_num = MOTOR_LEDC_TIMER,
        .freq_hz = s_cfg.pwm_freq_hz,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), TAG, "ledc timer fail");

    ledc_channel_config_t ch = {
        .gpio_num = s_cfg.gpio_en,
        .speed_mode = MOTOR_LEDC_MODE,
        .channel = MOTOR_LEDC_CHANNEL,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = MOTOR_LEDC_TIMER,
        .duty = 0,
        .hpoint = 0,
    };
    ESP_RETURN_ON_ERROR(ledc_channel_config(&ch), TAG, "ledc channel fail");

#if CONFIG_PM_ENABLE
    if (esp_pm_lock_create(ESP_PM_APB_FREQ_MAX, 0, "motor", &s_pm_lock) != ESP_OK) {
        ESP_LOGW(TAG, "khong tao duoc PM lock cua motor");
        s_pm_lock = NULL;
    }
#endif

    BaseType_t ok = xTaskCreate(motor_task, "motor", 3072, NULL, 4, &s_task);
    ESP_RETURN_ON_FALSE(ok == pdPASS, ESP_ERR_NO_MEM, TAG, "task create fail");

    ESP_LOGI(TAG, "init: EN=%d IN1=%d IN2=%d, PWM %u Hz, duty %u..%u %%",
             s_cfg.gpio_en, s_cfg.gpio_in1, s_cfg.gpio_in2,
             (unsigned)s_cfg.pwm_freq_hz, s_cfg.min_duty_pct, s_cfg.max_duty_pct);
    return ESP_OK;
}

static void wake_task(void)
{
    if (s_task) {
        xTaskNotifyGive(s_task);
    }
}

esp_err_t motor_final_set_enabled(bool on)
{
    ESP_RETURN_ON_FALSE(s_task, ESP_ERR_INVALID_STATE, TAG, "not initialized");
    s_enabled = on;
    wake_task();
    return ESP_OK;
}

esp_err_t motor_final_set_speed(uint8_t pct)
{
    ESP_RETURN_ON_FALSE(s_task, ESP_ERR_INVALID_STATE, TAG, "not initialized");
    s_speed = (pct > 100) ? 100 : pct;
    wake_task();
    return ESP_OK;
}

esp_err_t motor_final_set_reverse(bool reverse)
{
    ESP_RETURN_ON_FALSE(s_task, ESP_ERR_INVALID_STATE, TAG, "not initialized");
    s_reverse = reverse;
    wake_task();
    return ESP_OK;
}

bool motor_final_is_enabled(void)
{
    return s_enabled;
}
