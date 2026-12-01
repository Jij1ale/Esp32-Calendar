#include "app_control.h"
#include "app_weather.h"
#include "app_smoke.h"
#include "app_security.h"
#include "app_wifi.h"

#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "cJSON.h"
#include "clock.h"
#include "dfplayer.h"
#include "esp_check.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "rtc_ds3231.h"
#include "ui_clock.h"
#include "ui_events.h"
#include "ui_menu.h"

static const char *TAG = "APP_CONTROL";
static httpd_handle_t s_httpd;

static void app_control_set_cors(httpd_req_t *req)
{
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Methods", "GET,POST,OPTIONS");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Headers", "Content-Type");
}

static bool json_get_int(cJSON *root, const char *name, int *value)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(root, name);
    if (!cJSON_IsNumber(item)) {
        return false;
    }

    *value = item->valueint;
    return true;
}

static bool json_get_bool(cJSON *root, const char *name, bool *value)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(root, name);
    if (cJSON_IsBool(item)) {
        *value = cJSON_IsTrue(item);
        return true;
    }

    if (cJSON_IsNumber(item)) {
        *value = item->valueint != 0;
        return true;
    }

    return false;
}


static const char *json_get_string(cJSON *root, const char *name)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(root, name);
    if (!cJSON_IsString(item) || item->valuestring == NULL) {
        return NULL;
    }

    return item->valuestring;
}
static const char *weekday_text(int wday)
{
    static const char *days[] = {
        "\xE5\x91\xA8\xE6\x97\xA5",
        "\xE5\x91\xA8\xE4\xB8\x80",
        "\xE5\x91\xA8\xE4\xBA\x8C",
        "\xE5\x91\xA8\xE4\xB8\x89",
        "\xE5\x91\xA8\xE5\x9B\x9B",
        "\xE5\x91\xA8\xE4\xBA\x94",
        "\xE5\x91\xA8\xE5\x85\xAD",
    };

    if (wday < 0 || wday > 6) {
        return days[0];
    }

    return days[wday];
}

static esp_err_t app_control_read_body(httpd_req_t *req, char *buffer, size_t buffer_size)
{
    size_t received = 0;

    if (buffer == NULL || buffer_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    if (req->content_len >= buffer_size) {
        return ESP_ERR_INVALID_SIZE;
    }

    while (received < req->content_len) {
        int ret = httpd_req_recv(req,
                                 buffer + received,
                                 req->content_len - received);
        if (ret <= 0) {
            return ESP_FAIL;
        }
        received += (size_t)ret;
    }

    buffer[received] = '\0';
    return ESP_OK;
}

static void app_control_send_json_error(httpd_req_t *req, const char *status, const char *message)
{
    char response[128];

    snprintf(response,
             sizeof(response),
             "{\"ok\":false,\"error\":\"%s\"}",
             message != NULL ? message : "request failed");

    app_control_set_cors(req);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_status(req, status);
    httpd_resp_sendstr(req, response);
}

esp_err_t app_control_get_status_json(char *buffer, size_t buffer_size)
{
    ui_clock_data_t data;
    struct tm timeinfo = {0};
    time_t now = 0;
    app_weather_data_t weather;
    app_smoke_status_t smoke;
    app_security_status_t security;
    char alarms_json[512];
    size_t alarms_used = 0;

    if (buffer == NULL || buffer_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    ui_clock_get_data(&data);
    clock_alarm_get(&data.alarm_hour, &data.alarm_minute, &data.alarm_enabled);
    app_weather_get(&weather);
    app_smoke_get_status(&smoke);
    app_security_get_status(&security);

    alarms_used = (size_t)snprintf(alarms_json, sizeof(alarms_json), "[");
    for (uint8_t i = 0; i < CLOCK_ALARM_MAX && alarms_used < sizeof(alarms_json); i++) {
        uint8_t hour = 0;
        uint8_t minute = 0;
        bool enabled = false;
        uint16_t track = clock_alarm_get_track_at(i);
        clock_alarm_get_at(i, &hour, &minute, &enabled);
        int item_written = snprintf(alarms_json + alarms_used,
                                    sizeof(alarms_json) - alarms_used,
                                    "%s{\"index\":%u,\"enabled\":%s,\"hour\":%u,\"minute\":%u,\"track\":%u}",
                                    i == 0 ? "" : ",",
                                    i,
                                    enabled ? "true" : "false",
                                    hour,
                                    minute,
                                    track);
        if (item_written < 0 || (size_t)item_written >= sizeof(alarms_json) - alarms_used) {
            return ESP_ERR_NO_MEM;
        }
        alarms_used += (size_t)item_written;
    }
    if (alarms_used + 2 > sizeof(alarms_json)) {
        return ESP_ERR_NO_MEM;
    }
    snprintf(alarms_json + alarms_used, sizeof(alarms_json) - alarms_used, "]");

    time(&now);
    localtime_r(&now, &timeinfo);

    int written = snprintf(buffer,
                           buffer_size,
                           "{"
                           "\"ok\":true,"
                           "\"temperature_c\":%d,"
                           "\"humidity_percent\":%u,"
                           "\"time\":{"
                           "\"year\":%d,"
                           "\"month\":%d,"
                           "\"day\":%d,"
                           "\"hour\":%u,"
                           "\"minute\":%u,"
                           "\"second\":%u,"
                           "\"use_24h\":%s"
                           "},"
                           "\"alarm\":{"
                           "\"enabled\":%s,"
                           "\"hour\":%u,"
                           "\"minute\":%u,"
                           "\"active\":%s"
                           "},"
                           "\"alarms\":%s,"
                           "\"weather\":{"
                           "\"valid\":%s,"
                           "\"temperature_c\":%d,"
                           "\"humidity_percent\":%u,"
                           "\"weather_code\":%d,"
                           "\"text\":\"%s\","
                           "\"updated_at\":\"%s\""
                           "},"
                           "\"smoke\":{"
                           "\"initialized\":%s,"
                           "\"alarm_active\":%s,"
                           "\"raw\":%u,"
                           "\"filtered\":%u,"
                           "\"threshold\":%u,"
                           "\"alarm_count\":%lu"
                           "},"
                           "\"security\":{"
                           "\"initialized\":%s,"
                           "\"armed\":%s,"
                           "\"breach_active\":%s,"
                           "\"secure_level\":%d,"
                           "\"current_level\":%d,"
                           "\"breach_count\":%lu"
                           "},"
                           "\"status\":{"
                           "\"wifi_connected\":%s,"
                           "\"bluetooth_connected\":%s,"
                           "\"unread_count\":%u,"
                           "\"smoke_value\":%u,"
                           "\"unlocked\":%s"
                           "}"
                           "}",
                           data.temperature,
                           data.humidity,
                           timeinfo.tm_year + 1900,
                           timeinfo.tm_mon + 1,
                           timeinfo.tm_mday,
                           data.hour,
                           data.minute,
                           data.second,
                           data.use_24h ? "true" : "false",
                           data.alarm_enabled ? "true" : "false",
                           data.alarm_hour,
                           data.alarm_minute,
                           clock_alarm_is_active() ? "true" : "false",
                           alarms_json,
                           weather.valid ? "true" : "false",
                           weather.temperature_c,
                           weather.humidity_percent,
                           weather.weather_code,
                           weather.text,
                           weather.updated_at,
                           smoke.initialized ? "true" : "false",
                           smoke.alarm_active ? "true" : "false",
                           smoke.raw,
                           smoke.filtered,
                           smoke.threshold,
                           (unsigned long)smoke.alarm_count,
                           security.initialized ? "true" : "false",
                           security.armed ? "true" : "false",
                           security.breach_active ? "true" : "false",
                           security.secure_level,
                           security.current_level,
                           (unsigned long)security.breach_count,
                           data.wifi_connected ? "true" : "false",
                           data.bluetooth_connected ? "true" : "false",
                           data.unread_count,
                           data.smoke_value,
                           security.user_unlocked ? "true" : "false");

    if (written < 0 || (size_t)written >= buffer_size) {
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}
static esp_err_t app_control_require_unlocked(const char *operation)
{
    if (app_security_is_unlocked()) {
        return ESP_OK;
    }

    ESP_LOGW(TAG, "remote operation blocked while locked: %s",
             operation != NULL ? operation : "unknown");
    return ESP_ERR_INVALID_STATE;
}

esp_err_t app_control_set_time_json(const char *json)
{
    cJSON *root = NULL;
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    int weekday = -1;
    bool use_24h = true;
    bool has_use_24h = false;
    struct tm timeinfo = {0};
    struct timeval now = {0};
    ui_clock_data_t ui_data;
    esp_err_t rtc_ret = ESP_OK;

    if (json == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    ESP_RETURN_ON_ERROR(app_control_require_unlocked("set_time"), TAG, "device locked");

    root = cJSON_Parse(json);
    if (root == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (!json_get_int(root, "year", &year) ||
        !json_get_int(root, "month", &month) ||
        !json_get_int(root, "day", &day) ||
        !json_get_int(root, "hour", &hour) ||
        !json_get_int(root, "minute", &minute)) {
        cJSON_Delete(root);
        return ESP_ERR_INVALID_ARG;
    }

    if (!json_get_int(root, "second", &second)) {
        second = 0;
    }
    if (!json_get_int(root, "weekday", &weekday)) {
        weekday = -1;
    }
    has_use_24h = json_get_bool(root, "use_24h", &use_24h);

    cJSON_Delete(root);

    if (year < 2000 || year > 2099 ||
        month < 1 || month > 12 ||
        day < 1 || day > 31 ||
        hour < 0 || hour > 23 ||
        minute < 0 || minute > 59 ||
        second < 0 || second > 59) {
        return ESP_ERR_INVALID_ARG;
    }
    if (weekday < -1 || weekday > 6) {
        return ESP_ERR_INVALID_ARG;
    }

    setenv("TZ", "CST-8", 1);
    tzset();

    timeinfo.tm_year = year - 1900;
    timeinfo.tm_mon = month - 1;
    timeinfo.tm_mday = day;
    timeinfo.tm_hour = hour;
    timeinfo.tm_min = minute;
    timeinfo.tm_sec = second;
    timeinfo.tm_isdst = -1;

    time_t epoch = mktime(&timeinfo);
    if (epoch < 0) {
        return ESP_ERR_INVALID_ARG;
    }

    localtime_r(&epoch, &timeinfo);
    /* Always use calendar-computed weekday; ignore client weekday override. */
    (void)weekday;
    now.tv_sec = epoch;
    now.tv_usec = 0;

    ESP_RETURN_ON_ERROR(settimeofday(&now, NULL), TAG, "set system time failed");
    rtc_ret = rtc_ds3231_set_time(&timeinfo);
    if (rtc_ret != ESP_OK) {
        ESP_LOGW(TAG, "RTC write failed, system time kept: %s", esp_err_to_name(rtc_ret));
    }

    ui_clock_get_data(&ui_data);
    ui_data.sync_from_system_time = true;
    ui_data.hour = (uint8_t)timeinfo.tm_hour;
    ui_data.minute = (uint8_t)timeinfo.tm_min;
    ui_data.second = (uint8_t)timeinfo.tm_sec;
    strftime(ui_data.date_text, sizeof(ui_data.date_text), "%Y-%m-%d", &timeinfo);
    snprintf(ui_data.weekday, sizeof(ui_data.weekday), "%s", weekday_text(timeinfo.tm_wday));
    if (has_use_24h) {
        ui_data.use_24h = use_24h;
    }
    ui_clock_set_data_silent(&ui_data);

    ESP_LOGI(TAG,
             "time set from app: %04d-%02d-%02d %02d:%02d:%02d",
             timeinfo.tm_year + 1900,
             timeinfo.tm_mon + 1,
             timeinfo.tm_mday,
             timeinfo.tm_hour,
             timeinfo.tm_min,
             timeinfo.tm_sec);

    return ESP_OK;
}


static size_t json_escape(char *dst, size_t dst_size, const char *src)
{
    size_t used = 0;

    if (dst == NULL || dst_size == 0) {
        return 0;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return 0;
    }

    for (size_t i = 0; src[i] != '\0' && used + 1 < dst_size; i++) {
        char ch = src[i];
        if ((ch == '"' || ch == '\\') && used + 2 < dst_size) {
            dst[used++] = '\\';
            dst[used++] = ch;
        } else if ((unsigned char)ch >= 0x20) {
            dst[used++] = ch;
        }
    }
    dst[used] = '\0';
    return used;
}

esp_err_t app_control_get_events_json(char *buffer, size_t buffer_size)
{
    size_t used = 0;
    uint8_t count = ui_events_count();

    if (buffer == NULL || buffer_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    int written = snprintf(buffer, buffer_size, "{\"ok\":true,\"events\":[");
    if (written < 0 || (size_t)written >= buffer_size) {
        return ESP_ERR_NO_MEM;
    }
    used = (size_t)written;

    for (uint8_t i = 0; i < count; i++) {
        ui_event_item_t event;
        char escaped[UI_EVENT_CONTENT_MAX_LEN * 2];

        if (!ui_events_get(i, &event)) {
            continue;
        }
        json_escape(escaped, sizeof(escaped), event.content);
        written = snprintf(buffer + used,
                           buffer_size - used,
                           "%s{\"content\":\"%s\",\"year\":%u,\"month\":%u,\"day\":%u,\"hour\":%u,\"minute\":%u}",
                           i == 0 ? "" : ",",
                           escaped,
                           event.year,
                           event.month,
                           event.day,
                           event.hour,
                           event.minute);
        if (written < 0 || (size_t)written >= buffer_size - used) {
            return ESP_ERR_NO_MEM;
        }
        used += (size_t)written;
    }

    written = snprintf(buffer + used, buffer_size - used, "]}");
    if (written < 0 || (size_t)written >= buffer_size - used) {
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

esp_err_t app_control_set_event_json(const char *json)
{
    cJSON *root = NULL;
    const char *content = NULL;
    const char *time_text = NULL;
    const char *date_text = NULL;
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    ui_event_item_t event = {0};

    if (json == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    ESP_RETURN_ON_ERROR(app_control_require_unlocked("set_event"), TAG, "device locked");

    root = cJSON_Parse(json);
    if (root == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    content = json_get_string(root, "content");
    if (content == NULL || content[0] == '\0') {
        cJSON_Delete(root);
        return ESP_ERR_INVALID_ARG;
    }

    if (!json_get_int(root, "year", &year) ||
        !json_get_int(root, "month", &month) ||
        !json_get_int(root, "day", &day) ||
        !json_get_int(root, "hour", &hour) ||
        !json_get_int(root, "minute", &minute)) {
        time_text = json_get_string(root, "time");
        date_text = json_get_string(root, "date");
        if (time_text != NULL && sscanf(time_text, "%d-%d-%d %d:%d", &year, &month, &day, &hour, &minute) == 5) {
        } else if (date_text != NULL && time_text != NULL &&
                   sscanf(date_text, "%d-%d-%d", &year, &month, &day) == 3 &&
                   sscanf(time_text, "%d:%d", &hour, &minute) == 2) {
        } else {
            cJSON_Delete(root);
            return ESP_ERR_INVALID_ARG;
        }
    }

    event.year = (uint16_t)year;
    event.month = (uint8_t)month;
    event.day = (uint8_t)day;
    event.hour = (uint8_t)hour;
    event.minute = (uint8_t)minute;
    snprintf(event.content, sizeof(event.content), "%s", content);
    event.content[sizeof(event.content) - 1] = '\0';

    cJSON_Delete(root);

    if (!ui_events_add(&event)) {
        return ESP_ERR_INVALID_ARG;
    }

    ui_clock_update();
    ui_events_refresh_if_open();
    ESP_LOGI(TAG, "event added: %04d-%02d-%02d %02d:%02d %s", year, month, day, hour, minute, event.content);
    return ESP_OK;
}

esp_err_t app_control_set_alarm_json(const char *json)
{
    cJSON *root = NULL;
    int hour = 0;
    int minute = 0;
    int index = 0;
    int track = 0;
    bool enabled = false;
    bool has_track = false;
    bool has_enabled = false;
    bool has_hour = false;
    bool has_minute = false;
    uint8_t cur_hour = 0;
    uint8_t cur_minute = 0;
    bool cur_enabled = false;
    ui_clock_data_t ui_data;

    if (json == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    ESP_RETURN_ON_ERROR(app_control_require_unlocked("set_alarm"), TAG, "device locked");

    root = cJSON_Parse(json);
    if (root == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (!json_get_int(root, "index", &index)) {
        index = 0;
    }

    has_enabled = json_get_bool(root, "enabled", &enabled);
    has_hour = json_get_int(root, "hour", &hour);
    has_minute = json_get_int(root, "minute", &minute);
    has_track = json_get_int(root, "track", &track);

    cJSON_Delete(root);

    if (index < 0 || index >= CLOCK_ALARM_MAX) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!has_enabled && !has_hour && !has_minute && !has_track) {
        return ESP_ERR_INVALID_ARG;
    }
    if (has_hour && (hour < 0 || hour > 23)) {
        return ESP_ERR_INVALID_ARG;
    }
    if (has_minute && (minute < 0 || minute > 59)) {
        return ESP_ERR_INVALID_ARG;
    }
    if (has_track && (track < 1 || track > CLOCK_ALARM_TRACK_MAX)) {
        return ESP_ERR_INVALID_ARG;
    }

    clock_alarm_get_at((uint8_t)index, &cur_hour, &cur_minute, &cur_enabled);
    if (!has_hour) {
        hour = cur_hour;
    }
    if (!has_minute) {
        minute = cur_minute;
    }
    if (!has_enabled) {
        enabled = cur_enabled;
    }

    clock_alarm_set_at((uint8_t)index, (uint8_t)hour, (uint8_t)minute, enabled);

    if (has_track) {
        clock_alarm_set_track_at((uint8_t)index, (uint16_t)track);
    }

    if (index == 0) {
        ui_clock_get_data(&ui_data);
        ui_data.alarm_enabled = enabled;
        ui_data.alarm_hour = (uint8_t)hour;
        ui_data.alarm_minute = (uint8_t)minute;
        ui_clock_set_data_silent(&ui_data);
    } else {
        ui_clock_update();
    }

    ESP_LOGI(TAG,
             "alarm set from app: index=%d enabled=%d time=%02d:%02d track=%d",
             index,
             enabled,
             hour,
             minute,
             has_track ? track : -1);

    return ESP_OK;
}

esp_err_t app_control_set_time_format_json(const char *json)
{
    cJSON *root = NULL;
    bool use_24h = true;
    ui_clock_data_t ui_data;

    if (json == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    ESP_RETURN_ON_ERROR(app_control_require_unlocked("set_time_format"), TAG, "device locked");

    root = cJSON_Parse(json);
    if (root == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!json_get_bool(root, "use_24h", &use_24h)) {
        cJSON_Delete(root);
        return ESP_ERR_INVALID_ARG;
    }
    cJSON_Delete(root);

    ui_clock_get_data(&ui_data);
    ui_data.use_24h = use_24h;
    ui_clock_set_data(&ui_data);
    ESP_LOGI(TAG, "time format set: use_24h=%d", use_24h);
    return ESP_OK;
}

esp_err_t app_control_delete_event_json(const char *json)
{
    cJSON *root = NULL;
    const char *content = NULL;
    char content_buf[UI_EVENT_CONTENT_MAX_LEN];
    int removed = 0;

    if (json == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    ESP_RETURN_ON_ERROR(app_control_require_unlocked("delete_event"), TAG, "device locked");

    root = cJSON_Parse(json);
    if (root == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    content = json_get_string(root, "content");
    if (content == NULL || content[0] == '\0') {
        cJSON_Delete(root);
        return ESP_ERR_INVALID_ARG;
    }
    /* Must copy before cJSON_Delete — json_get_string points into the tree. */
    snprintf(content_buf, sizeof(content_buf), "%s", content);
    content_buf[sizeof(content_buf) - 1] = '\0';
    cJSON_Delete(root);

    /* Ignore date filters from phone/LLM — match by content only (more reliable). */
    removed = ui_events_remove_all_matching(content_buf);
    if (removed <= 0) {
        /* Strip leftover command words if phone/LLM left them in content. */
        char stripped[UI_EVENT_CONTENT_MAX_LEN];
        const char *p = content_buf;
        static const char *prefixes[] = {
            "删除事件", "去掉事件", "移除事件", "删除", "去掉", "移除", "事件",
        };
        bool changed = false;
        snprintf(stripped, sizeof(stripped), "%s", content_buf);
        for (size_t i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); i++) {
            size_t plen = strlen(prefixes[i]);
            if (strncmp(stripped, prefixes[i], plen) == 0) {
                memmove(stripped, stripped + plen, strlen(stripped + plen) + 1);
                changed = true;
            }
        }
        /* trim leading spaces */
        p = stripped;
        while (*p == ' ' || *p == '\t') {
            p++;
            changed = true;
        }
        if (changed && p[0] != '\0' && strcmp(p, content_buf) != 0) {
            removed = ui_events_remove_all_matching(p);
            if (removed > 0) {
                ESP_LOGI(TAG, "event deleted x%d after strip content='%s'", removed, p);
                ui_clock_update();
                ui_events_refresh_if_open();
                return ESP_OK;
            }
        }
        ESP_LOGW(TAG, "delete_event not found (count=%u): '%s'",
                 (unsigned)ui_events_count(), content_buf);
        return ESP_ERR_NOT_FOUND;
    }

    ui_clock_update();
    ui_events_refresh_if_open();
    ESP_LOGI(TAG, "event deleted x%d matching content='%s'", removed, content_buf);
    return ESP_OK;
}
esp_err_t app_control_set_security_json(const char *json)
{
    cJSON *root = NULL;
    bool armed = false;
    bool calibrate = false;
    const char *old_pin = NULL;
    const char *new_pin = NULL;
    esp_err_t ret = ESP_OK;

    if (json == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    ESP_RETURN_ON_ERROR(app_control_require_unlocked("set_security"), TAG, "device locked");

    root = cJSON_Parse(json);
    if (root == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (json_get_bool(root, "armed", &armed)) {
        ret = app_security_set_armed(armed);
    }

    if (ret == ESP_OK && json_get_bool(root, "calibrate", &calibrate) && calibrate) {
        ret = app_security_calibrate_secure_level();
    }

    old_pin = json_get_string(root, "old_pin");
    new_pin = json_get_string(root, "new_pin");
    if (ret == ESP_OK && (old_pin != NULL || new_pin != NULL)) {
        if (old_pin == NULL || new_pin == NULL) {
            ret = ESP_ERR_INVALID_ARG;
        } else {
            ret = app_security_change_pin(old_pin, new_pin);
        }
    }

    cJSON_Delete(root);
    return ret;
}
esp_err_t app_control_unlock_json(const char *json)
{
    cJSON *root = NULL;
    const char *pin = NULL;
    esp_err_t ret = ESP_OK;

    if (json == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    root = cJSON_Parse(json);
    if (root == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    pin = json_get_string(root, "pin");
    if (pin == NULL || pin[0] == '\0') {
        cJSON_Delete(root);
        return ESP_ERR_INVALID_ARG;
    }

    ret = app_security_try_unlock(pin);
    cJSON_Delete(root);

    if (ret == ESP_OK) {
        ui_clock_update();
        ESP_LOGI(TAG, "remote unlock succeeded");
    } else if (ret == ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "remote unlock denied: magnet absent");
    } else if (ret == ESP_ERR_INVALID_ARG) {
        ESP_LOGW(TAG, "remote unlock denied: bad pin");
    }

    return ret;
}
esp_err_t app_control_set_smoke_json(const char *json)
{
    cJSON *root = NULL;
    int threshold = 0;

    if (json == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    ESP_RETURN_ON_ERROR(app_control_require_unlocked("set_smoke_threshold"), TAG, "device locked");

    root = cJSON_Parse(json);
    if (root == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (!json_get_int(root, "threshold", &threshold)) {
        cJSON_Delete(root);
        return ESP_ERR_INVALID_ARG;
    }

    cJSON_Delete(root);

    if (threshold < 0 || threshold > 4095) {
        return ESP_ERR_INVALID_ARG;
    }

    return app_smoke_set_threshold((uint16_t)threshold);
}

esp_err_t app_control_set_volume_json(const char *json)
{
    cJSON *root = NULL;
    int volume = 0;
    int delta = 0;
    bool has_volume = false;
    bool has_delta = false;
    int target;

    if (json == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    ESP_RETURN_ON_ERROR(app_control_require_unlocked("set_volume"), TAG, "device locked");

    root = cJSON_Parse(json);
    if (root == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    has_volume = json_get_int(root, "volume", &volume);
    has_delta = json_get_int(root, "delta", &delta);
    cJSON_Delete(root);

    if (!has_volume && !has_delta) {
        return ESP_ERR_INVALID_ARG;
    }

    if (has_volume) {
        target = volume;
    } else {
        target = (int)dfplayer_get_volume() + delta;
    }
    if (target < 0) {
        target = 0;
    } else if (target > 30) {
        target = 30;
    }

    ESP_RETURN_ON_ERROR(dfplayer_set_volume((uint8_t)target), TAG, "set volume failed");
    ESP_LOGI(TAG, "volume set to %d", target);
    return ESP_OK;
}

esp_err_t app_control_set_wifi_json(const char *json)
{
    cJSON *root = NULL;
    const char *ssid = NULL;
    const char *password = NULL;
    esp_err_t ret;

    if (json == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    ESP_RETURN_ON_ERROR(app_control_require_unlocked("set_wifi"), TAG, "device locked");

    root = cJSON_Parse(json);
    if (root == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    ssid = json_get_string(root, "ssid");
    password = json_get_string(root, "password");
    if (ssid == NULL || ssid[0] == '\0') {
        cJSON_Delete(root);
        return ESP_ERR_INVALID_ARG;
    }

    ret = app_wifi_connect_sta(ssid, password != NULL ? password : "");
    cJSON_Delete(root);
    return ret;
}

esp_err_t app_control_get_weather_json(char *buffer, size_t buffer_size)
{
    esp_err_t ret = app_weather_fetch_now();
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "weather refresh failed: %s", esp_err_to_name(ret));
    }

    return app_weather_get_json(buffer, buffer_size);
}
esp_err_t app_control_handle_command_json(const char *json, char *response, size_t response_size)
{
    cJSON *root = NULL;
    cJSON *cmd = NULL;
    char cmd_name[32] = {0};
    esp_err_t ret = ESP_ERR_INVALID_ARG;

    if (json == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    root = cJSON_Parse(json);
    if (root == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    cmd = cJSON_GetObjectItemCaseSensitive(root, "cmd");
    if (!cJSON_IsString(cmd) || cmd->valuestring == NULL) {
        cJSON_Delete(root);
        return ESP_ERR_INVALID_ARG;
    }

    snprintf(cmd_name, sizeof(cmd_name), "%s", cmd->valuestring);

    if (strcmp(cmd_name, "set_time") == 0) {
        ret = app_control_set_time_json(json);
    } else if (strcmp(cmd_name, "set_time_format") == 0) {
        ret = app_control_set_time_format_json(json);
    } else if (strcmp(cmd_name, "set_alarm") == 0) {
        ret = app_control_set_alarm_json(json);
    } else if (strcmp(cmd_name, "add_event") == 0 || strcmp(cmd_name, "set_event") == 0) {
        ret = app_control_set_event_json(json);
    } else if (strcmp(cmd_name, "delete_event") == 0) {
        ret = app_control_delete_event_json(json);
    } else if (strcmp(cmd_name, "clear_events") == 0) {
        ret = app_control_require_unlocked("clear_events");
        if (ret == ESP_OK) {
            ui_events_clear();
            ui_clock_update();
            ui_events_refresh_if_open();
        }
    } else if (strcmp(cmd_name, "get_events") == 0) {
        ret = response != NULL ? app_control_get_events_json(response, response_size) : ESP_OK;
        cJSON_Delete(root);
        return ret;
    } else if (strcmp(cmd_name, "set_wifi") == 0) {
        ret = app_control_set_wifi_json(json);
    } else if (strcmp(cmd_name, "set_volume") == 0) {
        ret = app_control_set_volume_json(json);
    } else if (strcmp(cmd_name, "set_smoke_threshold") == 0) {
        ret = app_control_set_smoke_json(json);
    } else if (strcmp(cmd_name, "set_security") == 0) {
        ret = app_control_set_security_json(json);
    } else if (strcmp(cmd_name, "unlock") == 0) {
        ret = app_control_unlock_json(json);
    } else if (strcmp(cmd_name, "open_menu") == 0) {
        ret = app_control_require_unlocked("open_menu");
        if (ret == ESP_OK) {
            ret = ui_menu_open_remote();
        }
    } else if (strcmp(cmd_name, "open_weather") == 0) {
        ret = app_control_require_unlocked("open_weather");
        if (ret == ESP_OK) {
            ret = ui_weather_open_remote();
        }
    } else if (strcmp(cmd_name, "open_smoke") == 0) {
        ret = app_control_require_unlocked("open_smoke");
        if (ret == ESP_OK) {
            ret = ui_smoke_open_remote();
        }
    } else if (strcmp(cmd_name, "open_events") == 0) {
        ret = app_control_require_unlocked("open_events");
        if (ret == ESP_OK) {
            ret = ui_events_open_remote();
        }
    } else if (strcmp(cmd_name, "go_home") == 0 || strcmp(cmd_name, "open_home") == 0) {
        ret = app_control_require_unlocked("go_home");
        if (ret == ESP_OK) {
            ret = ui_home_open_remote();
        }
    } else if (strcmp(cmd_name, "get_status") == 0) {
        ret = response != NULL ? app_control_get_status_json(response, response_size) : ESP_OK;
        cJSON_Delete(root);
        return ret;
    } else if (strcmp(cmd_name, "get_weather") == 0 || strcmp(cmd_name, "fetch_weather") == 0) {
        ret = response != NULL ? app_control_get_weather_json(response, response_size) : app_weather_fetch_now();
        cJSON_Delete(root);
        return ret;
    } else {
        ret = ESP_ERR_NOT_SUPPORTED;
    }

    cJSON_Delete(root);

    if (response != NULL && response_size > 0) {
        snprintf(response,
                 response_size,
                 "{\"ok\":%s,\"cmd\":\"%s\"}",
                 ret == ESP_OK ? "true" : "false",
                 cmd_name);
    }

    return ret;
}

static esp_err_t app_control_options_handler(httpd_req_t *req)
{
    app_control_set_cors(req);
    httpd_resp_sendstr(req, "");
    return ESP_OK;
}

static esp_err_t app_control_status_handler(httpd_req_t *req)
{
    char response[APP_CONTROL_STATUS_JSON_MAX_LEN];
    esp_err_t ret = app_control_get_status_json(response, sizeof(response));

    if (ret != ESP_OK) {
        app_control_send_json_error(req, "500 Internal Server Error", esp_err_to_name(ret));
        return ESP_OK;
    }

    app_control_set_cors(req);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, response);
    return ESP_OK;
}

static esp_err_t app_control_time_handler(httpd_req_t *req)
{
    char body[APP_CONTROL_COMMAND_JSON_MAX_LEN];
    esp_err_t ret = app_control_read_body(req, body, sizeof(body));

    if (ret == ESP_OK) {
        ret = app_control_set_time_json(body);
    }

    if (ret != ESP_OK) {
        app_control_send_json_error(req, "400 Bad Request", esp_err_to_name(ret));
        return ESP_OK;
    }

    app_control_set_cors(req);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"ok\":true}");
    return ESP_OK;
}

static esp_err_t app_control_alarm_handler(httpd_req_t *req)
{
    char body[APP_CONTROL_COMMAND_JSON_MAX_LEN];
    esp_err_t ret = app_control_read_body(req, body, sizeof(body));

    if (ret == ESP_OK) {
        ret = app_control_set_alarm_json(body);
    }

    if (ret != ESP_OK) {
        app_control_send_json_error(req, "400 Bad Request", esp_err_to_name(ret));
        return ESP_OK;
    }

    app_control_set_cors(req);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"ok\":true}");
    return ESP_OK;
}

static esp_err_t app_control_security_handler(httpd_req_t *req)
{
    char response[APP_SECURITY_JSON_MAX_LEN];
    esp_err_t ret = ESP_OK;

    if (req->method == HTTP_POST) {
        char body[APP_CONTROL_COMMAND_JSON_MAX_LEN];
        ret = app_control_read_body(req, body, sizeof(body));
        if (ret == ESP_OK) {
            ret = app_control_set_security_json(body);
        }
    }

    if (ret == ESP_OK) {
        ret = app_security_get_json(response, sizeof(response));
    }

    if (ret != ESP_OK) {
        app_control_send_json_error(req, "400 Bad Request", esp_err_to_name(ret));
        return ESP_OK;
    }

    app_control_set_cors(req);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, response);
    return ESP_OK;
}
static esp_err_t app_control_smoke_handler(httpd_req_t *req)
{
    char response[APP_SMOKE_JSON_MAX_LEN];
    esp_err_t ret = ESP_OK;

    if (req->method == HTTP_POST) {
        char body[APP_CONTROL_COMMAND_JSON_MAX_LEN];
        ret = app_control_read_body(req, body, sizeof(body));
        if (ret == ESP_OK) {
            ret = app_control_set_smoke_json(body);
        }
    }

    if (ret == ESP_OK) {
        ret = app_smoke_get_json(response, sizeof(response));
    }

    if (ret != ESP_OK) {
        app_control_send_json_error(req, "400 Bad Request", esp_err_to_name(ret));
        return ESP_OK;
    }

    app_control_set_cors(req);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, response);
    return ESP_OK;
}
static esp_err_t app_control_wifi_handler(httpd_req_t *req)
{
    char body[APP_CONTROL_COMMAND_JSON_MAX_LEN];
    esp_err_t ret = app_control_read_body(req, body, sizeof(body));

    if (ret == ESP_OK) {
        ret = app_control_set_wifi_json(body);
    }

    if (ret != ESP_OK) {
        app_control_send_json_error(req, "400 Bad Request", esp_err_to_name(ret));
        return ESP_OK;
    }

    app_control_set_cors(req);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"ok\":true}");
    return ESP_OK;
}

static esp_err_t app_control_weather_handler(httpd_req_t *req)
{
    char response[APP_WEATHER_JSON_MAX_LEN];
    esp_err_t ret = app_control_get_weather_json(response, sizeof(response));

    if (ret != ESP_OK) {
        app_control_send_json_error(req, "500 Internal Server Error", esp_err_to_name(ret));
        return ESP_OK;
    }

    app_control_set_cors(req);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, response);
    return ESP_OK;
}

static esp_err_t app_control_events_handler(httpd_req_t *req)
{
    char response[APP_CONTROL_EVENTS_JSON_MAX_LEN];
    esp_err_t ret = ESP_OK;

    if (req->method == HTTP_POST) {
        char body[APP_CONTROL_COMMAND_JSON_MAX_LEN];
        ret = app_control_read_body(req, body, sizeof(body));
        if (ret == ESP_OK) {
            cJSON *root = cJSON_Parse(body);
            const char *cmd = NULL;
            if (root != NULL) {
                cmd = json_get_string(root, "cmd");
                if (cmd != NULL && strcmp(cmd, "clear_events") == 0) {
                    ret = app_control_require_unlocked("clear_events");
                    if (ret == ESP_OK) {
                        ui_events_clear();
                        ui_clock_update();
                    }
                } else {
                    ret = app_control_set_event_json(body);
                }
                cJSON_Delete(root);
            } else {
                ret = ESP_ERR_INVALID_ARG;
            }
        }
    }

    if (ret == ESP_OK) {
        ret = app_control_get_events_json(response, sizeof(response));
    }

    if (ret != ESP_OK) {
        app_control_send_json_error(req, "400 Bad Request", esp_err_to_name(ret));
        return ESP_OK;
    }

    app_control_set_cors(req);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, response);
    return ESP_OK;
}

static esp_err_t app_control_command_handler(httpd_req_t *req)
{
    char body[APP_CONTROL_COMMAND_JSON_MAX_LEN];
    char response[APP_CONTROL_STATUS_JSON_MAX_LEN];
    esp_err_t ret = app_control_read_body(req, body, sizeof(body));

    if (ret == ESP_OK) {
        ret = app_control_handle_command_json(body, response, sizeof(response));
    }

    if (ret != ESP_OK) {
        app_control_send_json_error(req, "400 Bad Request", esp_err_to_name(ret));
        return ESP_OK;
    }

    app_control_set_cors(req);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, response);
    return ESP_OK;
}

esp_err_t app_control_http_start(void)
{
    if (s_httpd != NULL) {
        return ESP_OK;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.uri_match_fn = httpd_uri_match_wildcard;

    ESP_RETURN_ON_ERROR(httpd_start(&s_httpd, &config), TAG, "start http server failed");

    const httpd_uri_t status_uri = {
        .uri = "/api/status",
        .method = HTTP_GET,
        .handler = app_control_status_handler,
    };
    const httpd_uri_t time_uri = {
        .uri = "/api/time",
        .method = HTTP_POST,
        .handler = app_control_time_handler,
    };
    const httpd_uri_t alarm_uri = {
        .uri = "/api/alarm",
        .method = HTTP_POST,
        .handler = app_control_alarm_handler,
    };
    const httpd_uri_t security_get_uri = {
        .uri = "/api/security",
        .method = HTTP_GET,
        .handler = app_control_security_handler,
    };
    const httpd_uri_t security_post_uri = {
        .uri = "/api/security",
        .method = HTTP_POST,
        .handler = app_control_security_handler,
    };    const httpd_uri_t smoke_get_uri = {
        .uri = "/api/smoke",
        .method = HTTP_GET,
        .handler = app_control_smoke_handler,
    };
    const httpd_uri_t smoke_post_uri = {
        .uri = "/api/smoke",
        .method = HTTP_POST,
        .handler = app_control_smoke_handler,
    };    const httpd_uri_t wifi_uri = {
        .uri = "/api/wifi",
        .method = HTTP_POST,
        .handler = app_control_wifi_handler,
    };
    const httpd_uri_t weather_uri = {
        .uri = "/api/weather",
        .method = HTTP_GET,
        .handler = app_control_weather_handler,
    };
    const httpd_uri_t events_get_uri = {
        .uri = "/api/events",
        .method = HTTP_GET,
        .handler = app_control_events_handler,
    };
    const httpd_uri_t events_post_uri = {
        .uri = "/api/events",
        .method = HTTP_POST,
        .handler = app_control_events_handler,
    };    const httpd_uri_t command_uri = {
        .uri = "/api/command",
        .method = HTTP_POST,
        .handler = app_control_command_handler,
    };
    const httpd_uri_t options_uri = {
        .uri = "/api/*",
        .method = HTTP_OPTIONS,
        .handler = app_control_options_handler,
    };

    ESP_RETURN_ON_ERROR(httpd_register_uri_handler(s_httpd, &status_uri), TAG, "register status uri failed");
    ESP_RETURN_ON_ERROR(httpd_register_uri_handler(s_httpd, &time_uri), TAG, "register time uri failed");
    ESP_RETURN_ON_ERROR(httpd_register_uri_handler(s_httpd, &alarm_uri), TAG, "register alarm uri failed");
    ESP_RETURN_ON_ERROR(httpd_register_uri_handler(s_httpd, &wifi_uri), TAG, "register wifi uri failed");
    ESP_RETURN_ON_ERROR(httpd_register_uri_handler(s_httpd, &weather_uri), TAG, "register weather uri failed");
    ESP_RETURN_ON_ERROR(httpd_register_uri_handler(s_httpd, &events_get_uri), TAG, "register events get uri failed");
    ESP_RETURN_ON_ERROR(httpd_register_uri_handler(s_httpd, &events_post_uri), TAG, "register events post uri failed");
    ESP_RETURN_ON_ERROR(httpd_register_uri_handler(s_httpd, &smoke_get_uri), TAG, "register smoke get uri failed");
    ESP_RETURN_ON_ERROR(httpd_register_uri_handler(s_httpd, &smoke_post_uri), TAG, "register smoke post uri failed");
    ESP_RETURN_ON_ERROR(httpd_register_uri_handler(s_httpd, &security_get_uri), TAG, "register security get uri failed");
    ESP_RETURN_ON_ERROR(httpd_register_uri_handler(s_httpd, &security_post_uri), TAG, "register security post uri failed");
    ESP_RETURN_ON_ERROR(httpd_register_uri_handler(s_httpd, &command_uri), TAG, "register command uri failed");
    ESP_RETURN_ON_ERROR(httpd_register_uri_handler(s_httpd, &options_uri), TAG, "register options uri failed");

    ESP_LOGI(TAG, "HTTP API started");
    return ESP_OK;
}
