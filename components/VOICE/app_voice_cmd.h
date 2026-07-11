#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    APP_VOICE_CMD_ALARM_730 = 1,
    APP_VOICE_CMD_ALARM_800 = 2,
    APP_VOICE_CMD_ALARM_OFF = 3,
    APP_VOICE_CMD_ALARM_ON = 4,
    APP_VOICE_CMD_ALARM_830 = 7,
} app_voice_cmd_id_t;

typedef struct {
    app_voice_cmd_id_t id;
    const char *text;
    const char *pinyin;
} app_voice_cmd_entry_t;

size_t app_voice_cmd_table(const app_voice_cmd_entry_t **out);
esp_err_t app_voice_cmd_dispatch(app_voice_cmd_id_t id);

#ifdef __cplusplus
}
#endif
