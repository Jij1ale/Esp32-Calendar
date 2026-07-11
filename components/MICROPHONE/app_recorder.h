#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define APP_RECORDER_MAX_ITEMS 32
#define APP_RECORDER_NAME_LEN 24

typedef struct {
    uint16_t id;
    char name[APP_RECORDER_NAME_LEN];
    uint32_t duration_ms;
} app_recorder_item_t;

esp_err_t app_recorder_init(void);
esp_err_t app_recorder_list(app_recorder_item_t *items, size_t max_items, size_t *count);
esp_err_t app_recorder_start(void);
esp_err_t app_recorder_stop(void);
bool app_recorder_is_recording(void);
uint32_t app_recorder_elapsed_ms(void);
esp_err_t app_recorder_delete(uint16_t id);
esp_err_t app_recorder_play(uint16_t id);
esp_err_t app_recorder_get_live_level(uint32_t *level, int32_t *peak);

#ifdef __cplusplus
}
#endif
