#include "app_assistant.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"

static const char *TAG = "ASSISTANT";

#define APP_ASSISTANT_HTTP_TIMEOUT_MS 15000

bool app_assistant_is_configured(void)
{
    return APP_ASSISTANT_API_URL[0] != '\0';
}

static void app_assistant_result_clear(app_assistant_result_t *result)
{
    if (result == NULL) {
        return;
    }
    memset(result, 0, sizeof(*result));
    result->ok = false;
}

static void app_assistant_fill_today(uint16_t *year, uint8_t *month, uint8_t *day)
{
    time_t now = time(NULL);
    struct tm tmv = {0};

    if (now > 0) {
        localtime_r(&now, &tmv);
    }
    if (tmv.tm_year + 1900 < 2024) {
        *year = 2026;
        *month = 1;
        *day = 1;
        return;
    }
    *year = (uint16_t)(tmv.tm_year + 1900);
    *month = (uint8_t)(tmv.tm_mon + 1);
    *day = (uint8_t)tmv.tm_mday;
}

esp_err_t app_assistant_parse_response(const char *json, app_assistant_result_t *result)
{
    cJSON *root;
    cJSON *actions;
    cJSON *msg;
    cJSON *ok_item;

    if (json == NULL || result == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    app_assistant_result_clear(result);

    root = cJSON_Parse(json);
    if (root == NULL) {
        snprintf(result->message, sizeof(result->message), "JSON parse error");
        return ESP_ERR_INVALID_RESPONSE;
    }

    ok_item = cJSON_GetObjectItem(root, "ok");
    result->ok = cJSON_IsTrue(ok_item) || ok_item == NULL;

    msg = cJSON_GetObjectItem(root, "message");
    if (cJSON_IsString(msg) && msg->valuestring != NULL) {
        snprintf(result->message, sizeof(result->message), "%s", msg->valuestring);
    } else {
        result->message[0] = '\0';
    }

    actions = cJSON_GetObjectItem(root, "actions");
    if (cJSON_IsArray(actions)) {
        const int n = cJSON_GetArraySize(actions);
        for (int i = 0; i < n && result->action_count < APP_ASSISTANT_ACTIONS_MAX; i++) {
            cJSON *item = cJSON_GetArrayItem(actions, i);
            cJSON *type;
            app_assistant_action_t *act;

            if (!cJSON_IsObject(item)) {
                continue;
            }

            type = cJSON_GetObjectItem(item, "type");
            if (!cJSON_IsString(type) || type->valuestring == NULL) {
                continue;
            }

            act = &result->actions[result->action_count];
            memset(act, 0, sizeof(*act));
            act->enabled = true;
            act->enabled_valid = false;

            if (strcmp(type->valuestring, "set_alarm") == 0) {
                cJSON *hour = cJSON_GetObjectItem(item, "hour");
                cJSON *minute = cJSON_GetObjectItem(item, "minute");
                cJSON *enabled = cJSON_GetObjectItem(item, "enabled");

                act->type = APP_ASSISTANT_ACTION_SET_ALARM;
                act->hour = (uint8_t)(cJSON_IsNumber(hour) ? hour->valueint : 0);
                act->minute = (uint8_t)(cJSON_IsNumber(minute) ? minute->valueint : 0);
                if (act->hour > 23) {
                    act->hour = 23;
                }
                if (act->minute > 59) {
                    act->minute = 59;
                }
                if (cJSON_IsBool(enabled)) {
                    act->enabled = cJSON_IsTrue(enabled);
                    act->enabled_valid = true;
                } else {
                    act->enabled = true;
                    act->enabled_valid = true;
                }
                result->action_count++;
            } else if (strcmp(type->valuestring, "set_event") == 0) {
                cJSON *year = cJSON_GetObjectItem(item, "year");
                cJSON *month = cJSON_GetObjectItem(item, "month");
                cJSON *day = cJSON_GetObjectItem(item, "day");
                cJSON *hour = cJSON_GetObjectItem(item, "hour");
                cJSON *minute = cJSON_GetObjectItem(item, "minute");
                cJSON *content = cJSON_GetObjectItem(item, "content");

                act->type = APP_ASSISTANT_ACTION_SET_EVENT;
                app_assistant_fill_today(&act->year, &act->month, &act->day);
                if (cJSON_IsNumber(year)) {
                    act->year = (uint16_t)year->valueint;
                }
                if (cJSON_IsNumber(month)) {
                    act->month = (uint8_t)month->valueint;
                }
                if (cJSON_IsNumber(day)) {
                    act->day = (uint8_t)day->valueint;
                }
                act->hour = (uint8_t)(cJSON_IsNumber(hour) ? hour->valueint : 0);
                act->minute = (uint8_t)(cJSON_IsNumber(minute) ? minute->valueint : 0);
                if (cJSON_IsString(content) && content->valuestring != NULL) {
                    snprintf(act->content, sizeof(act->content), "%s", content->valuestring);
                } else {
                    act->content[0] = '\0';
                }
                if (act->content[0] == '\0') {
                    continue;
                }
                result->action_count++;
            }
        }
    }

    cJSON_Delete(root);
    return ESP_OK;
}

esp_err_t app_assistant_request(const char *utterance, app_assistant_result_t *result)
{
    char response[APP_ASSISTANT_RESPONSE_MAX_LEN];
    char body[256];
    int used = 0;
    esp_err_t ret;

    if (result == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    app_assistant_result_clear(result);

    if (!app_assistant_is_configured()) {
        snprintf(result->message, sizeof(result->message),
                 "\xE5\xB0\x9A\xE6\x9C\xAA\xE9\x85\x8D\xE7\xBD\xAE"" API"); /* 尚未配置 API */
        return ESP_ERR_INVALID_STATE;
    }

    snprintf(body,
             sizeof(body),
             "{\"utterance\":\"%s\"}",
             utterance != NULL ? utterance : "");

    esp_http_client_config_t config = {
        .url = APP_ASSISTANT_API_URL,
        .timeout_ms = APP_ASSISTANT_HTTP_TIMEOUT_MS,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .method = HTTP_METHOD_POST,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        snprintf(result->message, sizeof(result->message), "HTTP init failed");
        return ESP_FAIL;
    }

    esp_http_client_set_header(client, "Content-Type", "application/json");
    if (APP_ASSISTANT_API_KEY[0] != '\0') {
        esp_http_client_set_header(client, "Authorization", APP_ASSISTANT_API_KEY);
    }

    ret = esp_http_client_open(client, (int)strlen(body));
    if (ret != ESP_OK) {
        esp_http_client_cleanup(client);
        snprintf(result->message, sizeof(result->message), "HTTP open failed");
        return ret;
    }

    if (esp_http_client_write(client, body, (int)strlen(body)) < 0) {
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        snprintf(result->message, sizeof(result->message), "HTTP write failed");
        return ESP_FAIL;
    }

    (void)esp_http_client_fetch_headers(client);
    while (used < (int)sizeof(response) - 1) {
        int read_len = esp_http_client_read(client, response + used, sizeof(response) - 1 - used);
        if (read_len < 0) {
            esp_http_client_close(client);
            esp_http_client_cleanup(client);
            snprintf(result->message, sizeof(result->message), "HTTP read failed");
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

    if (status < 200 || status >= 300) {
        ESP_LOGW(TAG, "assistant http status=%d", status);
        snprintf(result->message, sizeof(result->message), "HTTP %d", status);
        return ESP_FAIL;
    }

    ret = app_assistant_parse_response(response, result);
    if (ret != ESP_OK) {
        return ret;
    }
    if (result->message[0] == '\0') {
        snprintf(result->message, sizeof(result->message), "OK");
    }
    return ESP_OK;
}
