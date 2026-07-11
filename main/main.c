#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_err.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_system.h"

#include "aht20.h"
#include "lcd.h"
#include "rtc_ds3231.h"

#include "lvgl.h"
#include "esp_lvgl_port.h"

#include "ui.h"
#include "ui_clock.h"
#include "clock.h"
#include "dfplayer.h"
#include "app_wifi.h"
#include "app_bluetooth.h"
#include "app_control.h"
#include "app_weather.h"
#include "app_smoke.h"
#include "app_security.h"
#include "app_microphone.h"
#include "app_voice.h"

static const char *TAG = "APP";
#define APP_ENABLE_BLE 1
#define APP_ENABLE_WIFI 0
#define APP_ENABLE_WEATHER 0
#define APP_ENABLE_AHT20 1
#define APP_ENABLE_DFPLAYER 1
#define APP_ENABLE_SMOKE 1
#define APP_ENABLE_SECURITY 1
#define APP_ENABLE_MICROPHONE 1
#define APP_ENABLE_VOICE 0
static void app_log_heap(const char *stage)
{
    ESP_LOGI(TAG,
             "heap %s: internal=%u psram=%u largest=%u",
             stage,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
}

static bool app_aht20_data_valid(const aht20_data_t *sensor_data)
{
    if (sensor_data == NULL) {
        return false;
    }

    return sensor_data->temperature_c >= -40.0f &&
           sensor_data->temperature_c <= 85.0f &&
           sensor_data->humidity_percent >= 0.0f &&
           sensor_data->humidity_percent <= 100.0f;
}

static int8_t app_round_temperature(float value)
{
    int rounded = (int)(value >= 0.0f ? value + 0.5f : value - 0.5f);

    if (rounded < -40) {
        rounded = -40;
    } else if (rounded > 85) {
        rounded = 85;
    }

    return (int8_t)rounded;
}

static uint8_t app_round_humidity(float value)
{
    int rounded = (int)(value + 0.5f);

    if (rounded < 0) {
        rounded = 0;
    } else if (rounded > 100) {
        rounded = 100;
    }

    return (uint8_t)rounded;
}

static bool app_update_temperature_humidity(const aht20_data_t *sensor_data)
{
    ui_clock_data_t ui_data;

    if (!app_aht20_data_valid(sensor_data)) {
        return false;
    }

    ui_clock_get_data(&ui_data);
    ui_data.temperature = app_round_temperature(sensor_data->temperature_c);
    ui_data.humidity = app_round_humidity(sensor_data->humidity_percent);
    ui_clock_set_data(&ui_data);
    return true;
}

static void lvgl_touch_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    static lv_point_t last_point = {0, 0};
    uint16_t x = 0;
    uint16_t y = 0;

    (void)indev;

    if (lcd_ctp_get_xy(&x, &y)) {
        last_point.x = x;
        last_point.y = y;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }

    data->point = last_point;
}

static esp_err_t app_lvgl_display_init(void)
{
    ESP_ERROR_CHECK(lcd_init());

    const lvgl_port_cfg_t lvgl_cfg = ESP_LVGL_PORT_INIT_CONFIG();
    ESP_ERROR_CHECK(lvgl_port_init(&lvgl_cfg));

    const lvgl_port_display_cfg_t disp_cfg = {
        .io_handle = lcd_get_panel_io_handle(),
        .panel_handle = lcd_get_panel_handle(),

        .buffer_size = 320 * 20,
        .double_buffer = false,

        .hres = 320,
        .vres = 240,

        .monochrome = false,
        .color_format = LV_COLOR_FORMAT_RGB565,

        .rotation = {
            .swap_xy = true,
            .mirror_x = true,
            .mirror_y = true,
        },

        .flags = {
            .buff_dma = true,
            .swap_bytes = true,
        }
    };

    lv_disp_t *disp = lvgl_port_add_disp(&disp_cfg);
    if (disp == NULL) {
        return ESP_FAIL;
    }

    lcd_ctp_init();

    lv_indev_t *indev = lv_indev_create();
    if (indev == NULL) {
        return ESP_FAIL;
    }

    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, lvgl_touch_read_cb);
    lv_indev_set_display(indev, disp);

    return ESP_OK;
}

void app_main(void)
{
    aht20_data_t aht20_data;
    uint8_t aht20_log_ticks = 0;

    ESP_LOGW(TAG, "reset reason=%d", (int)esp_reset_reason());

    esp_err_t rtc_ret = rtc_ds3231_init();
    if (rtc_ret == ESP_OK) {
        rtc_ret = rtc_ds3231_sync_system_time();
    }

    if (rtc_ret != ESP_OK) {
        ESP_LOGW(TAG, "RTC time sync skipped: %s", esp_err_to_name(rtc_ret));
    }

    if (APP_ENABLE_AHT20) {
        esp_err_t aht20_ret = aht20_init();
        if (aht20_ret != ESP_OK) {
            ESP_LOGW(TAG, "AHT20 init skipped: %s", esp_err_to_name(aht20_ret));
        }
    } else {
        ESP_LOGW(TAG, "AHT20 disabled for reset isolation test");
    }

    ESP_ERROR_CHECK(app_lvgl_display_init());
    app_log_heap("after lvgl");

    ui_init();
    clock_alarm_init();

    if (APP_ENABLE_WIFI) {
        esp_err_t wifi_ret = app_wifi_init();
        if (wifi_ret != ESP_OK) {
            ESP_LOGW(TAG, "WiFi init skipped: %s", esp_err_to_name(wifi_ret));
        } else {
            esp_err_t api_ret = app_control_http_start();
            if (api_ret != ESP_OK) {
                ESP_LOGW(TAG, "HTTP API init skipped: %s", esp_err_to_name(api_ret));
            }
        }
        app_log_heap("after wifi");
    } else {
        ESP_LOGW(TAG, "WiFi/HTTP disabled for reset isolation test");
    }

    if (APP_ENABLE_WEATHER) {
        esp_err_t weather_ret = app_weather_start();
        if (weather_ret != ESP_OK) {
            ESP_LOGW(TAG, "Weather task init skipped: %s", esp_err_to_name(weather_ret));
        }
        app_log_heap("after weather");
    } else {
        ESP_LOGW(TAG, "Weather disabled for reset isolation test");
    }

    if (APP_ENABLE_BLE) {
        esp_err_t bt_ret = app_bluetooth_init_ble();
        if (bt_ret != ESP_OK) {
            ESP_LOGW(TAG, "Bluetooth init skipped: %s", esp_err_to_name(bt_ret));
        }
        app_log_heap("after ble");
    } else {
        ESP_LOGW(TAG, "Bluetooth disabled for reset isolation test");
    }

    if (APP_ENABLE_DFPLAYER) {
        esp_err_t dfplayer_ret = dfplayer_init();
        if (dfplayer_ret != ESP_OK) {
            ESP_LOGW(TAG, "DFPlayer init skipped: %s", esp_err_to_name(dfplayer_ret));
        }
    } else {
        ESP_LOGW(TAG, "DFPlayer disabled for reset isolation test");
    }

    if (APP_ENABLE_SMOKE) {
        esp_err_t smoke_ret = app_smoke_start();
        if (smoke_ret != ESP_OK) {
            ESP_LOGW(TAG, "Smoke monitor init skipped: %s", esp_err_to_name(smoke_ret));
        }
    } else {
        ESP_LOGW(TAG, "Smoke monitor disabled for reset isolation test");
    }

    if (APP_ENABLE_SECURITY) {
        esp_err_t security_ret = app_security_start();
        if (security_ret != ESP_OK) {
            ESP_LOGW(TAG, "Security monitor init skipped: %s", esp_err_to_name(security_ret));
        }
    } else {
        ESP_LOGW(TAG, "Security monitor disabled for reset isolation test");
    }
    app_log_heap("after app tasks");
    if (APP_ENABLE_VOICE) {
        esp_err_t voice_ret = app_voice_start();
        if (voice_ret != ESP_OK) {
            ESP_LOGW(TAG, "Voice init skipped: %s", esp_err_to_name(voice_ret));
        }
        app_log_heap("after voice");
    } else if (APP_ENABLE_MICROPHONE) {
        esp_err_t mic_ret = app_microphone_start();
        if (mic_ret != ESP_OK) {
            ESP_LOGW(TAG, "Microphone init skipped: %s", esp_err_to_name(mic_ret));
        }
        app_log_heap("after microphone");
    }

    while (1) {
        if (APP_ENABLE_AHT20 && ++aht20_log_ticks >= 5) {
            aht20_log_ticks = 0;
            if (aht20_read(&aht20_data) == ESP_OK) {
                if (!app_update_temperature_humidity(&aht20_data)) {
                    ESP_LOGW(TAG,
                             "AHT20 data out of range: temperature=%.1fC humidity=%.1f%%",
                             aht20_data.temperature_c,
                             aht20_data.humidity_percent);
                }                ESP_LOGI(TAG,
                         "AHT20 temperature=%.1fC humidity=%.1f%%",
                         aht20_data.temperature_c,
                         aht20_data.humidity_percent);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}








