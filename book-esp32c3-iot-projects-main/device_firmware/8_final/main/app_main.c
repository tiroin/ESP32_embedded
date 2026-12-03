/* ESP32-C3 RainMaker Light + hiệu ứng + OTA + Power Management + Insights (bài 7)
 *                      + CÂY THÔNG NOEL WS2815 + BÀN XOAY L298N (bài 8)
 *
 * Dùng chung cho bài 1-8. Chọn phần cứng trong app_config.h:
 *   APP_HW_XMAS = 0 : bài 1-7, đèn RGB PWM (light_driver)
 *   APP_HW_XMAS = 1 : bài 8, dây LED WS2815 từng bóng + bàn xoay
 *                     (light_driver_final + motor_driver_final)
 *
 *   v1.0 : 4 hiệu ứng gốc  (Rainbow, Disco, Blink, Breathing)
 *   v1.1 : + hiệu ứng Police (đỏ/xanh dương chớp luân phiên)
 *   v1.2 : + Sleep Timer (hẹn giờ: đèn mờ dần rồi tự tắt)
 *   (chỉ bài 8): + Xmas, Twinkle, Chase (từng bóng), Rainbow chạy dọc dây, thiết bị Turntable
 *
 * Power management (chương 12): app_pm_init() + PM lock APB khi đèn bật
 * (xem app_pm.c, app_driver.c). Cần bật trong menuconfig:
 *   CONFIG_PM_ENABLE, CONFIG_FREERTOS_USE_TICKLESS_IDLE
 *   (tuỳ chọn khi debug) CONFIG_PM_PROFILING
 *
 * ESP Insights (bài 7): app_insights_enable() trước esp_rmaker_start().
 *   Cần bật CONFIG_ESP_INSIGHTS_ENABLED=y và time sync (enable_time_sync = true)
 *
 * This example code is in the Public Domain (or CC0 licensed, at your option.)
 */
// idf.py -p COM9 erase-flash
// nhớ set RAIMAKER_PATH=E:\esp-rainmaker
// ESP_RMAKER_ENABLE_CHALLENGE_RESPONSE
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
#include "esp_rmaker_utils.h"

#include "app_wifi.h"
#include "app_storage.h"
#include "app_priv.h"
#include "app_insights.h"
#include "app_config.h"                /* APP_HW_XMAS: chọn phần cứng bài 1-7 hay bài 8 */
#if APP_HW_XMAS
#include "light_driver_final.h"        /* API từng bóng (light_final_pixel_hsv, ...) */
#include "motor_driver_final.h"        /* bàn xoay (L298N) */
#endif
#include "esp_diagnostics.h"           /* ESP_DIAG_EVENT: event tuy chinh len Insights */
#include "esp_diagnostics_variables.h"   /* variable: do sang, mau... len Insights */

#if APP_HW_XMAS
static const char *TAG = "xmas_tree";
#else
static const char *TAG = "rainmaker_insight";
#endif

/* Tag cua ESP_DIAG_EVENT: Insights chi luu toi da 16 ky tu,
 * ma "rainmaker_insight" dai 17 ky tu nen dung tag ngan rieng cho event */
#define EVT_TAG             "light"

/* Tag cua variable (toi da 16 ky tu; key cua tung variable cung toi da 16 ky tu) */
#define VAR_TAG             "light"

/* esp-insights co 2 bo API variable, tuy menuconfig:
 *  - CONFIG_ESP_INSIGHTS_META_VERSION_10 = y (metadata 1.0, DANG DUNG o du an nay):
 *      esp_diag_variable_add_unit(key, unit), esp_diag_variable_add_int(key, val)...
 *  - metadata 2.0: esp_diag_variable_add_unit(tag, key, unit), esp_diag_variable_report_int(tag, key, val)...
 * Macro ben duoi chon dung bo API theo cau hinh, nen code build duoc ca hai truong hop. */
#ifdef CONFIG_ESP_INSIGHTS_META_VERSION_10
#define VAR_ADD_UNIT(key, unit)     esp_diag_variable_add_unit((key), (unit))
#define VAR_REPORT_BOOL(key, v)     esp_diag_variable_add_bool((key), (v))
#define VAR_REPORT_INT(key, v)      esp_diag_variable_add_int((key), (v))
#define VAR_REPORT_STR(key, v)      esp_diag_variable_add_str((key), (v))
#else
#define VAR_ADD_UNIT(key, unit)     esp_diag_variable_add_unit(VAR_TAG, (key), (unit))
#define VAR_REPORT_BOOL(key, v)     esp_diag_variable_report_bool(VAR_TAG, (key), (v))
#define VAR_REPORT_INT(key, v)      esp_diag_variable_report_int(VAR_TAG, (key), (v))
#define VAR_REPORT_STR(key, v)      esp_diag_variable_report_str(VAR_TAG, (key), (v))
#endif

extern const char ota_server_cert[] asm("_binary_server_crt_start");

/* ------------------------------ PHIÊN BẢN ----------------------------- */
/* Đổi FW_LEVEL thì phải đổi PROJECT_VER trong CMakeLists.txt cho khớp:
 *   FW_LEVEL 0 -> "1.0",  1 -> "1.1",  2 -> "1.2"
 * Bài 7 gốc dùng FW_LEVEL 1 (PROJECT_VER "1.1"). Bài 8 dùng 2 (PROJECT_VER "1.2"). */
#define FW_LEVEL            2

#if (FW_LEVEL < 0) || (FW_LEVEL > 2)
#error "FW_LEVEL phai la 0, 1 hoac 2"
#endif

static const char *const fw_level_ver[] = { "1.0", "1.1", "1.2" };

/* ------------------------------ CẤU HÌNH ------------------------------ */

/* Rainbow: ms mỗi bước (nhỏ hơn = nhanh hơn). Nên >= fade của driver */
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

/* Canh bao len Insights (health_check, chay moi 5 giay):
 * - heap con it hon LOW_HEAP_BYTES  -> ESP_LOGW
 * - RSSI Wi-Fi yeu hon WEAK_RSSI_DBM -> ESP_LOGW
 * Muon thu canh bao ngay: tam doi WEAK_RSSI_DBM thanh -30 (luc nao cung "yeu") */
#define LOW_HEAP_BYTES      40000
#define WEAK_RSSI_DBM       (-50)

#if APP_HW_XMAS
/* ---- BÀI 8: hiệu ứng Noel (từng bóng) ---- */

/* Xmas: đỏ / xanh lá xen kẽ, dịch chuyển 1 bóng mỗi bước */
#define XMAS_STEP_MS        400
#define XMAS_GROUP          2       /* số bóng liên tiếp mỗi màu */

/* Twinkle: nền xanh lá tối, các bóng ngẫu nhiên lấp lánh */
#define TWINKLE_STEP_MS     120
#define TWINKLE_DIV         15      /* số bóng lấp lánh = tổng bóng / TWINKLE_DIV */

/* Chase: đoạn sáng chạy dọc dây trên nền xanh tối */
#define CHASE_LEN           8
#define CHASE_STEP_MS       30
#endif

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
#if APP_HW_XMAS
    EFFECT_XMAS,            /* bài 8 */
    EFFECT_TWINKLE,         /* bài 8 */
    EFFECT_CHASE,           /* bài 8 */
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
#if APP_HW_XMAS
    [EFFECT_XMAS]      = "Xmas",
    [EFFECT_TWINKLE]   = "Twinkle",
    [EFFECT_CHASE]     = "Chase",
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

#if APP_HW_XMAS
/* Bài 8: thiết bị bàn xoay (motor L298N) */
static esp_rmaker_device_t *turntable_device;
#endif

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

/* ------------------------------ CANH BAO ------------------------------ */

/* Kiem tra suc khoe: chi canh bao 1 lan khi vuot nguong, het het nguong moi canh bao lai
 * (tranh spam log len Insights). ESP_LOGW duoc Insights thu thanh "warning log". */
static void health_check(void)
{
    static bool heap_warned = false;
    static bool rssi_warned = false;

    uint32_t free_heap = esp_get_free_heap_size();
    if (free_heap < LOW_HEAP_BYTES) {
        if (!heap_warned) {
            ESP_LOGW(TAG, "Heap thap: con %u byte", (unsigned)free_heap);
            heap_warned = true;
        }
    } else if (free_heap > LOW_HEAP_BYTES + 5000) {
        heap_warned = false;
    }

    wifi_ap_record_t ap;
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        if (ap.rssi < WEAK_RSSI_DBM) {
            if (!rssi_warned) {
                ESP_LOGW(TAG, "Wi-Fi yeu: RSSI %d dBm", ap.rssi);
                rssi_warned = true;
            }
        } else if (ap.rssi > WEAK_RSSI_DBM + 5) {
            rssi_warned = false;
        }
    }
}

/* ------------------------------ VARIABLE INSIGHTS --------------------- */

/* Dang ky 1 variable (tab "Variables" tren dashboard Insights) */
static void reg_var(const char *key, const char *label, esp_diag_data_type_t type, const char *unit)
{
    esp_err_t r = esp_diag_variable_register(VAR_TAG, key, label, "light", type);
    if (r != ESP_OK) {
        ESP_LOGW(TAG, "Dang ky variable '%s' that bai: %s", key, esp_err_to_name(r));
        return;
    }
    if (unit) {
        VAR_ADD_UNIT(key, unit);
    }
}

/* Goi 1 lan SAU app_insights_enable() va TRUOC esp_rmaker_start() */
static void register_light_variables(void)
{
    reg_var("power",      "Den bat/tat",        ESP_DIAG_DATA_TYPE_BOOL, NULL);
    reg_var("brightness", "Do sang",            ESP_DIAG_DATA_TYPE_INT,  "%");
    reg_var("hue",        "Mau (hue)",          ESP_DIAG_DATA_TYPE_INT,  "deg");
    reg_var("saturation", "Do bao hoa mau",     ESP_DIAG_DATA_TYPE_INT,  "%");
    reg_var("effect",     "Hieu ung dang chay", ESP_DIAG_DATA_TYPE_STR,  NULL);
}

/* Bao variable len Insights KHI GIA TRI DOI (force = true: bao het, dung cho lan dau). */
static void report_variables(bool force)
{
    static int last_power = -1;
    static int last_v = -1, last_h = -1, last_s = -1;
    static int last_effect = -1;

    /* Khi ép buộc báo cáo lần đầu, xóa sạch lịch sử để đảm bảo các lệnh VAR_REPORT thực thi */
    if (force) {
        last_power = -1;
        last_v = -1;
        last_h = -1;
        last_s = -1;
        last_effect = -1;
    }

    int power = saved_power ? 1 : 0;
    if (force || power != last_power) {
        VAR_REPORT_BOOL("power", saved_power);
        last_power = power;
    }
    if (force || (int)saved_v != last_v) {
        VAR_REPORT_INT("brightness", saved_v);
        last_v = saved_v;
    }
    if (force || (int)saved_h != last_h) {
        VAR_REPORT_INT("hue", saved_h);
        last_h = saved_h;
    }
    if (force || (int)saved_s != last_s) {
        VAR_REPORT_INT("saturation", saved_s);
        last_s = saved_s;
    }
    int e = (int)current_effect;
    if (force || e != last_effect) {
        VAR_REPORT_STR("effect", effect_names[e]);
        last_effect = e;
    }
}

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
        ESP_LOGI(TAG, "  APP_HW_XMAS: %d", APP_HW_XMAS);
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

/* Báo tiến trình OTA qua log + LED. */
static void ota_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    switch (id) {
    case RMAKER_OTA_EVENT_STARTING:
        ESP_LOGI(TAG, "OTA: bat dau");
        ESP_DIAG_EVENT(EVT_TAG, "OTA bat dau, dang chay FW %s", fw_version);
        break;
    case RMAKER_OTA_EVENT_IN_PROGRESS:
        ESP_LOGI(TAG, "OTA: dang tai firmware...");
        set_effect(EFFECT_BREATHING);       /* đèn "thở" trong lúc tải */
        break;
    case RMAKER_OTA_EVENT_SUCCESSFUL:
        ESP_LOGI(TAG, "OTA: thanh cong, sap reboot");
        ESP_DIAG_EVENT(EVT_TAG, "OTA thanh cong, FW cu %s, sap reboot", fw_version);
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
#if APP_HW_XMAS
            /* Bài 8: cầu vồng chạy dọc dây, mỗi bóng lệch hue một chút */
            int n = light_final_count();
            uint16_t base = 0;
            while (current_effect == e) {
                for (int i = 0; i < n; i++) {
                    light_final_pixel_hsv(i, (base + i * 360 / n) % 360, 100, saved_v);
                }
                light_final_show();
                base = (base + 3) % 360;
                if (!wait_ms(e, RAINBOW_STEP_MS)) break;
            }
#else
            uint16_t hue = 0;
            while (current_effect == e) {
                app_light_set(hue, 100, saved_v);   /* 1 lệnh HSV duy nhất */
                hue = (hue + 1) % 360;
                if (!wait_ms(e, RAINBOW_STEP_MS)) break;
            }
#endif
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

#if APP_HW_XMAS
        case EFFECT_XMAS: {
            /* Bài 8: đỏ / xanh lá xen kẽ, nhường dần theo dây */
            int n = light_final_count();
            int shift = 0;
            while (current_effect == e) {
                for (int i = 0; i < n; i++) {
                    uint16_t hue = (((i + shift) / XMAS_GROUP) % 2 == 0) ? 0 : 120;
                    light_final_pixel_hsv(i, hue, 100, saved_v);
                }
                light_final_show();
                shift++;
                if (!wait_ms(e, XMAS_STEP_MS)) break;
            }
            break;
        }

        case EFFECT_TWINKLE: {
            /* Bài 8: nền xanh lá tối, vài bóng ngẫu nhiên sáng vàng/đỏ nhạt */
            int n = light_final_count();
            int sparks = n / TWINKLE_DIV;
            if (sparks < 1) sparks = 1;
            while (current_effect == e) {
                light_final_fill_hsv(120, 100, saved_v / 5);
                for (int k = 0; k < sparks; k++) {
                    int idx = (int)(esp_random() % (uint32_t)n);
                    uint16_t hue = (esp_random() & 1) ? 50 : 0;     /* vàng hoặc đỏ */
                    light_final_pixel_hsv(idx, hue, 30, saved_v);   /* bão hoà thấp = gần trắng */
                }
                light_final_show();
                if (!wait_ms(e, TWINKLE_STEP_MS)) break;
            }
            break;
        }

        case EFFECT_CHASE: {
            /* Bài 8: đoạn đỏ dài CHASE_LEN chạy dọc dây trên nền xanh lá tối */
            int n = light_final_count();
            int pos = 0;
            while (current_effect == e) {
                for (int i = 0; i < n; i++) {
                    int d = (i - pos + n) % n;
                    if (d < CHASE_LEN) {
                        light_final_pixel_hsv(i, 0, 100, saved_v);
                    } else {
                        light_final_pixel_hsv(i, 120, 100, saved_v / 6);
                    }
                }
                light_final_show();
                pos = (pos + 1) % n;
                if (!wait_ms(e, CHASE_STEP_MS)) break;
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
                ESP_DIAG_EVENT(EVT_TAG, "Sleep Timer bi huy giua luc mo dan");
                apply_saved();
                continue;
            }
            saved_power = false;
            apply_saved();                      /* trả lại màu/độ sáng cũ, nhưng ở trạng thái tắt */
            report_power(light_device, false);
        }

        sleep_active = false;
        report_power(sleep_device, false);
#if APP_HW_XMAS
        motor_final_set_enabled(false);         /* bài 8: dừng bàn xoay cùng lúc tắt đèn */
        report_power(turntable_device, false);
#endif
        ESP_LOGI(TAG, "Sleep timer: xong");
        ESP_DIAG_EVENT(EVT_TAG, "Sleep Timer xong, den da tat");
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
        ESP_DIAG_EVENT(EVT_TAG, "Den chinh: %s", val.val.b ? "BAT" : "TAT");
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

/* Công tắc hiệu ứng */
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
    ESP_DIAG_EVENT(EVT_TAG, "Hieu ung %s: %s", effect_names[e], val.val.b ? "BAT" : "TAT");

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
        ESP_DIAG_EVENT(EVT_TAG, "Sleep Timer BAT: tat den sau %d giay", SLEEP_TIMER_SEC);
    } else {
        sleep_active = false;
        ESP_LOGI(TAG, "Sleep timer OFF (huy hen gio)");
        ESP_DIAG_EVENT(EVT_TAG, "Sleep Timer TAT (huy hen gio)");
    }
    esp_rmaker_param_update_and_report(param, val);
    return ESP_OK;
}
#endif

#if APP_HW_XMAS
/* ------------------------------ BÀN XOAY (bài 8) ---------------------- */

#define TURNTABLE_SPEED_NAME     "Speed"
#define TURNTABLE_REVERSE_NAME   "Reverse"
#define TURNTABLE_DEFAULT_SPEED  30         /* 0-100, ánh xạ vào MOTOR_MIN_DUTY..MOTOR_MAX_DUTY */

/* Bật/tắt, tốc độ (thanh trượt 0-100), đảo chiều */
static esp_err_t turntable_write_cb(const esp_rmaker_device_t *device, const esp_rmaker_param_t *param,
            const esp_rmaker_param_val_t val, void *priv_data, esp_rmaker_write_ctx_t *ctx)
{
    const char *pname = esp_rmaker_param_get_name(param);

    if (strcmp(pname, ESP_RMAKER_DEF_POWER_NAME) == 0) {
        ESP_LOGI(TAG, "Turntable -> %s", val.val.b ? "ON" : "OFF");
        ESP_DIAG_EVENT(EVT_TAG, "Ban xoay: %s", val.val.b ? "BAT" : "TAT");
        motor_final_set_enabled(val.val.b);
    } else if (strcmp(pname, TURNTABLE_SPEED_NAME) == 0) {
        ESP_LOGI(TAG, "Turntable speed = %d", val.val.i);
        motor_final_set_speed((uint8_t)val.val.i);
    } else if (strcmp(pname, TURNTABLE_REVERSE_NAME) == 0) {
        ESP_LOGI(TAG, "Turntable reverse = %s", val.val.b ? "true" : "false");
        ESP_DIAG_EVENT(EVT_TAG, "Ban xoay chieu: %s", val.val.b ? "NGUOC" : "THUAN");
        motor_final_set_reverse(val.val.b);
    } else {
        return ESP_OK;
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
        .enable_time_sync = true,       /* Insights cần đồng bộ thời gian */
    };
    esp_rmaker_node_t *node = esp_rmaker_node_init(&rainmaker_cfg, APP_NODE_NAME, "Lightbulb");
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

    /* Các công tắc hiệu ứng (4 gốc, + Police nếu v1.1 trở lên, + Xmas/Twinkle/Chase ở bài 8) */
    for (int e = 1; e < EFFECT_COUNT; e++) {
        effect_devices[e] = esp_rmaker_switch_device_create(effect_names[e], NULL, false);
        esp_rmaker_device_add_cb(effect_devices[e], effect_write_cb, NULL);
        esp_rmaker_node_add_device(node, effect_devices[e]);
    }

#if APP_HW_XMAS
    /* Bài 8: bàn xoay = công tắc Power + thanh trượt Speed + công tắc Reverse */
    turntable_device = esp_rmaker_switch_device_create("Turntable", NULL, false);
    esp_rmaker_device_add_cb(turntable_device, turntable_write_cb, NULL);

    esp_rmaker_param_t *spd_param = esp_rmaker_param_create(TURNTABLE_SPEED_NAME, ESP_RMAKER_PARAM_SPEED,
                                        esp_rmaker_int(TURNTABLE_DEFAULT_SPEED),
                                        PROP_FLAG_READ | PROP_FLAG_WRITE);
    if (spd_param) {
        esp_rmaker_param_add_ui_type(spd_param, ESP_RMAKER_UI_SLIDER);
        esp_rmaker_param_add_bounds(spd_param, esp_rmaker_int(0), esp_rmaker_int(100), esp_rmaker_int(1));
        esp_rmaker_device_add_param(turntable_device, spd_param);
    }
    esp_rmaker_param_t *rev_param = esp_rmaker_param_create(TURNTABLE_REVERSE_NAME, NULL,
                                        esp_rmaker_bool(false),
                                        PROP_FLAG_READ | PROP_FLAG_WRITE);
    if (rev_param) {
        esp_rmaker_param_add_ui_type(rev_param, ESP_RMAKER_UI_TOGGLE);
        esp_rmaker_device_add_param(turntable_device, rev_param);
    }
    esp_rmaker_node_add_device(node, turntable_device);
    motor_final_set_speed(TURNTABLE_DEFAULT_SPEED);     /* động cơ vẫn dừng cho tới khi bật công tắc */
#endif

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
    ESP_LOGI(TAG, "OTA mode: TOPICS (dashboard) | FW %s", fw_version);
    esp_rmaker_ota_enable(&ota_config, OTA_USING_TOPICS);

    /* Enable timezone service & scheduling */
    esp_rmaker_timezone_service_enable();
    esp_rmaker_schedule_enable();

    /* Enable Insights. Phải gọi trước esp_rmaker_start */
    app_insights_enable();

    /* Đảm bảo Insights thu log error, warning và event */
    esp_diag_log_hook_enable(ESP_DIAG_LOG_TYPE_ERROR | ESP_DIAG_LOG_TYPE_WARNING | ESP_DIAG_LOG_TYPE_EVENT);
    ESP_DIAG_EVENT(EVT_TAG, "Boot: FW %s", fw_version);

    /* Chỉ đăng ký tên các biến trước khi start RainMaker (CHƯA báo giá trị lúc này) */
    register_light_variables();

    /* Start the ESP RainMaker Agent */
    esp_rmaker_start();

    /* Start the Wi-Fi */
    err = app_wifi_start(POP_TYPE_RANDOM);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Could not start Wifi. Aborting!!!");
        vTaskDelay(pdMS_TO_TICKS(5000));
        abort();
    }

    wifi_ps_type_t ps = WIFI_PS_NONE;
    if (esp_wifi_get_ps(&ps) == ESP_OK) {
        ESP_LOGI(TAG, "Wi-Fi PS type = %d (0=NONE, 1=MIN_MODEM, 2=MAX_MODEM)", (int)ps);
    }

    /* Đợi kết nối Wi-Fi & đồng bộ thời gian SNTP xong hẳn để mốc thời gian báo cáo được chuẩn xác */
    ESP_LOGI(TAG, "Dang cho dong bo thoi gian SNTP cho Insights...");
    esp_rmaker_time_wait_for_sync(10);

    /* GỬI GIÁ TRỊ BAN ĐẦU LÊN INSIGHTS (Sau khi đã có Wi-Fi và thời gian chuẩn) */
    report_variables(true);

    /* Vòng lặp chính */
    while (1) {
        ESP_LOGI(TAG, "[%02d] FW %s - Running main loop...", i++, fw_version);
        health_check();
        report_variables(false);
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}