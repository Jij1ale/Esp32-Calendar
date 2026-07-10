#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"

#ifdef __cplusplus
extern "C" {
#endif

#define APP_MIC_SCK_GPIO GPIO_NUM_14
#define APP_MIC_SD_GPIO GPIO_NUM_47
#define APP_MIC_LR_GPIO GPIO_NUM_21

#define APP_MIC_SAMPLE_RATE_HZ 16000
#define APP_MIC_JSON_MAX_LEN 256
#define APP_MIC_RECORD_MAX_SECONDS 3

typedef struct {
    bool initialized;
    bool running;
    uint32_t sample_rate_hz;
    int32_t peak;
    uint32_t level;
    uint32_t frame_count;
    uint32_t read_errors;
} app_microphone_status_t;

esp_err_t app_microphone_init(void);
esp_err_t app_microphone_start(void);
esp_err_t app_microphone_stop(void);
esp_err_t app_microphone_read(int32_t *samples,
                              size_t sample_count,
                              size_t *samples_read,
                              TickType_t timeout_ticks);
void app_microphone_get_status(app_microphone_status_t *status);
esp_err_t app_microphone_get_json(char *buffer, size_t buffer_size);
esp_err_t app_microphone_record_start(void);
esp_err_t app_microphone_record_stop(size_t *samples_recorded, int32_t *peak);
bool app_microphone_is_recording(void);
uint32_t app_microphone_record_ms(void);

#ifdef __cplusplus
}
#endif
