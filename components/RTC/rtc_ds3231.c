#include "rtc_ds3231.h"

#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

#include "driver/gpio.h"
#include "driver/i2c.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define DS3231_ADDR             0x68
#define DS3231_REG_SECONDS      0x00
#define DS3231_REG_STATUS       0x0F
#define DS3231_STATUS_OSF       BIT(7)
#define DS3231_I2C_FREQ_HZ      100000
#define DS3231_I2C_TIMEOUT_MS   100
#define DS3231_MIN_VALID_YEAR   2024

static const char *TAG = "RTC_DS3231";
static bool s_rtc_inited = false;

static int ds3231_build_month(const char *month)
{
    static const char *names[] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
    };

    for (int i = 0; i < 12; i++) {
        if (strncmp(month, names[i], 3) == 0) {
            return i;
        }
    }
    return 0;
}

static esp_err_t ds3231_set_build_time(void)
{
    char month[4] = {0};
    int day = 1;
    int year = DS3231_MIN_VALID_YEAR;
    int hour = 0;
    int minute = 0;
    int second = 0;
    struct tm build_time = {0};

    if (sscanf(__DATE__, "%3s %d %d", month, &day, &year) != 3 ||
        sscanf(__TIME__, "%d:%d:%d", &hour, &minute, &second) != 3) {
        return ESP_ERR_INVALID_RESPONSE;
    }

    build_time.tm_year = year - 1900;
    build_time.tm_mon = ds3231_build_month(month);
    build_time.tm_mday = day;
    build_time.tm_hour = hour;
    build_time.tm_min = minute;
    build_time.tm_sec = second;
    build_time.tm_isdst = -1;

    setenv("TZ", "CST-8", 1);
    tzset();
    if (mktime(&build_time) < 0) {
        return ESP_ERR_INVALID_RESPONSE;
    }

    ESP_LOGW(TAG,
             "RTC has no trusted time; initializing from firmware build: %04d-%02d-%02d %02d:%02d:%02d",
             year,
             build_time.tm_mon + 1,
             day,
             hour,
             minute,
             second);
    return rtc_ds3231_set_time(&build_time);
}

static uint8_t bcd_to_dec(uint8_t value)
{
    return ((value >> 4) * 10) + (value & 0x0F);
}

static uint8_t dec_to_bcd(uint8_t value)
{
    return ((value / 10) << 4) | (value % 10);
}

static esp_err_t ds3231_read_regs(uint8_t reg, uint8_t *data, size_t len)
{
    if (data == NULL || len == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    return i2c_master_write_read_device(RTC_DS3231_I2C_PORT,
                                        DS3231_ADDR,
                                        &reg,
                                        1,
                                        data,
                                        len,
                                        pdMS_TO_TICKS(DS3231_I2C_TIMEOUT_MS));
}

static esp_err_t ds3231_write_regs(uint8_t reg, const uint8_t *data, size_t len)
{
    uint8_t buf[8];

    if (data == NULL || len == 0 || len > (sizeof(buf) - 1)) {
        return ESP_ERR_INVALID_ARG;
    }

    buf[0] = reg;
    memcpy(&buf[1], data, len);

    return i2c_master_write_to_device(RTC_DS3231_I2C_PORT,
                                      DS3231_ADDR,
                                      buf,
                                      len + 1,
                                      pdMS_TO_TICKS(DS3231_I2C_TIMEOUT_MS));
}

static esp_err_t ds3231_read_u8(uint8_t reg, uint8_t *value)
{
    return ds3231_read_regs(reg, value, 1);
}

static esp_err_t ds3231_write_u8(uint8_t reg, uint8_t value)
{
    return ds3231_write_regs(reg, &value, 1);
}

esp_err_t rtc_ds3231_init(void)
{
    if (s_rtc_inited) {
        return ESP_OK;
    }

    i2c_config_t i2c_conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = RTC_DS3231_SDA_GPIO,
        .scl_io_num = RTC_DS3231_SCL_GPIO,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = DS3231_I2C_FREQ_HZ,
    };

    esp_err_t ret = i2c_param_config(RTC_DS3231_I2C_PORT, &i2c_conf);
    if (ret != ESP_OK) {
        return ret;
    }

    ret = i2c_driver_install(RTC_DS3231_I2C_PORT, i2c_conf.mode, 0, 0, 0);
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        return ret;
    }

    gpio_config_t int_conf = {
        .pin_bit_mask = 1ULL << RTC_DS3231_INT_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&int_conf), TAG, "config INT gpio failed");

    uint8_t status = 0;
    ESP_RETURN_ON_ERROR(ds3231_read_u8(DS3231_REG_STATUS, &status),
                        TAG,
                        "DS3231 not responding");

    s_rtc_inited = true;
    ESP_LOGI(TAG, "DS3231 initialized: SDA=%d SCL=%d INT=%d",
             RTC_DS3231_SDA_GPIO,
             RTC_DS3231_SCL_GPIO,
             RTC_DS3231_INT_GPIO);

    return ESP_OK;
}

esp_err_t rtc_ds3231_get_time(struct tm *timeinfo)
{
    uint8_t data[7];
    uint8_t status = 0;
    uint8_t hour_reg = 0;

    if (timeinfo == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    ESP_RETURN_ON_ERROR(rtc_ds3231_init(), TAG, "init failed");
    ESP_RETURN_ON_ERROR(ds3231_read_u8(DS3231_REG_STATUS, &status),
                        TAG,
                        "read status failed");

    if ((status & DS3231_STATUS_OSF) != 0) {
        ESP_LOGW(TAG, "DS3231 oscillator stop flag is set; time is not trusted");
        return ESP_ERR_INVALID_STATE;
    }

    ESP_RETURN_ON_ERROR(ds3231_read_regs(DS3231_REG_SECONDS, data, sizeof(data)),
                        TAG,
                        "read time failed");

    memset(timeinfo, 0, sizeof(*timeinfo));

    timeinfo->tm_sec = bcd_to_dec(data[0] & 0x7F);
    timeinfo->tm_min = bcd_to_dec(data[1] & 0x7F);

    hour_reg = data[2];
    if ((hour_reg & BIT(6)) != 0) {
        uint8_t hour = bcd_to_dec(hour_reg & 0x1F);
        bool pm = (hour_reg & BIT(5)) != 0;

        if (hour == 12) {
            hour = 0;
        }
        timeinfo->tm_hour = hour + (pm ? 12 : 0);
    } else {
        timeinfo->tm_hour = bcd_to_dec(hour_reg & 0x3F);
    }

    uint8_t day = bcd_to_dec(data[3] & 0x07);
    timeinfo->tm_wday = (day > 0) ? (day - 1) : 0;
    timeinfo->tm_mday = bcd_to_dec(data[4] & 0x3F);
    timeinfo->tm_mon = bcd_to_dec(data[5] & 0x1F) - 1;
    timeinfo->tm_year = bcd_to_dec(data[6]) + 100;
    timeinfo->tm_isdst = -1;

    if (timeinfo->tm_mon < 0 || timeinfo->tm_mon > 11 ||
        timeinfo->tm_mday < 1 || timeinfo->tm_mday > 31 ||
        timeinfo->tm_year + 1900 < DS3231_MIN_VALID_YEAR ||
        timeinfo->tm_year + 1900 > 2099 ||
        timeinfo->tm_hour > 23 || timeinfo->tm_min > 59 || timeinfo->tm_sec > 59) {
        return ESP_ERR_INVALID_RESPONSE;
    }

    return ESP_OK;
}

esp_err_t rtc_ds3231_set_time(const struct tm *timeinfo)
{
    uint8_t data[7];
    uint8_t status = 0;
    int year = 0;

    if (timeinfo == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    year = (timeinfo->tm_year + 1900) % 100;

    data[0] = dec_to_bcd((uint8_t)timeinfo->tm_sec);
    data[1] = dec_to_bcd((uint8_t)timeinfo->tm_min);
    data[2] = dec_to_bcd((uint8_t)timeinfo->tm_hour);
    data[3] = dec_to_bcd((uint8_t)(timeinfo->tm_wday + 1));
    data[4] = dec_to_bcd((uint8_t)timeinfo->tm_mday);
    data[5] = dec_to_bcd((uint8_t)(timeinfo->tm_mon + 1));
    data[6] = dec_to_bcd((uint8_t)year);

    ESP_RETURN_ON_ERROR(rtc_ds3231_init(), TAG, "init failed");
    ESP_RETURN_ON_ERROR(ds3231_write_regs(DS3231_REG_SECONDS, data, sizeof(data)),
                        TAG,
                        "write time failed");

    ESP_RETURN_ON_ERROR(ds3231_read_u8(DS3231_REG_STATUS, &status),
                        TAG,
                        "read status failed");
    status &= ~DS3231_STATUS_OSF;
    ESP_RETURN_ON_ERROR(ds3231_write_u8(DS3231_REG_STATUS, status),
                        TAG,
                        "clear OSF failed");

    return ESP_OK;
}

esp_err_t rtc_ds3231_sync_system_time(void)
{
    struct tm rtc_time;
    time_t epoch = 0;
    struct timeval now = {0};

    esp_err_t ret = rtc_ds3231_get_time(&rtc_time);
    if (ret == ESP_ERR_INVALID_STATE) {
        ESP_RETURN_ON_ERROR(ds3231_set_build_time(), TAG, "initialize rtc time failed");
        ESP_RETURN_ON_ERROR(rtc_ds3231_get_time(&rtc_time), TAG, "read initialized rtc time failed");
    } else {
        ESP_RETURN_ON_ERROR(ret, TAG, "read rtc time failed");
    }

    setenv("TZ", "CST-8", 1);
    tzset();

    epoch = mktime(&rtc_time);
    if (epoch < 0) {
        return ESP_ERR_INVALID_RESPONSE;
    }

    now.tv_sec = epoch;
    now.tv_usec = 0;

    ESP_RETURN_ON_ERROR(settimeofday(&now, NULL), TAG, "settimeofday failed");

    ESP_LOGI(TAG,
             "system time synced from DS3231: %04d-%02d-%02d %02d:%02d:%02d",
             rtc_time.tm_year + 1900,
             rtc_time.tm_mon + 1,
             rtc_time.tm_mday,
             rtc_time.tm_hour,
             rtc_time.tm_min,
             rtc_time.tm_sec);

    return ESP_OK;
}

bool rtc_ds3231_int_asserted(void)
{
    if (!s_rtc_inited) {
        return false;
    }

    return gpio_get_level(RTC_DS3231_INT_GPIO) == 0;
}
