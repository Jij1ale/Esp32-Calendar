#include "aht20.h"

#include <stdint.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define AHT20_ADDR              0x38
#define AHT20_CMD_INIT          0xBE
#define AHT20_INIT_ARG0         0x08
#define AHT20_INIT_ARG1         0x00
#define AHT20_CMD_MEASURE       0xAC
#define AHT20_MEASURE_ARG0      0x33
#define AHT20_MEASURE_ARG1      0x00
#define AHT20_STATUS_BUSY       BIT(7)
#define AHT20_STATUS_CALIBRATED BIT(3)
#define AHT20_POWER_ON_DELAY_MS 5
#define AHT20_INIT_DELAY_MS     10
#define AHT20_MEASURE_DELAY_MS  80
#define AHT20_I2C_DELAY_US      5

static const char *TAG = "AHT20";
static bool s_aht20_inited = false;

static void aht20_i2c_delay(void)
{
    esp_rom_delay_us(AHT20_I2C_DELAY_US);
}

static void aht20_scl_set(bool high)
{
    gpio_set_level(AHT20_SCL_GPIO, high ? 1 : 0);
    aht20_i2c_delay();
}

static void aht20_sda_set(bool high)
{
    gpio_set_level(AHT20_SDA_GPIO, high ? 1 : 0);
    aht20_i2c_delay();
}

static bool aht20_sda_read(void)
{
    return gpio_get_level(AHT20_SDA_GPIO) != 0;
}

static void aht20_i2c_start(void)
{
    aht20_sda_set(true);
    aht20_scl_set(true);
    aht20_sda_set(false);
    aht20_scl_set(false);
}

static void aht20_i2c_stop(void)
{
    aht20_sda_set(false);
    aht20_scl_set(true);
    aht20_sda_set(true);
}

static esp_err_t aht20_i2c_write_byte(uint8_t data)
{
    for (int bit = 7; bit >= 0; bit--) {
        aht20_sda_set((data & BIT(bit)) != 0);
        aht20_scl_set(true);
        aht20_scl_set(false);
    }

    aht20_sda_set(true);
    aht20_scl_set(true);
    bool ack = !aht20_sda_read();
    aht20_scl_set(false);

    return ack ? ESP_OK : ESP_ERR_NOT_FOUND;
}

static uint8_t aht20_i2c_read_byte(bool ack)
{
    uint8_t data = 0;

    aht20_sda_set(true);
    for (int bit = 7; bit >= 0; bit--) {
        aht20_scl_set(true);
        if (aht20_sda_read()) {
            data |= BIT(bit);
        }
        aht20_scl_set(false);
    }

    aht20_sda_set(!ack);
    aht20_scl_set(true);
    aht20_scl_set(false);
    aht20_sda_set(true);

    return data;
}

static esp_err_t aht20_write(const uint8_t *data, size_t len)
{
    if (data == NULL || len == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    aht20_i2c_start();
    esp_err_t ret = aht20_i2c_write_byte((AHT20_ADDR << 1) | 0);
    for (size_t i = 0; ret == ESP_OK && i < len; i++) {
        ret = aht20_i2c_write_byte(data[i]);
    }
    aht20_i2c_stop();

    return ret;
}

static esp_err_t aht20_read_bytes(uint8_t *data, size_t len)
{
    if (data == NULL || len == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    aht20_i2c_start();
    esp_err_t ret = aht20_i2c_write_byte((AHT20_ADDR << 1) | 1);
    if (ret != ESP_OK) {
        aht20_i2c_stop();
        return ret;
    }

    for (size_t i = 0; i < len; i++) {
        data[i] = aht20_i2c_read_byte(i + 1 < len);
    }
    aht20_i2c_stop();

    return ESP_OK;
}

static esp_err_t aht20_read_status(uint8_t *status)
{
    if (status == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return aht20_read_bytes(status, 1);
}

static esp_err_t aht20_send_init_command(void)
{
    uint8_t cmd[] = {
        AHT20_CMD_INIT,
        AHT20_INIT_ARG0,
        AHT20_INIT_ARG1,
    };

    ESP_RETURN_ON_ERROR(aht20_write(cmd, sizeof(cmd)), TAG, "write init command failed");
    vTaskDelay(pdMS_TO_TICKS(AHT20_INIT_DELAY_MS));

    return ESP_OK;
}

static uint8_t aht20_crc8(const uint8_t *data, size_t len)
{
    uint8_t crc = 0xFF;

    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8; bit++) {
            if ((crc & 0x80) != 0) {
                crc = (uint8_t)((crc << 1) ^ 0x31);
            } else {
                crc <<= 1;
            }
        }
    }

    return crc;
}

esp_err_t aht20_init(void)
{
    if (s_aht20_inited) {
        return ESP_OK;
    }

    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << AHT20_SCL_GPIO) | (1ULL << AHT20_SDA_GPIO),
        .mode = GPIO_MODE_INPUT_OUTPUT_OD,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&io_conf), TAG, "config gpio failed");

    aht20_scl_set(true);
    aht20_sda_set(true);
    vTaskDelay(pdMS_TO_TICKS(AHT20_POWER_ON_DELAY_MS));

    uint8_t status = 0;
    ESP_RETURN_ON_ERROR(aht20_read_status(&status), TAG, "read status failed");

    if ((status & AHT20_STATUS_CALIBRATED) == 0) {
        ESP_RETURN_ON_ERROR(aht20_send_init_command(), TAG, "init command failed");
        ESP_RETURN_ON_ERROR(aht20_read_status(&status), TAG, "read status after init failed");
    }

    if ((status & AHT20_STATUS_CALIBRATED) == 0) {
        ESP_LOGW(TAG, "calibration status bit is not set: 0x%02x", status);
        return ESP_ERR_INVALID_STATE;
    }

    s_aht20_inited = true;
    ESP_LOGI(TAG, "AHT20 initialized: SDA=%d SCL=%d", AHT20_SDA_GPIO, AHT20_SCL_GPIO);

    return ESP_OK;
}

esp_err_t aht20_read(aht20_data_t *data)
{
    uint8_t cmd[] = {
        AHT20_CMD_MEASURE,
        AHT20_MEASURE_ARG0,
        AHT20_MEASURE_ARG1,
    };
    uint8_t raw[7];

    if (data == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    ESP_RETURN_ON_ERROR(aht20_init(), TAG, "init failed");
    ESP_RETURN_ON_ERROR(aht20_write(cmd, sizeof(cmd)), TAG, "write measure command failed");

    vTaskDelay(pdMS_TO_TICKS(AHT20_MEASURE_DELAY_MS));

    memset(raw, 0, sizeof(raw));
    ESP_RETURN_ON_ERROR(aht20_read_bytes(raw, sizeof(raw)), TAG, "read data failed");

    if ((raw[0] & AHT20_STATUS_BUSY) != 0) {
        return ESP_ERR_INVALID_STATE;
    }

    if ((raw[0] & AHT20_STATUS_CALIBRATED) == 0) {
        return ESP_ERR_INVALID_STATE;
    }

    if (aht20_crc8(raw, 6) != raw[6]) {
        return ESP_ERR_INVALID_CRC;
    }

    uint32_t humidity_raw = ((uint32_t)raw[1] << 12) |
                            ((uint32_t)raw[2] << 4) |
                            ((uint32_t)raw[3] >> 4);
    uint32_t temperature_raw = (((uint32_t)raw[3] & 0x0F) << 16) |
                               ((uint32_t)raw[4] << 8) |
                               raw[5];

    data->humidity_percent = ((float)humidity_raw * 100.0f) / 1048576.0f;
    data->temperature_c = (((float)temperature_raw * 200.0f) / 1048576.0f) - 50.0f;

    return ESP_OK;
}

bool aht20_is_initialized(void)
{
    return s_aht20_inited;
}
