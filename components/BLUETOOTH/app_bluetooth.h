#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define APP_BLE_DEVICE_NAME "ESP32S3-Hardware"

esp_err_t app_bluetooth_init_ble(void);

#ifdef __cplusplus
}
#endif
