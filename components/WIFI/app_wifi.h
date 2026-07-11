#pragma once

#include <stdbool.h>
#include "esp_err.h"
#include "esp_wifi_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* SoftAP kept for optional provisioning; default init is STA-only. */
#define APP_WIFI_ENABLE_SOFTAP 0
#define APP_WIFI_AP_SSID       "ESP32S3-Hardware"
#define APP_WIFI_AP_PASSWORD   "12345678"
#define APP_WIFI_AP_CHANNEL    6
#define APP_WIFI_AP_MAX_CONN   4
#define APP_WIFI_SCAN_MAX_AP   20

typedef struct {
    char ssid[33];
    int8_t rssi;
    wifi_auth_mode_t authmode;
} app_wifi_ap_record_t;

esp_err_t app_wifi_init(void);
esp_err_t app_wifi_connect_sta(const char *ssid, const char *password);
esp_err_t app_wifi_scan(app_wifi_ap_record_t *records, uint16_t max_records, uint16_t *count);
bool app_wifi_is_sta_connected(void);

#ifdef __cplusplus
}
#endif
