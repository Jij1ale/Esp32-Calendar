#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define APP_CONTROL_STATUS_JSON_MAX_LEN 2048
#define APP_CONTROL_COMMAND_JSON_MAX_LEN 512
#define APP_CONTROL_EVENTS_JSON_MAX_LEN 2048

esp_err_t app_control_http_start(void);
esp_err_t app_control_get_status_json(char *buffer, size_t buffer_size);
esp_err_t app_control_set_time_json(const char *json);
esp_err_t app_control_set_alarm_json(const char *json);
esp_err_t app_control_set_event_json(const char *json);
esp_err_t app_control_get_events_json(char *buffer, size_t buffer_size);
esp_err_t app_control_handle_command_json(const char *json, char *response, size_t response_size);

#ifdef __cplusplus
}
#endif
