#pragma once

#include <stdint.h>
#include <stdbool.h>

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    UI_WEATHER_SUNNY = 0,
    UI_WEATHER_CLOUDY,
    UI_WEATHER_OVERCAST,
    UI_WEATHER_RAIN,
    UI_WEATHER_SNOW,
} ui_weather_t;

typedef struct {
    bool wifi_connected;
    uint8_t wifi_strength;

    bool bluetooth_connected;

    char weekday[16];

    ui_weather_t weather;
    char weather_text[16];

    char solar_term[16];

    char date_text[24];
    char lunar_date_text[24];

    bool alarm_enabled;
    uint8_t alarm_hour;
    uint8_t alarm_minute;

    uint16_t unread_count;
    uint16_t smoke_value;

    bool unlocked;

    int8_t temperature;
    uint8_t humidity;

    bool use_24h;

    uint8_t hour;
    uint8_t minute;
    uint8_t second;

    bool sync_from_system_time;
} ui_clock_data_t;

void ui_clock_create(lv_obj_t *parent);
void ui_clock_set_data(const ui_clock_data_t *data);
void ui_clock_set_data_silent(const ui_clock_data_t *data);
void ui_clock_get_data(ui_clock_data_t *data);
void ui_clock_set_time(uint8_t hour, uint8_t minute, uint8_t second);
void ui_clock_update(void);
bool ui_clock_is_active(void);
/** Stop clock timer / mark inactive before switching to another page (LVGL thread). */
void ui_clock_leave_for_page(void);

#ifdef __cplusplus
}
#endif