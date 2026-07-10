#include "app_smoke.h"

#include <stdio.h>
#include <string.h>

#include "clock.h"
#include "dfplayer.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "led.h"
#include "ui_clock.h"

#define APP_SMOKE_ADC_UNIT ADC_UNIT_1
#define APP_SMOKE_SAMPLE_MS 1000
#define APP_SMOKE_DEFAULT_THRESHOLD 2600
#define APP_SMOKE_ALARM_CONFIRM_COUNT 3
#define APP_SMOKE_ALARM_CLEAR_COUNT 8
#define APP_SMOKE_DFPLAYER_TRACK 2
#define APP_SMOKE_LED_BLINK_MS 300

static const char *TAG = "APP_SMOKE";
static adc_oneshot_unit_handle_t s_adc_handle;
static TimerHandle_t s_smoke_timer;
static TimerHandle_t s_led_timer;
static app_smoke_status_t s_status = {
    .threshold = APP_SMOKE_DEFAULT_THRESHOLD,
};
static uint8_t s_over_threshold_count;
static uint8_t s_under_threshold_count;
static bool s_alert_audio_played;

static void app_smoke_update_ui(void)
{
    ui_clock_data_t data;

    ui_clock_get_data(&data);
    data.smoke_value = s_status.filtered;
    ui_clock_set_data(&data);
}

static void app_smoke_led_timer_cb(TimerHandle_t timer)
{
    (void)timer;

    if (s_status.alarm_active) {
        LED_TOGGLE();
    } else {
        LED(1);
    }
}

static void app_smoke_enter_alarm(void)
{
    if (s_status.alarm_active) {
        return;
    }

    s_status.alarm_active = true;
    s_status.alarm_count++;
    s_alert_audio_played = false;

    if (s_led_timer != NULL) {
        xTimerStart(s_led_timer, 0);
    }

    if (!s_alert_audio_played) {
        esp_err_t ret = dfplayer_play_track(APP_SMOKE_DFPLAYER_TRACK);
        if (ret == ESP_OK) {
            s_alert_audio_played = true;
        } else {
            ESP_LOGW(TAG, "fire alarm audio skipped: %s", esp_err_to_name(ret));
        }
    }

    ESP_LOGW(TAG,
             "fire alarm active: smoke=%u threshold=%u",
             s_status.filtered,
             s_status.threshold);
}

static void app_smoke_clear_alarm(void)
{
    if (!s_status.alarm_active) {
        return;
    }

    s_status.alarm_active = false;
    s_over_threshold_count = 0;
    s_under_threshold_count = 0;
    LED(1);

    if (s_led_timer != NULL) {
        xTimerStop(s_led_timer, 0);
    }

    ESP_LOGI(TAG, "fire alarm cleared: smoke=%u", s_status.filtered);
}

static void app_smoke_timer_cb(TimerHandle_t timer)
{
    (void)timer;

    int raw = 0;
    esp_err_t ret = adc_oneshot_read(s_adc_handle, APP_SMOKE_ADC_CHANNEL, &raw);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "read smoke adc failed: %s", esp_err_to_name(ret));
        return;
    }

    if (raw < 0) {
        raw = 0;
    } else if (raw > 4095) {
        raw = 4095;
    }

    s_status.raw = (uint16_t)raw;
    if (s_status.filtered == 0) {
        s_status.filtered = s_status.raw;
    } else {
        s_status.filtered = (uint16_t)(((uint32_t)s_status.filtered * 3U + s_status.raw) / 4U);
    }

    app_smoke_update_ui();

    if (s_status.filtered >= s_status.threshold) {
        if (s_over_threshold_count < APP_SMOKE_ALARM_CONFIRM_COUNT) {
            s_over_threshold_count++;
        }
        s_under_threshold_count = 0;
    } else {
        if (s_under_threshold_count < APP_SMOKE_ALARM_CLEAR_COUNT) {
            s_under_threshold_count++;
        }
        s_over_threshold_count = 0;
    }

    if (s_over_threshold_count >= APP_SMOKE_ALARM_CONFIRM_COUNT) {
        app_smoke_enter_alarm();
    } else if (s_under_threshold_count >= APP_SMOKE_ALARM_CLEAR_COUNT) {
        app_smoke_clear_alarm();
    }
}

esp_err_t app_smoke_start(void)
{
    if (s_status.initialized) {
        return ESP_OK;
    }

    adc_oneshot_unit_init_cfg_t unit_cfg = {
        .unit_id = APP_SMOKE_ADC_UNIT,
    };
    ESP_RETURN_ON_ERROR(adc_oneshot_new_unit(&unit_cfg, &s_adc_handle), TAG, "create adc unit failed");

    adc_oneshot_chan_cfg_t chan_cfg = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ESP_RETURN_ON_ERROR(adc_oneshot_config_channel(s_adc_handle,
                                                   APP_SMOKE_ADC_CHANNEL,
                                                   &chan_cfg),
                        TAG,
                        "config smoke adc failed");

    led_init();

    s_led_timer = xTimerCreate("smoke_led",
                               pdMS_TO_TICKS(APP_SMOKE_LED_BLINK_MS),
                               pdTRUE,
                               NULL,
                               app_smoke_led_timer_cb);
    if (s_led_timer == NULL) {
        return ESP_ERR_NO_MEM;
    }

    s_smoke_timer = xTimerCreate("smoke",
                                 pdMS_TO_TICKS(APP_SMOKE_SAMPLE_MS),
                                 pdTRUE,
                                 NULL,
                                 app_smoke_timer_cb);
    if (s_smoke_timer == NULL) {
        return ESP_ERR_NO_MEM;
    }

    s_status.initialized = true;
    xTimerStart(s_smoke_timer, 0);

    ESP_LOGI(TAG,
             "MQ-2 smoke monitor started: gpio=%d adc1_ch=%d threshold=%u",
             APP_SMOKE_AO_GPIO,
             APP_SMOKE_ADC_CHANNEL,
             s_status.threshold);
    return ESP_OK;
}

void app_smoke_get_status(app_smoke_status_t *status)
{
    if (status == NULL) {
        return;
    }

    *status = s_status;
}

esp_err_t app_smoke_set_threshold(uint16_t threshold)
{
    if (threshold > 4095) {
        return ESP_ERR_INVALID_ARG;
    }

    s_status.threshold = threshold;
    s_over_threshold_count = 0;
    s_under_threshold_count = 0;
    ESP_LOGI(TAG, "smoke threshold set: %u", threshold);
    return ESP_OK;
}

esp_err_t app_smoke_get_json(char *buffer, size_t buffer_size)
{
    if (buffer == NULL || buffer_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    int written = snprintf(buffer,
                           buffer_size,
                           "{"
                           "\"ok\":true,"
                           "\"initialized\":%s,"
                           "\"alarm_active\":%s,"
                           "\"raw\":%u,"
                           "\"filtered\":%u,"
                           "\"threshold\":%u,"
                           "\"alarm_count\":%lu"
                           "}",
                           s_status.initialized ? "true" : "false",
                           s_status.alarm_active ? "true" : "false",
                           s_status.raw,
                           s_status.filtered,
                           s_status.threshold,
                           (unsigned long)s_status.alarm_count);

    return (written < 0 || (size_t)written >= buffer_size) ? ESP_ERR_NO_MEM : ESP_OK;
}