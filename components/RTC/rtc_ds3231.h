#pragma once

#include <stdbool.h>
#include <time.h>

#include "driver/gpio.h"
#include "driver/i2c.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define RTC_DS3231_I2C_PORT     I2C_NUM_1
#define RTC_DS3231_SDA_GPIO     GPIO_NUM_12
#define RTC_DS3231_SCL_GPIO     GPIO_NUM_11
#define RTC_DS3231_INT_GPIO     GPIO_NUM_13

esp_err_t rtc_ds3231_init(void);
esp_err_t rtc_ds3231_get_time(struct tm *timeinfo);
esp_err_t rtc_ds3231_set_time(const struct tm *timeinfo);
esp_err_t rtc_ds3231_sync_system_time(void);
bool rtc_ds3231_int_asserted(void);

#ifdef __cplusplus
}
#endif
