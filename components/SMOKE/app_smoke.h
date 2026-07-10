#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define APP_SMOKE_AO_GPIO GPIO_NUM_10
#define APP_SMOKE_ADC_CHANNEL ADC_CHANNEL_9
#define APP_SMOKE_JSON_MAX_LEN 256

typedef struct {
    bool initialized;
    bool alarm_active;
    uint16_t raw;
    uint16_t filtered;
    uint16_t threshold;
    uint32_t alarm_count;
} app_smoke_status_t;

esp_err_t app_smoke_start(void);
void app_smoke_get_status(app_smoke_status_t *status);
esp_err_t app_smoke_set_threshold(uint16_t threshold);
esp_err_t app_smoke_get_json(char *buffer, size_t buffer_size);

#ifdef __cplusplus
}
#endif