#include "app_security.h"

#include <stdio.h>
#include <string.h>

#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led.h"
#include "nvs.h"
#include "nvs_flash.h"

#define APP_SECURITY_SAMPLE_MS 100
#define APP_SECURITY_CONFIRM_COUNT 2
#define APP_SECURITY_CLEAR_COUNT 2
#define APP_SECURITY_TASK_STACK 4096
#define APP_SECURITY_MAGNET_PRESENT_LEVEL 0
#define APP_SECURITY_NVS_NAMESPACE "security"
#define APP_SECURITY_NVS_PIN_KEY "pin"

static const char *TAG = "APP_SECURITY";
static TaskHandle_t s_security_task;
static app_security_status_t s_status = {
    .armed = true,
    .user_unlocked = false,
    .secure_level = APP_SECURITY_MAGNET_PRESENT_LEVEL,
    .current_level = -1,
};
static uint8_t s_absent_samples;
static uint8_t s_present_samples;
static char s_pin[APP_SECURITY_PIN_MAX_LEN + 1] = APP_SECURITY_PIN_DEFAULT;
static app_security_locked_cb_t s_locked_cb;

static void app_security_notify_locked(void)
{
    if (s_locked_cb != NULL) {
        s_locked_cb();
    }
}

static bool app_security_magnet_present(void)
{
    return s_status.current_level == APP_SECURITY_MAGNET_PRESENT_LEVEL;
}

static void app_security_ensure_nvs(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        (void)nvs_flash_erase();
        (void)nvs_flash_init();
    }
}

static void app_security_load_pin(void)
{
    nvs_handle_t nvs;
    size_t len = sizeof(s_pin);

    snprintf(s_pin, sizeof(s_pin), "%s", APP_SECURITY_PIN_DEFAULT);

    if (nvs_open(APP_SECURITY_NVS_NAMESPACE, NVS_READONLY, &nvs) != ESP_OK) {
        return;
    }

    if (nvs_get_str(nvs, APP_SECURITY_NVS_PIN_KEY, s_pin, &len) != ESP_OK || s_pin[0] == '\0') {
        snprintf(s_pin, sizeof(s_pin), "%s", APP_SECURITY_PIN_DEFAULT);
    }
    nvs_close(nvs);
}

static void app_security_save_default_pin_if_needed(void)
{
    nvs_handle_t nvs;
    size_t len = 0;

    if (nvs_open(APP_SECURITY_NVS_NAMESPACE, NVS_READWRITE, &nvs) != ESP_OK) {
        return;
    }

    if (nvs_get_str(nvs, APP_SECURITY_NVS_PIN_KEY, NULL, &len) == ESP_ERR_NVS_NOT_FOUND) {
        if (nvs_set_str(nvs, APP_SECURITY_NVS_PIN_KEY, APP_SECURITY_PIN_DEFAULT) == ESP_OK) {
            (void)nvs_commit(nvs);
        }
    }
    nvs_close(nvs);
}

static esp_err_t app_security_store_pin(const char *pin)
{
    nvs_handle_t nvs;

    if (pin == NULL || pin[0] == '\0' || strlen(pin) > APP_SECURITY_PIN_MAX_LEN) {
        return ESP_ERR_INVALID_ARG;
    }

    if (nvs_open(APP_SECURITY_NVS_NAMESPACE, NVS_READWRITE, &nvs) != ESP_OK) {
        return ESP_FAIL;
    }

    esp_err_t ret = nvs_set_str(nvs, APP_SECURITY_NVS_PIN_KEY, pin);
    if (ret == ESP_OK) {
        ret = nvs_commit(nvs);
    }
    nvs_close(nvs);

    if (ret == ESP_OK) {
        snprintf(s_pin, sizeof(s_pin), "%s", pin);
    }
    return ret;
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
        if (s_status.user_unlocked) {
            s_status.user_unlocked = false;
            ESP_LOGI(TAG, "auto-lock: magnet removed");
            app_security_notify_locked();
        }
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

    app_security_ensure_nvs();
    app_security_save_default_pin_if_needed();
    app_security_load_pin();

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
    s_status.user_unlocked = false;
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
    status->user_unlocked = s_status.user_unlocked;
}

bool app_security_is_unlocked(void)
{
    return s_status.user_unlocked;
}

bool app_security_magnet_is_present(void)
{
    s_status.current_level = gpio_get_level(APP_SECURITY_HALL_GPIO);
    return app_security_magnet_present();
}

esp_err_t app_security_lock(void)
{
    bool was_unlocked = s_status.user_unlocked;
    s_status.user_unlocked = false;
    ESP_LOGI(TAG, "user locked");
    if (was_unlocked) {
        app_security_notify_locked();
    }
    return ESP_OK;
}

void app_security_set_locked_callback(app_security_locked_cb_t cb)
{
    s_locked_cb = cb;
}

esp_err_t app_security_try_unlock(const char *pin)
{
    if (pin == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    s_status.current_level = gpio_get_level(APP_SECURITY_HALL_GPIO);
    if (!app_security_magnet_present()) {
        ESP_LOGW(TAG, "unlock denied: magnet absent");
        return ESP_ERR_INVALID_STATE;
    }

    if (strcmp(pin, s_pin) != 0) {
        ESP_LOGW(TAG, "unlock denied: bad pin");
        return ESP_ERR_INVALID_ARG;
    }

    s_status.user_unlocked = true;
    ESP_LOGI(TAG, "user unlocked");
    return ESP_OK;
}

esp_err_t app_security_verify_pin(const char *pin)
{
    if (pin == NULL || pin[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }

    if (strcmp(pin, s_pin) != 0) {
        return ESP_ERR_INVALID_ARG;
    }
    return ESP_OK;
}

esp_err_t app_security_change_pin(const char *old_pin, const char *new_pin)
{
    size_t new_len;

    if (old_pin == NULL || new_pin == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (strcmp(old_pin, s_pin) != 0) {
        ESP_LOGW(TAG, "change pin denied: bad old pin");
        return ESP_ERR_INVALID_ARG;
    }

    new_len = strlen(new_pin);
    if (new_len < 4 || new_len > APP_SECURITY_PIN_MAX_LEN) {
        return ESP_ERR_INVALID_SIZE;
    }

    esp_err_t ret = app_security_store_pin(new_pin);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "pin changed");
    }
    return ret;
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
                           "\"user_unlocked\":%s,"
                           "\"secure_level\":%d,"
                           "\"current_level\":%d,"
                           "\"magnet_present\":%s,"
                           "\"breach_count\":%lu"
                           "}",
                           s_status.initialized ? "true" : "false",
                           s_status.armed ? "true" : "false",
                           s_status.breach_active ? "true" : "false",
                           s_status.user_unlocked ? "true" : "false",
                           s_status.secure_level,
                           s_status.current_level,
                           app_security_magnet_present() ? "true" : "false",
                           (unsigned long)s_status.breach_count);

    return (written < 0 || (size_t)written >= buffer_size) ? ESP_ERR_NO_MEM : ESP_OK;
}
