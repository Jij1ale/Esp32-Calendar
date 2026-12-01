#pragma once

#include "esp_err.h"
#include "lvgl.h"

void ui_menu_create(void);
void ui_lock_create(void);
void ui_navigate_to_clock(void);

/** Open pages from BLE/HTTP. Require unlocked security state. */
esp_err_t ui_menu_open_remote(void);
esp_err_t ui_weather_open_remote(void);
esp_err_t ui_smoke_open_remote(void);
esp_err_t ui_events_open_remote(void);
esp_err_t ui_home_open_remote(void);

/** Refresh events list UI if that page is currently open. */
void ui_events_refresh_if_open(void);