#include "app_security.h"

#include <stdio.h>

#include "dfplayer.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/timers.h"
#include "led.h"
#include "ui_clock.h"

#define APP_SECURITY_SAMPLE_MS 200
#define APP_SECURITY_LED_BLINK_MS 250
#define APP_SECURITY_CONFIRM_COUNT 3
#define APP_SECURITY_CLEAR_COUNT 5
#define APP_SECURITY_DFPLAYER_TRACK 3

static const char *TAG = "APP_SECURITY";
static TimerHandle_t s_security_timer;
static TimerHandle_t s_led_timer;
static app_security_status_t s_status = {
    .armed = true,
    .secure_level = -1,
    .current_level = -1,
};
static uint8_t s_breach_samples;
static uint8_t s_secure_samples;
static bool s_audio_played;

static void app_security_update_ui(void)
{
    ui_clock_data_t data;

    ui_clock_get_data(&data);
    data.unlocked = !s_status.armed || s_status.breach_active;
    ui_clock_set_data(&data);
}

static void app_security_led_timer_cb(TimerHandle_t timer)
{
    (void)timer;

    if (s_status.breach_active) {
        LED_TOGGLE();
    } else {
        LED(1);
    }
}

static void app_security_enter_breach(void)
{
    if (s_status.breach_active) {
        return;
    }

    s_status.breach_active = true;
    s_status.breach_count++;
    s_audio_played = false;

    if (s_led_timer != NULL) {
        xTimerStart(s_led_timer, 0);
    }

    esp_err_t ret = dfplayer_play_track(APP_SECURITY_DFPLAYER_TRACK);
    if (ret == ESP_OK) {
        s_audio_played = true;
    } else {
        ESP_LOGW(TAG, "security alarm audio skipped: %s", esp_err_to_name(ret));
    }

    app_security_update_ui();
    ESP_LOGW(TAG,
             "security breach active: secure_level=%d current_level=%d",
             s_status.secure_level,
             s_status.current_level);
}

static void app_security_clear_breach(void)
{
    if (!s_status.breach_active) {
        return;
    }

    s_status.breach_active = false;
    s_breach_samples = 0;
    s_secure_samples = 0;
    LED(1);

    if (s_led_timer != NULL) {
        xTimerStop(s_led_timer, 0);
    }

    app_security_update_ui();
    ESP_LOGI(TAG, "security breach cleared");
}

static void app_security_timer_cb(TimerHandle_t timer)
{
    (void)timer;

    s_status.current_level = gpio_get_level(APP_SECURITY_HALL_GPIO);

    if (s_status.secure_level < 0) {
        s_status.secure_level = s_status.current_level;
        ESP_LOGI(TAG, "security secure level calibrated: %d", s_status.secure_level);
        app_security_update_ui();
        return;
    }

    if (!s_status.armed) {
        app_security_clear_breach();
        return;
    }

    if (s_status.current_level != s_status.secure_level) {
        if (s_breach_samples < APP_SECURITY_CONFIRM_COUNT) {
            s_breach_samples++;
        }
        s_secure_samples = 0;
    } else {
        if (s_secure_samples < APP_SECURITY_CLEAR_COUNT) {
            s_secure_samples++;
        }
        s_breach_samples = 0;
    }

    if (s_breach_samples >= APP_SECURITY_CONFIRM_COUNT) {
        app_security_enter_breach();
    } else if (s_secure_samples >= APP_SECURITY_CLEAR_COUNT) {
        app_security_clear_breach();
    }
}

esp_err_t app_security_start(void)
{
    if (s_status.initialized) {
        return ESP_OK;
    }

    gpio_config_t io_conf = {
        .pin_bit_mask = 1ULL << APP_SECURITY_HALL_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&io_conf), TAG, "config hall gpio failed");

    led_init();

    s_led_timer = xTimerCreate("security_led",
                               pdMS_TO_TICKS(APP_SECURITY_LED_BLINK_MS),
                               pdTRUE,
                               NULL,
                               app_security_led_timer_cb);
    if (s_led_timer == NULL) {
        return ESP_ERR_NO_MEM;
    }

    s_security_timer = xTimerCreate("security",
                                    pdMS_TO_TICKS(APP_SECURITY_SAMPLE_MS),
                                    pdTRUE,
                                    NULL,
                                    app_security_timer_cb);
    if (s_security_timer == NULL) {
        return ESP_ERR_NO_MEM;
    }

    s_status.initialized = true;
    xTimerStart(s_security_timer, 0);
    app_security_update_ui();

    ESP_LOGI(TAG,
             "DRV5032 security monitor started: gpio=%d armed=%d",
             APP_SECURITY_HALL_GPIO,
             s_status.armed);
    return ESP_OK;
}

void app_security_get_status(app_security_status_t *status)
{
    if (status == NULL) {
        return;
    }

    *status = s_status;
}

esp_err_t app_security_set_armed(bool armed)
{
    s_status.armed = armed;
    if (!armed) {
        app_security_clear_breach();
    }
    app_security_update_ui();
    ESP_LOGI(TAG, "security armed=%d", armed);
    return ESP_OK;
}

esp_err_t app_security_calibrate_secure_level(void)
{
    s_status.secure_level = gpio_get_level(APP_SECURITY_HALL_GPIO);
    s_status.current_level = s_status.secure_level;
    s_breach_samples = 0;
    s_secure_samples = 0;
    app_security_clear_breach();
    app_security_update_ui();
    ESP_LOGI(TAG, "security secure level recalibrated: %d", s_status.secure_level);
    return ESP_OK;
}

esp_err_t app_security_get_json(char *buffer, size_t buffer_size)
{
    if (buffer == NULL || buffer_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    int written = snprintf(buffer,
                           buffer_size,
                           "{"
                           "\"ok\":true,"
                           "\"initialized\":%s,"
                           "\"armed\":%s,"
                           "\"breach_active\":%s,"
                           "\"secure_level\":%d,"
                           "\"current_level\":%d,"
                           "\"breach_count\":%lu"
                           "}",
                           s_status.initialized ? "true" : "false",
                           s_status.armed ? "true" : "false",
                           s_status.breach_active ? "true" : "false",
                           s_status.secure_level,
                           s_status.current_level,
                           (unsigned long)s_status.breach_count);

    return (written < 0 || (size_t)written >= buffer_size) ? ESP_ERR_NO_MEM : ESP_OK;
}