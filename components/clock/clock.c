#include "clock.h"

#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "dfplayer.h"
#include "esp_lvgl_port.h"
#include "fonts.h"
#include "led.h"
#include "lvgl.h"
#include "nvs.h"
#include "ui_clock.h"

#define CLOCK_ALARM_W 320
#define CLOCK_ALARM_H 240
#define CLOCK_ALARM_CHECK_MS 1000
#define CLOCK_ALARM_BLINK_MS 500
#define CLOCK_ALARM_SNOOZE_MINUTES 5
#define CLOCK_ALARM_AUTO_DISMISS_MS 30000
#define CLOCK_ALARM_INPUT_GUARD_MS 1000
#define CLOCK_ALARM_AUDIO_REPLAY_GUARD_MS 800
#define CLOCK_ALARM_TASK_STACK 4096
#define CLOCK_ALARM_TASK_DELAY_MS 100
#define CLOCK_ALARM_NVS_NAMESPACE "alarm"
#define CLOCK_ALARM_NVS_KEY "cfg"

#define CLOCK_ALARM_BG lv_color_hex(0x000000)
#define CLOCK_ALARM_PANEL lv_color_hex(0x101010)
#define CLOCK_ALARM_CENTER lv_color_hex(0x1C1C1C)
#define CLOCK_ALARM_WHITE lv_color_hex(0xFFFFFF)
#define CLOCK_ALARM_ACCENT lv_color_hex(0xFFD447)

typedef struct {
    bool enabled;
    uint8_t hour;
    uint8_t minute;
    uint16_t track;
    char last_fire_key[32];
} clock_alarm_entry_t;

typedef struct __attribute__((packed)) {
    uint8_t enabled;
    uint8_t hour;
    uint8_t minute;
    uint16_t track;
} clock_alarm_nvs_item_t;

typedef struct __attribute__((packed)) {
    clock_alarm_nvs_item_t item[CLOCK_ALARM_MAX];
} clock_alarm_nvs_cfg_t;

typedef struct {
    bool initialized;
    bool active;
    uint8_t active_index;
    clock_alarm_entry_t item[CLOCK_ALARM_MAX];
    TaskHandle_t task;
    bool task_stop;
    bool interaction_armed;
    bool input_ready;
    lv_obj_t *root;
    lv_obj_t *time_label;
    uint32_t shown_tick;
    TickType_t started_tick;
    TickType_t audio_started_tick;
} clock_alarm_t;

static clock_alarm_t g_alarm;

static uint16_t clock_alarm_minutes_now(void);
static void clock_alarm_nvs_load(void);
static void clock_alarm_nvs_save(void);

static uint16_t clock_alarm_clamp_track(uint16_t track)
{
    if (track == 0) {
        return CLOCK_ALARM_TRACK_DEFAULT;
    }
    if (track > CLOCK_ALARM_TRACK_MAX) {
        return CLOCK_ALARM_TRACK_MAX;
    }
    return track;
}

static void clock_alarm_nvs_load(void)
{
    nvs_handle_t nvs;
    clock_alarm_nvs_cfg_t cfg;
    size_t len = sizeof(cfg);

    if (nvs_open(CLOCK_ALARM_NVS_NAMESPACE, NVS_READONLY, &nvs) != ESP_OK) {
        return;
    }

    esp_err_t ret = nvs_get_blob(nvs, CLOCK_ALARM_NVS_KEY, &cfg, &len);
    nvs_close(nvs);
    if (ret != ESP_OK || len != sizeof(cfg)) {
        return;
    }

    for (uint8_t i = 0; i < CLOCK_ALARM_MAX; i++) {
        clock_alarm_entry_t *entry = &g_alarm.item[i];
        const clock_alarm_nvs_item_t *src = &cfg.item[i];

        entry->enabled = src->enabled != 0;
        entry->hour = src->hour <= 23 ? src->hour : 7;
        entry->minute = src->minute <= 59 ? src->minute : 30;
        entry->track = clock_alarm_clamp_track(src->track);
        entry->last_fire_key[0] = '\0';
    }
}

static void clock_alarm_nvs_save(void)
{
    nvs_handle_t nvs;
    clock_alarm_nvs_cfg_t cfg;

    memset(&cfg, 0, sizeof(cfg));
    for (uint8_t i = 0; i < CLOCK_ALARM_MAX; i++) {
        const clock_alarm_entry_t *entry = &g_alarm.item[i];
        cfg.item[i].enabled = entry->enabled ? 1U : 0U;
        cfg.item[i].hour = entry->hour;
        cfg.item[i].minute = entry->minute;
        cfg.item[i].track = clock_alarm_clamp_track(entry->track);
    }

    if (nvs_open(CLOCK_ALARM_NVS_NAMESPACE, NVS_READWRITE, &nvs) != ESP_OK) {
        return;
    }

    if (nvs_set_blob(nvs, CLOCK_ALARM_NVS_KEY, &cfg, sizeof(cfg)) == ESP_OK) {
        (void)nvs_commit(nvs);
    }
    nvs_close(nvs);
}

static clock_alarm_entry_t *clock_alarm_active_entry(void)
{
    if (g_alarm.active_index >= CLOCK_ALARM_MAX) {
        return &g_alarm.item[0];
    }

    return &g_alarm.item[g_alarm.active_index];
}

static bool clock_alarm_find_next_entry(uint8_t *hour, uint8_t *minute, uint8_t *index)
{
    uint16_t now = clock_alarm_minutes_now();
    uint16_t best_delta = 24U * 60U;
    uint8_t best = CLOCK_ALARM_MAX;

    for (uint8_t i = 0; i < CLOCK_ALARM_MAX; i++) {
        const clock_alarm_entry_t *entry = &g_alarm.item[i];
        if (!entry->enabled) {
            continue;
        }

        uint16_t alarm_min = (uint16_t)entry->hour * 60U + entry->minute;
        uint16_t delta = (alarm_min + 24U * 60U - now) % (24U * 60U);
        if (best == CLOCK_ALARM_MAX || delta < best_delta) {
            best = i;
            best_delta = delta;
        }
    }

    if (best == CLOCK_ALARM_MAX) {
        return false;
    }

    if (hour != NULL) {
        *hour = g_alarm.item[best].hour;
    }
    if (minute != NULL) {
        *minute = g_alarm.item[best].minute;
    }
    if (index != NULL) {
        *index = best;
    }

    return true;
}
static void clock_alarm_task(void *arg);
static void clock_alarm_check(void);
static void clock_alarm_blink(void);
static void clock_alarm_auto_dismiss(void);
static void clock_alarm_show_screen_locked(void);
static void clock_alarm_refresh_time_locked(void);
static void clock_alarm_return_to_clock_async(void *user_data);

static bool clock_alarm_click_ready(void)
{
    return g_alarm.shown_tick != 0 &&
           g_alarm.input_ready &&
           lv_tick_elaps(g_alarm.shown_tick) >= CLOCK_ALARM_INPUT_GUARD_MS;
}

static lv_obj_t *clock_alarm_obj(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

static lv_obj_t *clock_alarm_label(lv_obj_t *parent, const char *text, const lv_font_t *font, lv_color_t color)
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

static lv_obj_t *clock_alarm_button(lv_obj_t *parent,
                                    int32_t x,
                                    int32_t y,
                                    int32_t w,
                                    int32_t h,
                                    const char *text,
                                    lv_event_cb_t cb)
{
    lv_obj_t *button = clock_alarm_obj(parent, x, y, w, h);
    lv_obj_set_style_bg_color(button, CLOCK_ALARM_PANEL, 0);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_border_color(button, CLOCK_ALARM_WHITE, 0);
    lv_obj_set_style_border_opa(button, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(button, 6, 0);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(button, cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *label = clock_alarm_label(button, text, &font_cn_24, CLOCK_ALARM_WHITE);
    lv_obj_add_flag(label, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(label, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_center(label);

    return button;
}

static void clock_alarm_play_alert_audio(void)
{
    uint16_t track = clock_alarm_active_entry()->track;
    if (track == 0) {
        track = CLOCK_ALARM_TRACK_DEFAULT;
    }

    if (dfplayer_play_track(track) == ESP_OK) {
        g_alarm.audio_started_tick = xTaskGetTickCount();
    }
}

static void clock_alarm_keep_alert_audio(void)
{
    TickType_t now;

    if (!g_alarm.active) {
        return;
    }

    now = xTaskGetTickCount();
    if (g_alarm.audio_started_tick != 0 &&
        (now - g_alarm.audio_started_tick) < pdMS_TO_TICKS(CLOCK_ALARM_AUDIO_REPLAY_GUARD_MS)) {
        return;
    }

    if (dfplayer_is_busy()) {
        return;
    }

    clock_alarm_play_alert_audio();
}

static void clock_alarm_stop_alert(bool disable_alarm)
{

    g_alarm.interaction_armed = false;
    g_alarm.input_ready = false;
    LED(1);
    g_alarm.active = false;
    g_alarm.audio_started_tick = 0;
    (void)dfplayer_stop();

    if (disable_alarm) {
        clock_alarm_active_entry()->enabled = false;
    }
}

static void clock_alarm_return_to_clock_locked(void)
{
    if (g_alarm.root != NULL && lv_obj_is_valid(g_alarm.root)) {
        lv_obj_delete(g_alarm.root);
    }
    g_alarm.root = NULL;
    g_alarm.time_label = NULL;

    lv_obj_t *screen = lv_screen_active();
    if (screen == NULL) {
        return;
    }

    lv_obj_clean(screen);
    ui_clock_create(screen);
}
static void clock_alarm_return_to_clock_async(void *user_data)
{
    (void)user_data;
    clock_alarm_return_to_clock_locked();
}

static void clock_alarm_close_event_cb(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);

    if (code == LV_EVENT_RELEASED && !g_alarm.input_ready) {
        if (g_alarm.shown_tick != 0 && lv_tick_elaps(g_alarm.shown_tick) >= CLOCK_ALARM_INPUT_GUARD_MS) {
            g_alarm.input_ready = true;
        }
        return;
    }

    if (code == LV_EVENT_PRESSED) {
        if (clock_alarm_click_ready()) {
            g_alarm.interaction_armed = true;
        }
        return;
    }

    if (code != LV_EVENT_CLICKED || !g_alarm.interaction_armed || !g_alarm.input_ready) {
        return;
    }

    clock_alarm_stop_alert(false);
    lv_async_call(clock_alarm_return_to_clock_async, NULL);
}

static uint16_t clock_alarm_minutes_now(void)
{
    ui_clock_data_t data;
    ui_clock_get_data(&data);
    return (uint16_t)data.hour * 60U + data.minute;
}

static void clock_alarm_snooze_event_cb(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);

    if (code == LV_EVENT_RELEASED && !g_alarm.input_ready) {
        if (g_alarm.shown_tick != 0 && lv_tick_elaps(g_alarm.shown_tick) >= CLOCK_ALARM_INPUT_GUARD_MS) {
            g_alarm.input_ready = true;
        }
        return;
    }

    if (code == LV_EVENT_PRESSED) {
        if (clock_alarm_click_ready()) {
            g_alarm.interaction_armed = true;
        }
        return;
    }

    if (code != LV_EVENT_CLICKED || !g_alarm.interaction_armed || !g_alarm.input_ready) {
        return;
    }

    clock_alarm_snooze_minutes(CLOCK_ALARM_SNOOZE_MINUTES);
    lv_async_call(clock_alarm_return_to_clock_async, NULL);
}

static void clock_alarm_start_alert(void)
{
    if (g_alarm.active) {
        return;
    }

    g_alarm.active = true;
    LED(0);

    g_alarm.root = NULL;
    g_alarm.time_label = NULL;
    g_alarm.shown_tick = 0;
    g_alarm.started_tick = xTaskGetTickCount();
    g_alarm.audio_started_tick = 0;
    clock_alarm_play_alert_audio();

    if (lvgl_port_lock(300)) {
        clock_alarm_show_screen_locked();
        lvgl_port_unlock();
    }
}

static void clock_alarm_show_screen_locked(void)
{
    lv_obj_t *layer = lv_layer_top();
    if (layer == NULL) {
        return;
    }

    lv_obj_clean(layer);

    lv_obj_t *root = clock_alarm_obj(layer, 0, 0, CLOCK_ALARM_W, CLOCK_ALARM_H);
    lv_obj_set_style_bg_color(root, CLOCK_ALARM_BG, 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);

    g_alarm.root = root;
    g_alarm.interaction_armed = false;
    g_alarm.input_ready = false;
    g_alarm.shown_tick = lv_tick_get();

    lv_obj_t *title = clock_alarm_label(root, "\xE9\x97\xB9\xE9\x92\x9F\xE6\x8F\x90\xE9\x86\x92", &font_cn_24, CLOCK_ALARM_ACCENT);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 12);

    lv_obj_t *time_panel = clock_alarm_obj(root, 36, 54, 248, 76);
    lv_obj_set_style_bg_color(time_panel, CLOCK_ALARM_CENTER, 0);
    lv_obj_set_style_bg_opa(time_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(time_panel, 1, 0);
    lv_obj_set_style_border_color(time_panel, CLOCK_ALARM_WHITE, 0);
    lv_obj_set_style_border_opa(time_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(time_panel, 6, 0);

    g_alarm.time_label = clock_alarm_label(time_panel, "00:00:00", &font_cn_24, CLOCK_ALARM_WHITE);
    lv_obj_center(g_alarm.time_label);
    clock_alarm_refresh_time_locked();

    clock_alarm_button(root, 26, 172, 126, 42, "\xE6\x98\x8E\xE5\xA4\xA9\xE5\x86\x8D\xE5\x93\x8D", clock_alarm_close_event_cb);
    clock_alarm_button(root, 168, 172, 126, 42, "\xE5\xBB\xB6\xE5\x90\x8E\xE4\xBA\x94\xE5\x88\x86\xE9\x92\x9F", clock_alarm_snooze_event_cb);
}

static void clock_alarm_refresh_time_locked(void)
{
    if (g_alarm.time_label == NULL || !lv_obj_is_valid(g_alarm.time_label)) {
        return;
    }

    ui_clock_data_t data;
    ui_clock_get_data(&data);

    char text[16];
    if (data.use_24h) {
        const clock_alarm_entry_t *entry = clock_alarm_active_entry();
        snprintf(text, sizeof(text), "%02u:%02u", entry->hour, entry->minute);
    } else {
        const clock_alarm_entry_t *entry = clock_alarm_active_entry();
        uint8_t display_hour = entry->hour % 12;
        if (display_hour == 0) {
            display_hour = 12;
        }
        snprintf(text,
                 sizeof(text),
                 "%s %u:%02u",
                 entry->hour < 12 ? "AM" : "PM",
                 display_hour,
                 entry->minute);
    }

    lv_label_set_text(g_alarm.time_label, text);
}

static void clock_alarm_check(void)
{
    if (g_alarm.active) {
        return;
    }

    ui_clock_data_t data;
    ui_clock_get_data(&data);

    for (uint8_t i = 0; i < CLOCK_ALARM_MAX; i++) {
        clock_alarm_entry_t *entry = &g_alarm.item[i];
        if (!entry->enabled) {
            continue;
        }

        if (data.hour != entry->hour || data.minute != entry->minute) {
            continue;
        }

        char fire_key[32];
        snprintf(fire_key, sizeof(fire_key), "%s %02u:%02u", data.date_text, data.hour, data.minute);

        if (strcmp(fire_key, entry->last_fire_key) == 0) {
            continue;
        }

        snprintf(entry->last_fire_key, sizeof(entry->last_fire_key), "%s", fire_key);
        g_alarm.active_index = i;
        clock_alarm_start_alert();
        return;
    }
}

static void clock_alarm_blink(void)
{

    if (!g_alarm.active) {
        LED(1);
        return;
    }

    LED_TOGGLE();

    if (lvgl_port_lock(100)) {
        if (g_alarm.root == NULL || !lv_obj_is_valid(g_alarm.root)) {
            clock_alarm_show_screen_locked();
        } else {
            clock_alarm_refresh_time_locked();
        }
        lvgl_port_unlock();
    }
}

static void clock_alarm_auto_dismiss(void)
{

    if (!g_alarm.active) {
        return;
    }

    TickType_t elapsed = xTaskGetTickCount() - g_alarm.started_tick;
    TickType_t full_delay = pdMS_TO_TICKS(CLOCK_ALARM_AUTO_DISMISS_MS);
    if (elapsed < full_delay) {
        return;
    }

    clock_alarm_stop_alert(false);

    if (lvgl_port_lock(100)) {
        clock_alarm_return_to_clock_locked();
        lvgl_port_unlock();
    }
}
static void clock_alarm_task(void *arg)
{
    (void)arg;

    TickType_t last_wake = xTaskGetTickCount();
    TickType_t last_check = last_wake;
    TickType_t last_blink = last_wake;
    const TickType_t check_period = pdMS_TO_TICKS(CLOCK_ALARM_CHECK_MS);
    const TickType_t blink_period = pdMS_TO_TICKS(CLOCK_ALARM_BLINK_MS);
    const TickType_t loop_period = pdMS_TO_TICKS(CLOCK_ALARM_TASK_DELAY_MS);

    while (!g_alarm.task_stop) {
        TickType_t now = xTaskGetTickCount();

        if ((now - last_check) >= check_period) {
            last_check = now;
            clock_alarm_check();
        }

        if (g_alarm.active && (now - last_blink) >= blink_period) {
            last_blink = now;
            clock_alarm_blink();
        }

        if (g_alarm.active) {
            clock_alarm_keep_alert_audio();
            clock_alarm_auto_dismiss();
        }

        vTaskDelayUntil(&last_wake, loop_period);
    }

    g_alarm.task = NULL;
    vTaskDelete(NULL);
}
void clock_alarm_init(void)
{
    if (g_alarm.initialized) {
        return;
    }

    memset(&g_alarm, 0, sizeof(g_alarm));
    led_init();
    LED(1);

    ui_clock_data_t data;
    ui_clock_get_data(&data);
    g_alarm.item[0].hour = data.alarm_hour <= 23 ? data.alarm_hour : 7;
    g_alarm.item[0].minute = data.alarm_minute <= 59 ? data.alarm_minute : 30;
    g_alarm.item[0].enabled = data.alarm_enabled;
    g_alarm.item[0].track = CLOCK_ALARM_TRACK_DEFAULT;
    g_alarm.active_index = 0;

    for (uint8_t i = 1; i < CLOCK_ALARM_MAX; i++) {
        g_alarm.item[i].hour = (uint8_t)((7U + i) % 24U);
        g_alarm.item[i].minute = 30;
        g_alarm.item[i].enabled = false;
        g_alarm.item[i].track = (uint16_t)(i + 1U);
        if (g_alarm.item[i].track > CLOCK_ALARM_TRACK_MAX) {
            g_alarm.item[i].track = CLOCK_ALARM_TRACK_DEFAULT;
        }
    }

    clock_alarm_nvs_load();

    g_alarm.task_stop = false;
    if (xTaskCreate(clock_alarm_task,
                    "alarm_task",
                    CLOCK_ALARM_TASK_STACK,
                    NULL,
                    tskIDLE_PRIORITY + 1,
                    &g_alarm.task) != pdPASS) {
        g_alarm.task = NULL;
    }
    g_alarm.initialized = true;
}

void clock_alarm_deinit(void)
{
    if (!g_alarm.initialized) {
        return;
    }

    g_alarm.task_stop = true;
    while (g_alarm.task != NULL) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    LED(1);
    memset(&g_alarm, 0, sizeof(g_alarm));
}

void clock_alarm_set_at(uint8_t index, uint8_t hour, uint8_t minute, bool enabled)
{
    if (index >= CLOCK_ALARM_MAX) {
        return;
    }

    if (hour > 23) {
        hour = 23;
    }

    if (minute > 59) {
        minute = 59;
    }

    clock_alarm_entry_t *entry = &g_alarm.item[index];
    entry->hour = hour;
    entry->minute = minute;
    entry->enabled = enabled;
    entry->last_fire_key[0] = '\0';

    if (!enabled && g_alarm.active && g_alarm.active_index == index) {
        clock_alarm_stop_alert(false);
    }

    clock_alarm_nvs_save();
}

void clock_alarm_get_at(uint8_t index, uint8_t *hour, uint8_t *minute, bool *enabled)
{
    if (index >= CLOCK_ALARM_MAX) {
        if (hour != NULL) {
            *hour = 0;
        }
        if (minute != NULL) {
            *minute = 0;
        }
        if (enabled != NULL) {
            *enabled = false;
        }
        return;
    }

    const clock_alarm_entry_t *entry = &g_alarm.item[index];
    if (hour != NULL) {
        *hour = entry->hour;
    }

    if (minute != NULL) {
        *minute = entry->minute;
    }

    if (enabled != NULL) {
        *enabled = entry->enabled;
    }
}

void clock_alarm_set_track_at(uint8_t index, uint16_t track)
{
    if (index >= CLOCK_ALARM_MAX) {
        return;
    }

    g_alarm.item[index].track = clock_alarm_clamp_track(track);
    clock_alarm_nvs_save();
}

uint16_t clock_alarm_get_track_at(uint8_t index)
{
    if (index >= CLOCK_ALARM_MAX) {
        return CLOCK_ALARM_TRACK_DEFAULT;
    }

    uint16_t track = g_alarm.item[index].track;
    return track == 0 ? CLOCK_ALARM_TRACK_DEFAULT : track;
}

bool clock_alarm_get_next(uint8_t *hour, uint8_t *minute, uint8_t *index)
{
    return clock_alarm_find_next_entry(hour, minute, index);
}

void clock_alarm_set(uint8_t hour, uint8_t minute, bool enabled)
{
    clock_alarm_set_at(0, hour, minute, enabled);
}

void clock_alarm_get(uint8_t *hour, uint8_t *minute, bool *enabled)
{
    clock_alarm_get_at(0, hour, minute, enabled);
}

void clock_alarm_enable(bool enabled)
{
    g_alarm.item[0].enabled = enabled;
    g_alarm.item[0].last_fire_key[0] = '\0';

    if (!enabled && g_alarm.active && g_alarm.active_index == 0) {
        clock_alarm_stop_alert(false);
    }

    clock_alarm_nvs_save();
}

void clock_alarm_close(void)
{
    clock_alarm_stop_alert(false);
}

void clock_alarm_snooze_minutes(uint8_t minutes)
{
    if (minutes == 0) {
        minutes = CLOCK_ALARM_SNOOZE_MINUTES;
    }

    clock_alarm_entry_t *entry = clock_alarm_active_entry();
    uint16_t next = (uint16_t)(clock_alarm_minutes_now() + minutes) % (24U * 60U);
    entry->hour = (uint8_t)(next / 60U);
    entry->minute = (uint8_t)(next % 60U);
    entry->enabled = true;
    entry->last_fire_key[0] = '\0';
    clock_alarm_stop_alert(false);
}

bool clock_alarm_is_enabled(void)
{
    for (uint8_t i = 0; i < CLOCK_ALARM_MAX; i++) {
        if (g_alarm.item[i].enabled) {
            return true;
        }
    }

    return false;
}

bool clock_alarm_is_active(void)
{
    return g_alarm.active;
}
