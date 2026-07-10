#include "app_weather.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "nvs.h"
#include "esp_lvgl_port.h"
#include "freertos/FreeRTOS.h"
#include "freertos/timers.h"
#include "ui_clock.h"

#define APP_WEATHER_URL_FORMAT "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f&current=temperature_2m,relative_humidity_2m,weather_code,is_day&daily=weather_code,temperature_2m_max,temperature_2m_min&past_days=1&forecast_days=2&timezone=auto"
#define APP_WEATHER_DEFAULT_LATITUDE 36.3894
#define APP_WEATHER_DEFAULT_LONGITUDE 120.4471
#define APP_WEATHER_NVS_NAMESPACE "weather"
#define APP_WEATHER_NVS_LAT_KEY "lat_e6"
#define APP_WEATHER_NVS_LON_KEY "lon_e6"
#define APP_WEATHER_FETCH_INTERVAL_MS (30 * 60 * 1000)
#define APP_WEATHER_HTTP_TIMEOUT_MS 8000
#define APP_WEATHER_RESPONSE_MAX_LEN 3072

static const char *TAG = "APP_WEATHER";
static TimerHandle_t s_weather_timer;
static app_weather_data_t s_weather;
static double s_weather_latitude = APP_WEATHER_DEFAULT_LATITUDE;
static double s_weather_longitude = APP_WEATHER_DEFAULT_LONGITUDE;
static bool s_weather_location_loaded;

static int32_t weather_coord_to_e6(double value)
{
    return (int32_t)(value >= 0.0 ? value * 1000000.0 + 0.5 : value * 1000000.0 - 0.5);
}

static double weather_coord_from_e6(int32_t value)
{
    return (double)value / 1000000.0;
}

static void app_weather_load_location(void)
{
    if (s_weather_location_loaded) {
        return;
    }

    nvs_handle_t nvs;
    int32_t lat_e6 = weather_coord_to_e6(APP_WEATHER_DEFAULT_LATITUDE);
    int32_t lon_e6 = weather_coord_to_e6(APP_WEATHER_DEFAULT_LONGITUDE);

    if (nvs_open(APP_WEATHER_NVS_NAMESPACE, NVS_READONLY, &nvs) == ESP_OK) {
        (void)nvs_get_i32(nvs, APP_WEATHER_NVS_LAT_KEY, &lat_e6);
        (void)nvs_get_i32(nvs, APP_WEATHER_NVS_LON_KEY, &lon_e6);
        nvs_close(nvs);
    }

    s_weather_latitude = weather_coord_from_e6(lat_e6);
    s_weather_longitude = weather_coord_from_e6(lon_e6);
    s_weather_location_loaded = true;
}

static const char *weather_code_text(int code)
{
    if (code == 0) {
        return "\xE6\x99\xB4";
    }

    if (code == 1 || code == 2) {
        return "\xE5\xA4\x9A\xE4\xBA\x91";
    }

    if (code == 3 || code == 45 || code == 48) {
        return "\xE9\x98\xB4";
    }

    if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82) || code == 95 || code == 96 || code == 99) {
        return "\xE9\x9B\xA8";
    }

    if ((code >= 71 && code <= 77) || (code >= 85 && code <= 86)) {
        return "\xE9\x9B\xAA";
    }

    return "\xE5\xA4\x9A\xE4\xBA\x91";
}

static ui_weather_t weather_code_icon(int code)
{
    if (code == 0) {
        return UI_WEATHER_SUNNY;
    }

    if (code == 1 || code == 2) {
        return UI_WEATHER_CLOUDY;
    }

    if (code == 3 || code == 45 || code == 48) {
        return UI_WEATHER_OVERCAST;
    }

    if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82) || code == 95 || code == 96 || code == 99) {
        return UI_WEATHER_RAIN;
    }

    if ((code >= 71 && code <= 77) || (code >= 85 && code <= 86)) {
        return UI_WEATHER_SNOW;
    }

    return UI_WEATHER_CLOUDY;
}

static int round_float_to_int(double value)
{
    return (int)(value >= 0.0 ? value + 0.5 : value - 0.5);
}

static void app_weather_apply_daily(cJSON *root, app_weather_data_t *next)
{
    cJSON *daily = cJSON_GetObjectItemCaseSensitive(root, "daily");
    if (!cJSON_IsObject(daily) || next == NULL) {
        return;
    }

    cJSON *time_array = cJSON_GetObjectItemCaseSensitive(daily, "time");
    cJSON *code_array = cJSON_GetObjectItemCaseSensitive(daily, "weather_code");
    cJSON *max_array = cJSON_GetObjectItemCaseSensitive(daily, "temperature_2m_max");
    cJSON *min_array = cJSON_GetObjectItemCaseSensitive(daily, "temperature_2m_min");
    if (!cJSON_IsArray(time_array) || !cJSON_IsArray(code_array) ||
        !cJSON_IsArray(max_array) || !cJSON_IsArray(min_array)) {
        return;
    }

    for (uint8_t i = 0; i < APP_WEATHER_DAYS; i++) {
        cJSON *date = cJSON_GetArrayItem(time_array, i);
        cJSON *code = cJSON_GetArrayItem(code_array, i);
        cJSON *temp_max = cJSON_GetArrayItem(max_array, i);
        cJSON *temp_min = cJSON_GetArrayItem(min_array, i);
        if (!cJSON_IsString(date) || date->valuestring == NULL ||
            !cJSON_IsNumber(code) || !cJSON_IsNumber(temp_max) || !cJSON_IsNumber(temp_min)) {
            continue;
        }

        next->days[i].valid = true;
        next->days[i].weather_code = code->valueint;
        next->days[i].temperature_max_c = (int8_t)round_float_to_int(temp_max->valuedouble);
        next->days[i].temperature_min_c = (int8_t)round_float_to_int(temp_min->valuedouble);
        snprintf(next->days[i].text, sizeof(next->days[i].text), "%s", weather_code_text(code->valueint));
        snprintf(next->days[i].date, sizeof(next->days[i].date), "%s", date->valuestring);
    }
}
static esp_err_t app_weather_apply_json(const char *json)
{
    cJSON *root = cJSON_Parse(json);
    if (root == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    cJSON *current = cJSON_GetObjectItemCaseSensitive(root, "current");
    if (!cJSON_IsObject(current)) {
        cJSON_Delete(root);
        return ESP_ERR_INVALID_RESPONSE;
    }

    cJSON *temperature = cJSON_GetObjectItemCaseSensitive(current, "temperature_2m");
    cJSON *humidity = cJSON_GetObjectItemCaseSensitive(current, "relative_humidity_2m");
    cJSON *weather_code = cJSON_GetObjectItemCaseSensitive(current, "weather_code");
    cJSON *is_day = cJSON_GetObjectItemCaseSensitive(current, "is_day");
    cJSON *time_text = cJSON_GetObjectItemCaseSensitive(current, "time");

    if (!cJSON_IsNumber(temperature) || !cJSON_IsNumber(humidity) || !cJSON_IsNumber(weather_code)) {
        cJSON_Delete(root);
        return ESP_ERR_INVALID_RESPONSE;
    }

    app_weather_data_t next = {
        .valid = true,
        .temperature_c = (int8_t)round_float_to_int(temperature->valuedouble),
        .humidity_percent = (uint8_t)round_float_to_int(humidity->valuedouble),
        .weather_code = weather_code->valueint,
        .is_day = !cJSON_IsNumber(is_day) || is_day->valueint != 0,
    };
    snprintf(next.text, sizeof(next.text), "%s", weather_code_text(next.weather_code));
    if (cJSON_IsString(time_text) && time_text->valuestring != NULL) {
        snprintf(next.updated_at, sizeof(next.updated_at), "%s", time_text->valuestring);
    }

    app_weather_apply_daily(root, &next);

    

    s_weather = next;

    ui_clock_data_t ui_data;
    ui_clock_get_data(&ui_data);
    ui_data.weather = weather_code_icon(next.weather_code);
    snprintf(ui_data.weather_text, sizeof(ui_data.weather_text), "%s", next.text);
    ui_clock_set_data(&ui_data);

    cJSON_Delete(root);
    return ESP_OK;
}

esp_err_t app_weather_fetch_now(void)
{
    char response[APP_WEATHER_RESPONSE_MAX_LEN];
    char url[256];
    int used = 0;

    app_weather_load_location();
    snprintf(url, sizeof(url), APP_WEATHER_URL_FORMAT, s_weather_latitude, s_weather_longitude);

    esp_http_client_config_t config = {
        .url = url,
        .timeout_ms = APP_WEATHER_HTTP_TIMEOUT_MS,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        return ESP_FAIL;
    }

    esp_err_t ret = esp_http_client_open(client, 0);
    if (ret != ESP_OK) {
        esp_http_client_cleanup(client);
        return ret;
    }

    int content_length = esp_http_client_fetch_headers(client);
    if (content_length < 0) {
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        return ESP_FAIL;
    }

    while (used < (int)sizeof(response) - 1) {
        int read_len = esp_http_client_read(client,
                                            response + used,
                                            sizeof(response) - 1 - used);
        if (read_len < 0) {
            esp_http_client_close(client);
            esp_http_client_cleanup(client);
            return ESP_FAIL;
        }
        if (read_len == 0) {
            break;
        }
        used += read_len;
    }

    response[used] = '\0';
    int status = esp_http_client_get_status_code(client);
    esp_http_client_close(client);
    esp_http_client_cleanup(client);

    if (status != 200) {
        ESP_LOGW(TAG, "weather http status=%d", status);
        return ESP_FAIL;
    }

    ret = app_weather_apply_json(response);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG,
                 "weather updated: %s %dC %u%% code=%d",
                 s_weather.text,
                 s_weather.temperature_c,
                 s_weather.humidity_percent,
                 s_weather.weather_code);
    }

    return ret;
}

static void app_weather_timer_cb(TimerHandle_t timer)
{
    (void)timer;
    esp_err_t ret = app_weather_fetch_now();
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "weather fetch skipped/failed: %s", esp_err_to_name(ret));
    }
}

esp_err_t app_weather_start(void)
{
    app_weather_load_location();

    if (s_weather_timer != NULL) {
        return ESP_OK;
    }

    s_weather_timer = xTimerCreate("weather",
                                   pdMS_TO_TICKS(APP_WEATHER_FETCH_INTERVAL_MS),
                                   pdTRUE,
                                   NULL,
                                   app_weather_timer_cb);
    if (s_weather_timer == NULL) {
        return ESP_ERR_NO_MEM;
    }

    xTimerStart(s_weather_timer, 0);
    return ESP_OK;
}

void app_weather_get(app_weather_data_t *data)
{
    if (data == NULL) {
        return;
    }

    *data = s_weather;
}

esp_err_t app_weather_get_json(char *buffer, size_t buffer_size)
{
    if (buffer == NULL || buffer_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    int written = snprintf(buffer,
                           buffer_size,
                           "{"
                           "\"ok\":true,"
                           "\"valid\":%s,"
                           "\"temperature_c\":%d,"
                           "\"humidity_percent\":%u,"
                           "\"weather_code\":%d,"
                           "\"text\":\"%s\","
                           "\"is_day\":%s,"
                           "\"updated_at\":\"%s\""
                           "}",
                           s_weather.valid ? "true" : "false",
                           s_weather.temperature_c,
                           s_weather.humidity_percent,
                           s_weather.weather_code,
                           s_weather.text,
                           s_weather.is_day ? "true" : "false",
                           s_weather.updated_at);

    return (written < 0 || (size_t)written >= buffer_size) ? ESP_ERR_NO_MEM : ESP_OK;
}
esp_err_t app_weather_set_location(double latitude, double longitude)
{
    if (latitude < -90.0 || latitude > 90.0 || longitude < -180.0 || longitude > 180.0) {
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t nvs;
    esp_err_t ret = nvs_open(APP_WEATHER_NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (ret != ESP_OK) {
        return ret;
    }

    ret = nvs_set_i32(nvs, APP_WEATHER_NVS_LAT_KEY, weather_coord_to_e6(latitude));
    if (ret == ESP_OK) {
        ret = nvs_set_i32(nvs, APP_WEATHER_NVS_LON_KEY, weather_coord_to_e6(longitude));
    }
    if (ret == ESP_OK) {
        ret = nvs_commit(nvs);
    }
    nvs_close(nvs);

    if (ret == ESP_OK) {
        s_weather_latitude = latitude;
        s_weather_longitude = longitude;
        s_weather_location_loaded = true;
        ESP_LOGI(TAG, "weather location set: %.4f, %.4f", latitude, longitude);
    }

    return ret;
}

void app_weather_get_location(double *latitude, double *longitude)
{
    app_weather_load_location();
    if (latitude != NULL) {
        *latitude = s_weather_latitude;
    }
    if (longitude != NULL) {
        *longitude = s_weather_longitude;
    }
}






