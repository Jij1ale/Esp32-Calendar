#include "app_smoke.h"

#include <stdio.h>
#include <string.h>

#include "dfplayer.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "fonts.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led.h"
#include "lvgl.h"
#include "ui_clock.h"
#include "ui_menu.h"

#define APP_SMOKE_ADC_UNIT ADC_UNIT_1
#define APP_SMOKE_SAMPLE_MS 1000
#define APP_SMOKE_DEFAULT_THRESHOLD 100
#define APP_SMOKE_ALARM_CONFIRM_COUNT 3
#define APP_SMOKE_ALARM_CLEAR_COUNT 8
#define APP_SMOKE_DFPLAYER_TRACK 12
#define APP_SMOKE_AUDIO_REPLAY_GUARD_MS 800
#define APP_SMOKE_LED_BLINK_MS 300
#define APP_SMOKE_INPUT_GUARD_MS 400
#define APP_SMOKE_TASK_STACK 4096
#define APP_SMOKE_TASK_LOOP_MS 50
#define APP_SMOKE_W 320
#define APP_SMOKE_H 240

#define APP_SMOKE_BG lv_color_hex(0x000000)
#define APP_SMOKE_PANEL lv_color_hex(0x101010)
#define APP_SMOKE_CENTER lv_color_hex(0x1C1C1C)
#define APP_SMOKE_WHITE lv_color_hex(0xFFFFFF)
#define APP_SMOKE_RED lv_color_hex(0xFF3B30)

static const char *TAG = "APP_SMOKE";
static adc_oneshot_unit_handle_t s_adc_handle;
static TaskHandle_t s_smoke_task;
static app_smoke_status_t s_status = {
    .threshold = APP_SMOKE_DEFAULT_THRESHOLD,
};
static uint8_t s_over_threshold_count;
static uint8_t s_under_threshold_count;
static TickType_t s_alert_audio_started;

static lv_obj_t *s_alert_root;
static lv_obj_t *s_value_label;
static uint32_t s_alert_shown_tick;
static bool s_alert_input_ready;
static bool s_alert_interaction_armed;

static void app_smoke_show_alert_locked(void);
static void app_smoke_dismiss_alert_locked(void);
static void app_smoke_refresh_alert_locked(void);

static void app_smoke_update_clock_value(void)
{
    ui_clock_data_t data;

    ui_clock_get_data(&data);
    data.smoke_value = s_status.filtered;
    ui_clock_set_data(&data);
}

static lv_obj_t *app_smoke_obj(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

static lv_obj_t *app_smoke_label(lv_obj_t *parent, const char *text, const lv_font_t *font, lv_color_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(label, LV_PCT(100));
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, color, 0);
    lv_label_set_text(label, text);
    return label;
}

static bool app_smoke_click_ready(void)
{
    return s_alert_shown_tick != 0 &&
           s_alert_input_ready &&
           lv_tick_elaps(s_alert_shown_tick) >= APP_SMOKE_INPUT_GUARD_MS;
}

static void app_smoke_close_event_cb(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);

    if (code == LV_EVENT_RELEASED && !s_alert_input_ready) {
        if (s_alert_shown_tick != 0 &&
            lv_tick_elaps(s_alert_shown_tick) >= APP_SMOKE_INPUT_GUARD_MS) {
            s_alert_input_ready = true;
        }
        return;
    }

    if (code == LV_EVENT_PRESSED) {
        if (app_smoke_click_ready()) {
            s_alert_interaction_armed = true;
        }
        return;
    }

    if (code != LV_EVENT_CLICKED || !s_alert_interaction_armed || !s_alert_input_ready) {
        return;
    }

    s_status.alarm_active = false;
    s_over_threshold_count = 0;
    s_under_threshold_count = 0;
    s_alert_audio_started = 0;
    LED(1);
    (void)dfplayer_stop();
    app_smoke_dismiss_alert_locked();
}

static void app_smoke_play_alert_audio(void)
{
    esp_err_t ret = dfplayer_play_track(APP_SMOKE_DFPLAYER_TRACK);
    if (ret == ESP_OK) {
        s_alert_audio_started = xTaskGetTickCount();
    } else {
        ESP_LOGW(TAG, "fire alarm audio skipped: %s", esp_err_to_name(ret));
    }
}

static void app_smoke_keep_alert_audio(void)
{
    TickType_t now;

    if (!s_status.alarm_active) {
        return;
    }

    now = xTaskGetTickCount();
    if (s_alert_audio_started != 0 &&
        (now - s_alert_audio_started) < pdMS_TO_TICKS(APP_SMOKE_AUDIO_REPLAY_GUARD_MS)) {
        return;
    }

    if (dfplayer_is_busy()) {
        return;
    }

    app_smoke_play_alert_audio();
}

static lv_obj_t *app_smoke_button(lv_obj_t *parent,
                                  int32_t x,
                                  int32_t y,
                                  int32_t w,
                                  int32_t h,
                                  const char *text,
                                  lv_event_cb_t cb)
{
    lv_obj_t *button = app_smoke_obj(parent, x, y, w, h);
    lv_obj_set_style_bg_color(button, APP_SMOKE_PANEL, 0);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_border_color(button, APP_SMOKE_WHITE, 0);
    lv_obj_set_style_border_opa(button, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(button, 6, 0);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(button, cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *label = app_smoke_label(button, text, &font_cn_24, APP_SMOKE_WHITE);
    lv_obj_add_flag(label, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(label, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_center(label);
    return button;
}

static void app_smoke_refresh_alert_locked(void)
{
    char buf[48];

    if (s_value_label == NULL || !lv_obj_is_valid(s_value_label)) {
        return;
    }

    snprintf(buf, sizeof(buf), "浓度 %u", (unsigned)s_status.filtered);
    lv_label_set_text(s_value_label, buf);
}

static void app_smoke_show_alert_locked(void)
{
    lv_obj_t *layer = lv_layer_top();
    lv_obj_t *root;
    lv_obj_t *panel;
    lv_obj_t *title;
    lv_obj_t *hint;

    if (layer == NULL) {
        return;
    }

    if (s_alert_root != NULL && lv_obj_is_valid(s_alert_root)) {
        app_smoke_refresh_alert_locked();
        return;
    }

    lv_obj_clean(layer);

    root = app_smoke_obj(layer, 0, 0, APP_SMOKE_W, APP_SMOKE_H);
    lv_obj_set_style_bg_color(root, APP_SMOKE_BG, 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);

    s_alert_root = root;
    s_alert_interaction_armed = false;
    s_alert_input_ready = false;
    s_alert_shown_tick = lv_tick_get();

    title = app_smoke_label(root, "火警报警", &font_cn_24, APP_SMOKE_RED);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 16);

    panel = app_smoke_obj(root, 36, 64, 248, 76);
    lv_obj_set_style_bg_color(panel, APP_SMOKE_CENTER, 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(panel, 1, 0);
    lv_obj_set_style_border_color(panel, APP_SMOKE_RED, 0);
    lv_obj_set_style_border_opa(panel, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(panel, 6, 0);

    s_value_label = app_smoke_label(panel, "浓度 0", &font_cn_24, APP_SMOKE_WHITE);
    lv_obj_center(s_value_label);
    app_smoke_refresh_alert_locked();

    hint = app_smoke_label(root, "请立即检查现场", &font_cn_24, APP_SMOKE_WHITE);
    lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 152);

    app_smoke_button(root, 70, 186, 180, 42, "关闭", app_smoke_close_event_cb);
}

static void app_smoke_dismiss_alert_locked(void)
{
    if (s_alert_root != NULL && lv_obj_is_valid(s_alert_root)) {
        lv_obj_delete(s_alert_root);
    }
    s_alert_root = NULL;
    s_value_label = NULL;
    s_alert_shown_tick = 0;
    s_alert_input_ready = false;
    s_alert_interaction_armed = false;

    ui_navigate_to_clock();
}

static void app_smoke_enter_alarm(void)
{
    if (s_status.alarm_active) {
        return;
    }

    s_status.alarm_active = true;
    s_status.alarm_count++;
    LED(0);
    app_smoke_play_alert_audio();

    if (lvgl_port_lock(300)) {
        app_smoke_show_alert_locked();
        lvgl_port_unlock();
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
    s_alert_audio_started = 0;
    LED(1);
    (void)dfplayer_stop();

    if (lvgl_port_lock(300)) {
        app_smoke_dismiss_alert_locked();
        lvgl_port_unlock();
    }

    ESP_LOGI(TAG, "fire alarm cleared: smoke=%u", s_status.filtered);
}

static void app_smoke_sample_once(void)
{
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

    app_smoke_update_clock_value();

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

    if (s_status.alarm_active && lvgl_port_lock(100)) {
        if (s_alert_root == NULL || !lv_obj_is_valid(s_alert_root)) {
            app_smoke_show_alert_locked();
        } else {
            app_smoke_refresh_alert_locked();
        }
        lvgl_port_unlock();
    }
}

static void app_smoke_task(void *arg)
{
    TickType_t last_sample = 0;
    TickType_t last_led = 0;

    (void)arg;

    while (1) {
        TickType_t now = xTaskGetTickCount();

        if ((now - last_sample) >= pdMS_TO_TICKS(APP_SMOKE_SAMPLE_MS)) {
            last_sample = now;
            app_smoke_sample_once();
        }

        if (s_status.alarm_active) {
            app_smoke_keep_alert_audio();
            if ((now - last_led) >= pdMS_TO_TICKS(APP_SMOKE_LED_BLINK_MS)) {
                last_led = now;
                LED_TOGGLE();
            }
        }

        vTaskDelay(pdMS_TO_TICKS(APP_SMOKE_TASK_LOOP_MS));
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

    if (xTaskCreate(app_smoke_task,
                    "smoke",
                    APP_SMOKE_TASK_STACK,
                    NULL,
                    tskIDLE_PRIORITY + 1,
                    &s_smoke_task) != pdPASS) {
        s_smoke_task = NULL;
        return ESP_ERR_NO_MEM;
    }

    s_status.initialized = true;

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
