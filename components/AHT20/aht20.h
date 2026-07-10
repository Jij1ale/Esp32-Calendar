#pragma once

#include <stdbool.h>

#include "driver/gpio.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AHT20_SCL_GPIO      GPIO_NUM_1
#define AHT20_SDA_GPIO      GPIO_NUM_2

typedef struct {
    float temperature_c;
    float humidity_percent;
} aht20_data_t;

esp_err_t aht20_init(void);
esp_err_t aht20_read(aht20_data_t *data);
bool aht20_is_initialized(void);

#ifdef __cplusplus
}
#endif
