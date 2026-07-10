#include "app_security.h"

#include <stdio.h>

#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led.h"
#include "ui_clock.h"

#define APP_SECURITY_SAMPLE_MS 100
#define APP_SECURITY_CONFIRM_COUNT 2
#define APP_SECURITY_CLEAR_COUNT 2
#define APP_SECURITY_TASK_STACK 4096
#define APP_SECURITY_MAGNET_PRESENT_LEVEL 0

static const char *TAG = "APP_SECURITY";
static TaskHandle_t s_security_task;
static app_security_status_t s_status = {
    .armed = true,
    .secure_level = APP_SECURITY_MAGNET_PRESENT_LEVEL,
    .current_level = -1,
};
static uint8_t s_absent_samples;
static uint8_t s_present_samples;

static bool app_security_magnet_present(void)
{
    return s_status.current_level == APP_SECURITY_MAGNET_PRESENT_LEVEL;
}

static void app_security_update_ui(void)
{
    ui_clock_data_t data;

    ui_clock_get_data(&data);
    data.unlocked = !s_status.armed || s_status.breach_active;
    ui_clock_set_data(&data);
}

static void app_security_set_breach(bool active)
{
    if (s_status.breach_active == active) {
        return;
    }

    s_status.breach_active = active;
    if (active) {
        s_status.breach_count++;
        ESP_LOGW(TAG,
                 "magnet absent: gpio=%d level=%d, LED on",
                 APP_SECURITY_HALL_GPIO,
                 s_status.current_level);
    } else {
        ESP_LOGI(TAG,
                 "magnet present: gpio=%d level=%d, LED off",
                 APP_SECURITY_HALL_GPIO,
                 s_status.current_level);
    }

}

static void app_security_apply_output(void)
{
    if (s_status.armed && s_status.breach_active) {
        LED(0);
    } else {
        LED(1);
    }
}

static void app_security_sample_once(void)
{
    s_status.current_level = gpio_get_level(APP_SECURITY_HALL_GPIO);

    if (!s_status.armed) {
        s_absent_samples = 0;
        s_present_samples = 0;
        app_security_set_breach(false);
        app_security_apply_output();
        return;
    }

    if (app_security_magnet_present()) {
        if (s_present_samples < APP_SECURITY_CLEAR_COUNT) {
            s_present_samples++;
        }
        s_absent_samples = 0;
    } else {
        if (s_absent_samples < APP_SECURITY_CONFIRM_COUNT) {
            s_absent_samples++;
        }
        s_present_samples = 0;
    }

    if (s_absent_samples >= APP_SECURITY_CONFIRM_COUNT) {
        app_security_set_breach(true);
    } else if (s_present_samples >= APP_SECURITY_CLEAR_COUNT) {
        app_security_set_breach(false);
    }

    app_security_apply_output();
}

static void app_security_task(void *arg)
{
    (void)arg;

    while (1) {
        app_security_sample_once();
        vTaskDelay(pdMS_TO_TICKS(APP_SECURITY_SAMPLE_MS));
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
    LED(1);

    s_status.secure_level = APP_SECURITY_MAGNET_PRESENT_LEVEL;
    s_status.current_level = gpio_get_level(APP_SECURITY_HALL_GPIO);
    s_status.initialized = true;

    if (xTaskCreate(app_security_task,
                    "security",
                    APP_SECURITY_TASK_STACK,
                    NULL,
                    tskIDLE_PRIORITY + 1,
                    &s_security_task) != pdPASS) {
        s_security_task = NULL;
        s_status.initialized = false;
        return ESP_ERR_NO_MEM;
    }

    app_security_update_ui();
    ESP_LOGI(TAG,
             "hall security started: gpio=%d magnet_present_level=%d current=%d armed=%d",
             APP_SECURITY_HALL_GPIO,
             APP_SECURITY_MAGNET_PRESENT_LEVEL,
             s_status.current_level,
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
        s_absent_samples = 0;
        s_present_samples = 0;
        app_security_set_breach(false);
    }
    app_security_apply_output();
    app_security_update_ui();
    ESP_LOGI(TAG, "security armed=%d", armed);
    return ESP_OK;
}

esp_err_t app_security_calibrate_secure_level(void)
{
    s_status.secure_level = APP_SECURITY_MAGNET_PRESENT_LEVEL;
    s_status.current_level = gpio_get_level(APP_SECURITY_HALL_GPIO);
    s_absent_samples = 0;
    s_present_samples = 0;
    app_security_set_breach(!app_security_magnet_present());
    app_security_apply_output();
    app_security_update_ui();
    ESP_LOGI(TAG,
             "security fixed magnet-present level=%d current=%d",
             s_status.secure_level,
             s_status.current_level);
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
                           "\"magnet_present\":%s,"
                           "\"breach_count\":%lu"
                           "}",
                           s_status.initialized ? "true" : "false",
                           s_status.armed ? "true" : "false",
                           s_status.breach_active ? "true" : "false",
                           s_status.secure_level,
                           s_status.current_level,
                           app_security_magnet_present() ? "true" : "false",
                           (unsigned long)s_status.breach_count);

    return (written < 0 || (size_t)written >= buffer_size) ? ESP_ERR_NO_MEM : ESP_OK;
}