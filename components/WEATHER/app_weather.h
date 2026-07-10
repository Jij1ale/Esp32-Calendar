#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define APP_WEATHER_JSON_MAX_LEN 512
#define APP_WEATHER_DAYS 3

typedef struct {
    bool valid;
    int8_t temperature_min_c;
    int8_t temperature_max_c;
    int weather_code;
    char text[16];
    char date[16];
} app_weather_day_t;

typedef struct {
    bool valid;
    int8_t temperature_c;
    uint8_t humidity_percent;
    int weather_code;
    bool is_day;
    char text[16];
    char updated_at[32];
    app_weather_day_t days[APP_WEATHER_DAYS];
} app_weather_data_t;

esp_err_t app_weather_start(void);
esp_err_t app_weather_fetch_now(void);
esp_err_t app_weather_set_location(double latitude, double longitude);
void app_weather_get_location(double *latitude, double *longitude);
void app_weather_get(app_weather_data_t *data);
esp_err_t app_weather_get_json(char *buffer, size_t buffer_size);

#ifdef __cplusplus
}
#endif
