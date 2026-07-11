#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Leave empty until a real endpoint is configured. */
#ifndef APP_ASSISTANT_API_URL
#define APP_ASSISTANT_API_URL ""
#endif

#ifndef APP_ASSISTANT_API_KEY
#define APP_ASSISTANT_API_KEY ""
#endif

#define APP_ASSISTANT_RESPONSE_MAX_LEN 2048
#define APP_ASSISTANT_MESSAGE_MAX_LEN 96
#define APP_ASSISTANT_ACTIONS_MAX 8
#define APP_ASSISTANT_EVENT_CONTENT_MAX 128

typedef enum {
    APP_ASSISTANT_ACTION_NONE = 0,
    APP_ASSISTANT_ACTION_SET_ALARM,
    APP_ASSISTANT_ACTION_SET_EVENT,
} app_assistant_action_type_t;

typedef struct {
    app_assistant_action_type_t type;
    uint8_t hour;
    uint8_t minute;
    bool enabled;
    bool enabled_valid;
    uint16_t year;
    uint8_t month;
    uint8_t day;
    char content[APP_ASSISTANT_EVENT_CONTENT_MAX];
} app_assistant_action_t;

typedef struct {
    bool ok;
    char message[APP_ASSISTANT_MESSAGE_MAX_LEN];
    app_assistant_action_t actions[APP_ASSISTANT_ACTIONS_MAX];
    size_t action_count;
} app_assistant_result_t;

bool app_assistant_is_configured(void);

/**
 * POST utterance to APP_ASSISTANT_API_URL and fill result.
 * Returns ESP_ERR_INVALID_STATE when URL is not configured.
 */
esp_err_t app_assistant_request(const char *utterance, app_assistant_result_t *result);

/**
 * Parse a response body into result (for tests / offline use).
 */
esp_err_t app_assistant_parse_response(const char *json, app_assistant_result_t *result);

#ifdef __cplusplus
}
#endif
