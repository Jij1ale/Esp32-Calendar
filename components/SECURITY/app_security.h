#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define APP_SECURITY_HALL_GPIO GPIO_NUM_48
#define APP_SECURITY_JSON_MAX_LEN 256

typedef struct {
    bool initialized;
    bool armed;
    bool breach_active;
    int secure_level;
    int current_level;
    uint32_t breach_count;
} app_security_status_t;

esp_err_t app_security_start(void);
void app_security_get_status(app_security_status_t *status);
esp_err_t app_security_set_armed(bool armed);
esp_err_t app_security_calibrate_secure_level(void);
esp_err_t app_security_get_json(char *buffer, size_t buffer_size);

#ifdef __cplusplus
}
#endif