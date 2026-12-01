#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DFPLAYER_BUSY_GPIO      GPIO_NUM_38
#define DFPLAYER_UART_TX_GPIO   GPIO_NUM_40
#define DFPLAYER_UART_RX_GPIO   GPIO_NUM_39

esp_err_t dfplayer_init(void);
esp_err_t dfplayer_set_volume(uint8_t volume); /* 0..30 */
uint8_t dfplayer_get_volume(void);
esp_err_t dfplayer_play_track(uint16_t track);
esp_err_t dfplayer_pause(void);
esp_err_t dfplayer_stop(void);
bool dfplayer_is_busy(void);

#ifdef __cplusplus
}
#endif
