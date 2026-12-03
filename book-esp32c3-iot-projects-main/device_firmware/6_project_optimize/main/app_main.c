/* ESP32-C3 RainMaker Light + hiệu ứng + OTA + Power Management (chương 12)
 *
 *   v1.0 : 4 hiệu ứng gốc  (Rainbow, Disco, Blink, Breathing)
 *   v1.1 : + hiệu ứng Police (đỏ/xanh dương chớp luân phiên)
 *   v1.2 : + Sleep Timer (hẹn giờ: đèn mờ dần rồi tự tắt)
 *
 * Power management (chương 12): app_pm_init() + PM lock APB khi đèn bật
 * (xem app_pm.c, app_driver.c). Cần bật trong menuconfig:
 *   CONFIG_PM_ENABLE, CONFIG_FREERTOS_USE_TICKLESS_IDLE
 *   (tuỳ chọn khi debug) CONFIG_PM_PROFILING
 *
 * This example code is in the Public Domain (or CC0 licensed, at your option.)
 */
// idf.py -p COM9 erase-flash
// nhớ set RAIMAKER_PATH=E:\esp-rainmaker
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"

#include "esp_system.h"
#include "esp_random.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_ota_ops.h"            /* đọc version / partition đang chạy */
#include "nvs_flash.h"

#include "lwip/sockets.h"
#include "lwip/err.h"
#include "lwip/sys.h"

#include "esp_rmaker_core.h"
#include "esp_rmaker_standard_params.h"
#include "esp_rmaker_standard_devices.h"
#include "esp_rmaker_ota.h"
#include "esp_rmaker_schedule.h"

#include "app_wifi.h"
#include "app_storage.h"
#include "app_priv.h"

static const char *TAG = "rainmaker";

extern const char ota_server_cert[] asm("_binary_server_crt_start");

/* ------------------------------ PHIÊN BẢN ----------------------------- */
/* Đổi FW_LEVEL thì phải đổi PROJECT_VER trong CMakeLists.txt cho khớp:
 *   FW_LEVEL 0 -> "1.0",  1 -> "1.1",  2 -> "1.2" */
#define FW_LEVEL            0

#if (FW_LEVEL < 0) || (FW_LEVEL > 2)
#error "FW_LEVEL phai la 0, 1 hoac 2"
#endif

static const char *const fw_level_ver[] = { "1.0", "1.1", "1.2" };

/* ------------------------------ CẤU HÌNH ------------------------------ */

/* Rainbow: ms mỗi 1 độ hue (nhỏ hơn = nhanh hơn). Nên >= fade của driver */
#define RAINBOW_STEP_MS     30

/* Disco: khoảng thời gian đổi màu ngẫu nhiên */
#define DISCO_MIN_MS        120
#define DISCO_MAX_MS        350

/* Blink: thời gian sáng / tắt */
#define BLINK_ON_MS         500
#define BLINK_OFF_MS        500

/* Breathing: độ sáng thấp nhất / cao nhất, ms mỗi bước */
#define BREATH_MIN          3
#define BREATH_MAX          100
#define BREATH_STEP_MS      20

/* Chu kỳ in bảng PM lock (esp_pm_dump_locks) */
#define PM_DUMP_PERIOD_MS   5000

/* Khi không có hiệu ứng, effect_task chờ bao lâu mỗi vòng.
 * Số lớn hơn = chip ít bị đánh thức hơn (tốt cho Light-sleep),
 * đổi lại hiệu ứng bắt đầu chậm tối đa bằng số này. */
#define EFFECT_IDLE_MS      200

#if FW_LEVEL >= 1
/* Police (v1.1): mỗi màu chớp POLICE_FLASHES lần rồi đổi màu */
#define POLICE_FLASHES      3
#define POLICE_ON_MS        90
#define POLICE_OFF_MS       70
#define POLICE_GAP_MS       120
#endif

#if FW_LEVEL >= 2
/* Sleep Timer (v1.2): đặt ngắn (30 giây) để demo cho thầy.
 * Dùng thật thì đổi thành 600 (10 phút) hoặc lâu hơn */
#define SLEEP_TIMER_SEC     30
#define SLEEP_FADE_STEPS    20      /* số bước mờ dần */
#define SLEEP_FADE_STEP_MS  100     /* 20 bước x 100 ms = 2 giây */
#endif

/* ------------------------------ TRẠNG THÁI ---------------------------- */

typedef enum {
    EFFECT_NONE = 0,
    EFFECT_RAINBOW,
    EFFECT_DISCO,
    EFFECT_BLINK,
    EFFECT_BREATHING,
#if FW_LEVEL >= 1
    EFFECT_POLICE,
#endif
    EFFECT_COUNT
} effect_t;

static const char *effect_names[EFFECT_COUNT] = {
    [EFFECT_NONE]      = "None",
    [EFFECT_RAINBOW]   = "Rainbow",
    [EFFECT_DISCO]     = "Disco",
    [EFFECT_BLINK]     = "Blink",
    [EFFECT_BREATHING] = "Breathing",
#if FW_LEVEL >= 1
    [EFFECT_POLICE]    = "Police",
#endif
};

esp_rmaker_device_t *light_device;
static esp_rmaker_device_t *effect_devices[EFFECT_COUNT];

static volatile effect_t current_effect = EFFECT_NONE;

/* Trạng thái đèn do người dùng đặt (để khôi phục sau hiệu ứng) */
static volatile bool     saved_power = DEFAULT_POWER;
static volatile uint16_t saved_h     = DEFAULT_HUE;
static volatile uint16_t saved_s     = DEFAULT_SATURATION;
static volatile uint16_t saved_v     = DEFAULT_BRIGHTNESS;

/* Version firmware đang chạy (lấy từ PROJECT_VER) */
static char fw_version[32] = "unknown";

#if FW_LEVEL >= 2
static esp_rmaker_device_t *sleep_device;
static volatile bool        sleep_active = false;
static volatile TickType_t  sleep_start_tick = 0;
#endif

/* ------------------------------ TIỆN ÍCH ------------------------------ */

static void report_power(esp_rmaker_device_t *dev, bool on)
{
    if (!dev) {
        return;
    }
    esp_rmaker_param_t *p = esp_rmaker_device_get_param_by_name(dev, ESP_RMAKER_DEF_POWER_NAME);
    if (p) {
        esp_rmaker_param_update_and_report(p, esp_rmaker_bool(on));
    }
}

static void apply_saved(void)
{
    app_light_set(saved_h, saved_s, saved_v);
    app_light_set_power(saved_power);
}

/* Chọn hiệu ứng; các công tắc hiệu ứng khác tự tắt trên app/Alexa */
static void set_effect(effect_t e)
{
    current_effect = e;
    for (int i = 1; i < EFFECT_COUNT; i++) {
        if (i != (int)e) {
            report_power(effect_devices[i], false);
        }
    }
}

/* Chờ ms mili giây, thoát ngay nếu hiệu ứng bị đổi. true = vẫn đang chạy */
static bool wait_ms(effect_t e, uint32_t ms)
{
    for (uint32_t t = 0; t < ms && current_effect == e; t += 10) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return current_effect == e;
}

/* ------------------------------ DEBUG PM ------------------------------ */

#if CONFIG_PM_ENABLE
/* In bảng PM lock + thống kê chế độ (Lock stats / Mode stats) định kỳ.
 * Chạy ngay từ lúc boot, không cần chờ nối Wi-Fi.
 * Muốn có đủ cột thời gian: bật CONFIG_PM_PROFILING trong menuconfig
 * (Component config -> Power Management). Debug xong thì tắt đi. */
static void pm_dump_task(void *arg)
{
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(PM_DUMP_PERIOD_MS));
        esp_pm_dump_locks(stdout);
    }
}
#endif

/* ------------------------------ OTA DEMO ------------------------------ */

/* In version + tên partition đang chạy.
 * Sau OTA, partition đổi ota_0 <-> ota_1 => bằng chứng firmware đã ghi mới */
static void load_fw_version(void)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_app_desc_t desc;
    if (running && esp_ota_get_partition_description(running, &desc) == ESP_OK) {
        strlcpy(fw_version, desc.version, sizeof(fw_version));
        ESP_LOGI(TAG, "=========================================");
        ESP_LOGI(TAG, "  FW version : %s", desc.version);
        ESP_LOGI(TAG, "  Project    : %s", desc.project_name);
        ESP_LOGI(TAG, "  Partition  : %s", running->label);
        ESP_LOGI(TAG, "  FW_LEVEL   : %d", FW_LEVEL);
        ESP_LOGI(TAG, "=========================================");
        if (strcmp(fw_version, fw_level_ver[FW_LEVEL]) != 0) {
            ESP_LOGW(TAG, "CANH BAO: PROJECT_VER (%s) khong khop FW_LEVEL %d (can %s)",
                     fw_version, FW_LEVEL, fw_level_ver[FW_LEVEL]);
        }
    } else {
        ESP_LOGW(TAG, "Khong doc duoc thong tin firmware");
    }
}

/* Màu LED chớp khi boot theo version: thêm dòng mới khi có version mới */
static uint16_t hue_for_version(const char *ver)
{
    if (strcmp(ver, "1.0") == 0) return 240;   /* xanh dương */
    if (strcmp(ver, "1.1") == 0) return 120;   /* xanh lá */
    if (strcmp(ver, "1.2") == 0) return 0;     /* đỏ */
    return 60;                                 /* version lạ: vàng */
}

/* Chớp LED 3 lần khi boot, màu theo version đang chạy */
static void show_boot_indicator(void)
{
    uint16_t hue = hue_for_version(fw_version);
    ESP_LOGI(TAG, "Boot indicator: version %s -> hue %d", fw_version, hue);
    for (int k = 0; k < 3; k++) {
        app_light_set(hue, 100, 60);
        app_light_set_power(true);
        vTaskDelay(pdMS_TO_TICKS(300));
        app_light_set_power(false);
        vTaskDelay(pdMS_TO_TICKS(300));
    }
    apply_saved();
}

/* Báo tiến trình OTA qua log + LED.
 * Tên RMAKER_OTA_EVENT_* có thể khác chút tùy phiên bản SDK:
 * nếu build lỗi, mở esp_rmaker_ota.h trong E:\esp-rainmaker để xem tên đúng */
static void ota_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    switch (id) {
    case RMAKER_OTA_EVENT_STARTING:
        ESP_LOGI(TAG, "OTA: bat dau");
        break;
    case RMAKER_OTA_EVENT_IN_PROGRESS:
        ESP_LOGI(TAG, "OTA: dang tai firmware...");
        set_effect(EFFECT_BREATHING);       /* đèn "thở" trong lúc tải */
        break;
    case RMAKER_OTA_EVENT_SUCCESSFUL:
        ESP_LOGI(TAG, "OTA: thanh cong, sap reboot");
        break;
    case RMAKER_OTA_EVENT_FAILED:
    case RMAKER_OTA_EVENT_REJECTED:
        ESP_LOGW(TAG, "OTA: that bai / bi tu choi");
        set_effect(EFFECT_NONE);
        break;
    default:
        break;
    }
}

/* ------------------------------ TASK HIỆU ỨNG ------------------------- */

static void effect_task(void *arg)
{
    bool active = false;
    ESP_LOGI(TAG, "effect_task started");

    while (1) {
        effect_t e = current_effect;

        if (e == EFFECT_NONE) {
            if (active) {
                apply_saved();      /* khôi phục màu/độ sáng người dùng đặt */
                active = false;
            }
            vTaskDelay(pdMS_TO_TICKS(EFFECT_IDLE_MS));
            continue;
        }

        active = true;
        ESP_LOGI(TAG, "effect_task running: %s", effect_names[e]);
        app_light_set_power(true);

        switch (e) {

        case EFFECT_RAINBOW: {
            uint16_t hue = 0;
            while (current_effect == e) {
                app_light_set(hue, 100, saved_v);   /* 1 lệnh HSV duy nhất */
                hue = (hue + 1) % 360;
                if (!wait_ms(e, RAINBOW_STEP_MS)) break;
            }
            break;
        }

        case EFFECT_DISCO: {
            while (current_effect == e) {
                app_light_set(esp_random() % 360, 100, saved_v);
                uint32_t d = DISCO_MIN_MS + (esp_random() % (DISCO_MAX_MS - DISCO_MIN_MS));
                if (!wait_ms(e, d)) break;
            }
            break;
        }

        case EFFECT_BLINK: {
            /* nhấp nháy theo màu hiện tại */
            app_light_set(saved_h, saved_s, saved_v);
            while (current_effect == e) {
                app_light_set_power(true);
                if (!wait_ms(e, BLINK_ON_MS)) break;
                app_light_set_power(false);
                if (!wait_ms(e, BLINK_OFF_MS)) break;
            }
            break;
        }

        case EFFECT_BREATHING: {
            /* sáng dần - tối dần theo màu hiện tại */
            int b = BREATH_MIN, dir = 1;
            while (current_effect == e) {
                app_light_set(saved_h, saved_s, b);
                b += dir;
                if (b >= BREATH_MAX) { b = BREATH_MAX; dir = -1; }
                if (b <= BREATH_MIN) { b = BREATH_MIN; dir = 1; }
                if (!wait_ms(e, BREATH_STEP_MS)) break;
            }
            break;
        }

#if FW_LEVEL >= 1
        case EFFECT_POLICE: {
            /* Đèn cảnh sát: đỏ chớp 3 lần, xanh dương chớp 3 lần, lặp lại.
             * Luôn chạy sáng tối đa (100), không theo độ sáng người dùng đặt */
            static const uint16_t colors[2] = { 0, 240 };   /* đỏ, xanh dương */
            int idx = 0;
            while (current_effect == e) {
                for (int k = 0; k < POLICE_FLASHES; k++) {
                    app_light_set(colors[idx], 100, 100);
                    app_light_set_power(true);
                    if (!wait_ms(e, POLICE_ON_MS)) break;
                    app_light_set_power(false);
                    if (!wait_ms(e, POLICE_OFF_MS)) break;
                }
                idx ^= 1;
                if (!wait_ms(e, POLICE_GAP_MS)) break;
            }
            break;
        }
#endif

        default:
            break;
        }
    }
}

#if FW_LEVEL >= 2
/* ------------------------------ SLEEP TIMER (v1.2) -------------------- */

/* Bật công tắc "Sleep Timer" -> sau SLEEP_TIMER_SEC giây đèn mờ dần rồi tắt,
 * công tắc tự về OFF. Tắt công tắc giữa chừng = hủy hẹn giờ. */
static void sleep_task(void *arg)
{
    ESP_LOGI(TAG, "sleep_task started");

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(200));
        if (!sleep_active) {
            continue;
        }

        uint32_t elapsed_ms = (xTaskGetTickCount() - sleep_start_tick) * portTICK_PERIOD_MS;
        if (elapsed_ms < (uint32_t)SLEEP_TIMER_SEC * 1000) {
            continue;
        }

        ESP_LOGI(TAG, "Sleep timer: het gio, tat den dan dan");

        /* Đang chạy hiệu ứng thì dừng hiệu ứng, coi như đèn đang bật */
        if (current_effect != EFFECT_NONE) {
            set_effect(EFFECT_NONE);
            vTaskDelay(pdMS_TO_TICKS(250));     /* chờ effect_task khôi phục xong (EFFECT_IDLE_MS) */
            saved_power = true;
            apply_saved();
        }

        if (saved_power) {
            bool cancelled = false;
            for (int step = SLEEP_FADE_STEPS - 1; step >= 0; step--) {
                if (!sleep_active) {            /* người dùng hủy giữa chừng */
                    cancelled = true;
                    break;
                }
                app_light_set(saved_h, saved_s, saved_v * step / SLEEP_FADE_STEPS);
                vTaskDelay(pdMS_TO_TICKS(SLEEP_FADE_STEP_MS));
            }
            if (cancelled) {
                apply_saved();
                continue;
            }
            saved_power = false;
            apply_saved();                      /* trả lại màu/độ sáng cũ, nhưng ở trạng thái tắt */
            report_power(light_device, false);
        }

        sleep_active = false;
        report_power(sleep_device, false);
        ESP_LOGI(TAG, "Sleep timer: xong");
    }
}
#endif

/* ------------------------------ CALLBACKS ----------------------------- */

/* Đèn chính (Light): người dùng chỉnh tay -> dừng hiệu ứng */
static esp_err_t write_cb(const esp_rmaker_device_t *device, const esp_rmaker_param_t *param,
            const esp_rmaker_param_val_t val, void *priv_data, esp_rmaker_write_ctx_t *ctx)
{
    if (ctx) {
        ESP_LOGI(TAG, "Received write request via : %s", esp_rmaker_device_cb_src_to_str(ctx->src));
    }
    const char *device_name = esp_rmaker_device_get_name(device);
    const char *param_name = esp_rmaker_param_get_name(param);

    if (strcmp(param_name, ESP_RMAKER_DEF_POWER_NAME) == 0) {
        ESP_LOGI(TAG, "Received value = %s for %s - %s",
                val.val.b ? "true" : "false", device_name, param_name);
        saved_power = val.val.b;
        set_effect(EFFECT_NONE);
        apply_saved();
    } else if (strcmp(param_name, ESP_RMAKER_DEF_BRIGHTNESS_NAME) == 0) {
        ESP_LOGI(TAG, "Received value = %d for %s - %s",
                val.val.i, device_name, param_name);
        saved_v = val.val.i;
        if (current_effect == EFFECT_NONE) {
            app_light_set_brightness(val.val.i);
        }
    } else if (strcmp(param_name, ESP_RMAKER_DEF_HUE_NAME) == 0) {
        ESP_LOGI(TAG, "Received value = %d for %s - %s",
                val.val.i, device_name, param_name);
        saved_h = val.val.i;
        set_effect(EFFECT_NONE);
        apply_saved();
    } else if (strcmp(param_name, ESP_RMAKER_DEF_SATURATION_NAME) == 0) {
        ESP_LOGI(TAG, "Received value = %d for %s - %s",
                val.val.i, device_name, param_name);
        saved_s = val.val.i;
        set_effect(EFFECT_NONE);
        apply_saved();
    } else {
        /* Silently ignoring invalid params */
        return ESP_OK;
    }
    esp_rmaker_param_update_and_report(param, val);
    return ESP_OK;
}

/* Công tắc hiệu ứng: xác định hiệu ứng theo TÊN thiết bị
 * (priv_data không dùng được vì esp_rmaker_device_add_cb không truyền nó) */
static esp_err_t effect_write_cb(const esp_rmaker_device_t *device, const esp_rmaker_param_t *param,
            const esp_rmaker_param_val_t val, void *priv_data, esp_rmaker_write_ctx_t *ctx)
{
    if (strcmp(esp_rmaker_param_get_name(param), ESP_RMAKER_DEF_POWER_NAME) != 0) {
        return ESP_OK;
    }

    const char *dev_name = esp_rmaker_device_get_name(device);
    effect_t e = EFFECT_NONE;
    for (int i = 1; i < EFFECT_COUNT; i++) {
        if (strcmp(dev_name, effect_names[i]) == 0) {
            e = (effect_t)i;
            break;
        }
    }
    if (e == EFFECT_NONE) {
        ESP_LOGW(TAG, "Unknown effect device: %s", dev_name);
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Effect %s -> %s", effect_names[e], val.val.b ? "ON" : "OFF");

    if (val.val.b) {
        set_effect(e);
    } else if (current_effect == e) {
        set_effect(EFFECT_NONE);
    }
    esp_rmaker_param_update_and_report(param, val);
    return ESP_OK;
}

#if FW_LEVEL >= 2
/* Công tắc Sleep Timer (v1.2) */
static esp_err_t sleep_write_cb(const esp_rmaker_device_t *device, const esp_rmaker_param_t *param,
            const esp_rmaker_param_val_t val, void *priv_data, esp_rmaker_write_ctx_t *ctx)
{
    if (strcmp(esp_rmaker_param_get_name(param), ESP_RMAKER_DEF_POWER_NAME) != 0) {
        return ESP_OK;
    }

    if (val.val.b) {
        sleep_start_tick = xTaskGetTickCount();
        sleep_active = true;
        ESP_LOGI(TAG, "Sleep timer ON: tat den sau %d giay", SLEEP_TIMER_SEC);
    } else {
        sleep_active = false;
        ESP_LOGI(TAG, "Sleep timer OFF (huy hen gio)");
    }
    esp_rmaker_param_update_and_report(param, val);
    return ESP_OK;
}
#endif

/* ------------------------------ APP_MAIN ------------------------------ */

void app_main()
{
    int i = 0;
    esp_err_t err = ESP_OK;
    ESP_LOGI(TAG, "app_main");

    /**
     * @brief NVS Flash initialization
     */
    ESP_LOGI(TAG, "NVS Flash initialization");
    app_storage_init();

    /**
     * @brief Power Manager initialization
     * Phải gọi TRƯỚC app_driver_init() vì app_driver_init() gọi
     * app_light_set_power(true) -> acquire PM lock ngay.
     */
    app_pm_init();

    /**
     * @brief Application driver initialization
     */
    ESP_LOGI(TAG, "Application driver initialization");
    app_driver_init();

#if CONFIG_PM_ENABLE
    /* In bảng PM lock định kỳ, chạy ngay từ lúc boot */
    xTaskCreate(pm_dump_task, "pm_dump", 3072, NULL, 3, NULL);
#endif

    /* In version đang chạy + chớp LED báo boot (sau khi driver đèn đã init) */
    load_fw_version();
    show_boot_indicator();

    /**
     * @brief Initialize Wi-Fi. Note that, this should be called before esp_rmaker_init()
     */
    app_wifi_init();

    /* Đăng ký sự kiện OTA (sau app_wifi_init vì cần event loop mặc định) */
    esp_event_handler_register(RMAKER_OTA_EVENT, ESP_EVENT_ANY_ID, &ota_event_handler, NULL);

    /**
     * @brief Initialize the ESP RainMaker Agent.
     * Note that this should be called after app_wifi_init() but before app_wifi_start()
     * */
    esp_rmaker_config_t rainmaker_cfg = {
        .enable_time_sync = false,
    };
    esp_rmaker_node_t *node = esp_rmaker_node_init(&rainmaker_cfg, "ESP32-C3", "Lightbulb");
    if (!node) {
        ESP_LOGE(TAG, "Could not initialise node. Aborting!!!");
        vTaskDelay(pdMS_TO_TICKS(5000));
        abort();
    }

    /* Đèn chính */
    light_device = esp_rmaker_lightbulb_device_create("Light", NULL, DEFAULT_POWER);
    esp_rmaker_device_add_cb(light_device, write_cb, NULL);

    esp_rmaker_device_add_param(light_device, esp_rmaker_brightness_param_create(ESP_RMAKER_DEF_BRIGHTNESS_NAME, DEFAULT_BRIGHTNESS));
    esp_rmaker_device_add_param(light_device, esp_rmaker_hue_param_create(ESP_RMAKER_DEF_HUE_NAME, DEFAULT_HUE));
    esp_rmaker_device_add_param(light_device, esp_rmaker_saturation_param_create(ESP_RMAKER_DEF_SATURATION_NAME, DEFAULT_SATURATION));

    /* Tham số chỉ đọc hiện version firmware trên app RainMaker */
    esp_rmaker_param_t *fw_param = esp_rmaker_param_create("FW Version", NULL,
                                        esp_rmaker_str(fw_version), PROP_FLAG_READ);
    if (fw_param) {
        esp_rmaker_device_add_param(light_device, fw_param);
    }

    esp_rmaker_node_add_device(node, light_device);

    /* Các công tắc hiệu ứng (v1.0: 4 cái, v1.1 trở lên: thêm Police) */
    for (int e = 1; e < EFFECT_COUNT; e++) {
        effect_devices[e] = esp_rmaker_switch_device_create(effect_names[e], NULL, false);
        esp_rmaker_device_add_cb(effect_devices[e], effect_write_cb, NULL);
        esp_rmaker_node_add_device(node, effect_devices[e]);
    }

    /* Task chạy hiệu ứng */
    BaseType_t ok = xTaskCreate(effect_task, "effect", 4096, NULL, 5, NULL);
    ESP_LOGI(TAG, "xTaskCreate(effect) = %d (1 = OK)", ok);

#if FW_LEVEL >= 2
    /* v1.2: công tắc + task hẹn giờ tắt */
    sleep_device = esp_rmaker_switch_device_create("Sleep Timer", NULL, false);
    esp_rmaker_device_add_cb(sleep_device, sleep_write_cb, NULL);
    esp_rmaker_node_add_device(node, sleep_device);

    ok = xTaskCreate(sleep_task, "sleep", 4096, NULL, 4, NULL);
    ESP_LOGI(TAG, "xTaskCreate(sleep) = %d (1 = OK)", ok);
#endif

    /* Enable OTA */
    esp_rmaker_ota_config_t ota_config = {
        .server_cert = ota_server_cert,
    };
    /* OTA_USING_TOPICS: đẩy từ Dashboard RainMaker (cần quyền admin với node).
     * (OTA_USING_PARAMS cũ chỉ dùng được với CLI "otaupgrade") */
    ESP_LOGI(TAG, "OTA mode: TOPICS (dashboard) | FW %s", fw_version);
    esp_rmaker_ota_enable(&ota_config, OTA_USING_TOPICS);

    /* Enable timezone service which will be require for setting appropriate timezone
     * from the phone apps for scheduling to work correctly.
     * For more information on the various ways of setting timezone, please check
     * https://rainmaker.espressif.com/docs/time-service.html.
     */
    esp_rmaker_timezone_service_enable();

    /* Enable scheduling. */
    esp_rmaker_schedule_enable();

    /* Start the ESP RainMaker Agent */
    esp_rmaker_start();

    /* Start the Wi-Fi.
     * If the node is provisioned, it will start connection attempts,
     * else, it will start Wi-Fi provisioning. The function will return
     * after a connection has been successfully established
     */
    err = app_wifi_start(POP_TYPE_RANDOM);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Could not start Wifi. Aborting!!!");
        vTaskDelay(pdMS_TO_TICKS(5000));
        abort();
    }

    /* Xem kiểu Wi-Fi modem-sleep đang dùng (sách 12.2.1):
     * 0 = NONE, 1 = MIN_MODEM (mặc định ESP-IDF), 2 = MAX_MODEM.
     * Muốn đúng như sách thì bỏ comment dòng esp_wifi_set_ps bên dưới. */
    // esp_wifi_set_ps(WIFI_PS_MAX_MODEM);
    wifi_ps_type_t ps = WIFI_PS_NONE;
    if (esp_wifi_get_ps(&ps) == ESP_OK) {
        ESP_LOGI(TAG, "Wi-Fi PS type = %d (0=NONE, 1=MIN_MODEM, 2=MAX_MODEM)", (int)ps);
    }

    /* Chỉ MỘT vòng while(1). Bảng PM lock do pm_dump_task in. */
    while (1) {
        ESP_LOGI(TAG, "[%02d] FW %s - Hello world!", i++, fw_version);
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}