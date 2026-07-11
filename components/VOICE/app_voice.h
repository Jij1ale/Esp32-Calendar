#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define APP_VOICE_LAST_TEXT_LEN 48
#define APP_VOICE_JSON_MAX_LEN 256

typedef struct {
    bool initialized;
    bool running;
    bool listening;
    uint32_t wake_count;
    uint32_t cmd_count;
    uint32_t audio_level;
    uint32_t max_audio_peak;
    uint32_t vad_speech_frames;
    uint32_t afe_output_peak;
    int afe_volume_db;
    int last_cmd_id;
    char last_text[APP_VOICE_LAST_TEXT_LEN];
} app_voice_status_t;

esp_err_t app_voice_start(void);
esp_err_t app_voice_stop(void);
esp_err_t app_voice_begin_listening(void);
void app_voice_get_status(app_voice_status_t *status);
esp_err_t app_voice_get_json(char *buffer, size_t buffer_size);

#ifdef __cplusplus
}
#endif
