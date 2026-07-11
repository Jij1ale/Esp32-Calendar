#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 实测有效接法: BCLK=21 WS=14 DIN=47 (SCK/WS 与最初定义对调) */
#define APP_MIC_SCK_GPIO GPIO_NUM_21
#define APP_MIC_LR_GPIO GPIO_NUM_14   /* 接麦克风 WS，LR 选择脚在模块上接 GND/VDD */
#define APP_MIC_SD_GPIO GPIO_NUM_47

#define APP_MIC_SAMPLE_RATE_HZ 16000
#define APP_MIC_JSON_MAX_LEN 256

/* ICS-43434 LR 接 GND=左声道，接 VDD=右声道 */
#define APP_MIC_I2S_SLOT_MASK I2S_STD_SLOT_LEFT
typedef struct {
    bool initialized;
    bool running;
    uint32_t sample_rate_hz;
    int32_t peak;
    uint32_t level;
    int32_t last_raw;
    uint8_t slot_mode;
    uint8_t bclk_gpio;
    uint8_t ws_gpio;
    uint8_t din_gpio;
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
esp_err_t app_microphone_read_raw(int32_t *samples,
                                  size_t sample_count,
                                  size_t *samples_read,
                                  TickType_t timeout_ticks);
void app_microphone_get_status(app_microphone_status_t *status);
esp_err_t app_microphone_get_json(char *buffer, size_t buffer_size);
void app_microphone_pause_monitor(bool pause);
esp_err_t app_microphone_rescan_pins(void);

#ifdef __cplusplus
}
#endif
