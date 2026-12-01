#pragma once

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define APP_BLE_DEVICE_NAME "ESP32S3-Hardware"

esp_err_t app_bluetooth_init_ble(void);
bool app_bluetooth_is_connected(void);
esp_err_t app_bluetooth_send_voice_packet(const uint8_t *data, size_t length);

#ifdef __cplusplus
}
#endif
