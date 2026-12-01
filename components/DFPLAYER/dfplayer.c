#include "dfplayer.h"

#include <string.h>

#include "driver/uart.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"

#define DFPLAYER_UART_PORT          UART_NUM_1
#define DFPLAYER_UART_BAUD_RATE     9600
#define DFPLAYER_UART_BUF_SIZE      256
#define DFPLAYER_DEFAULT_VOLUME     20
#define DFPLAYER_RESPONSE_TIMEOUT   50
#define DFPLAYER_NVS_NAMESPACE      "dfplayer"
#define DFPLAYER_NVS_VOLUME_KEY     "volume"

#define DFPLAYER_CMD_PLAY_TRACK     0x03
#define DFPLAYER_CMD_SET_VOLUME     0x06
#define DFPLAYER_CMD_STOP           0x16
#define DFPLAYER_CMD_PAUSE          0x0E
#define DFPLAYER_CMD_RESET          0x0C

static const char *TAG = "DFPLAYER";
static bool g_dfplayer_initialized;
static uint8_t g_volume = DFPLAYER_DEFAULT_VOLUME;

static uint16_t dfplayer_checksum(const uint8_t *frame)
{
    uint16_t sum = 0;

    for (int i = 1; i <= 6; ++i) {
        sum += frame[i];
    }

    return (uint16_t)(0U - sum);
}

static esp_err_t dfplayer_send_cmd(uint8_t command, uint16_t parameter)
{
    uint8_t frame[10] = {
        0x7E,
        0xFF,
        0x06,
        command,
        0x00,
        (uint8_t)(parameter >> 8),
        (uint8_t)(parameter & 0xFF),
        0x00,
        0x00,
        0xEF,
    };

    uint16_t checksum = dfplayer_checksum(frame);
    frame[7] = (uint8_t)(checksum >> 8);
    frame[8] = (uint8_t)(checksum & 0xFF);

    int written = uart_write_bytes(DFPLAYER_UART_PORT, frame, sizeof(frame));
    if (written != sizeof(frame)) {
        return ESP_FAIL;
    }

    return uart_wait_tx_done(DFPLAYER_UART_PORT, pdMS_TO_TICKS(DFPLAYER_RESPONSE_TIMEOUT));
}

static uint8_t dfplayer_load_volume_nvs(void)
{
    nvs_handle_t handle;
    uint8_t volume = DFPLAYER_DEFAULT_VOLUME;
    esp_err_t ret = nvs_open(DFPLAYER_NVS_NAMESPACE, NVS_READONLY, &handle);
    if (ret != ESP_OK) {
        return volume;
    }
    ret = nvs_get_u8(handle, DFPLAYER_NVS_VOLUME_KEY, &volume);
    nvs_close(handle);
    if (ret != ESP_OK || volume > 30) {
        return DFPLAYER_DEFAULT_VOLUME;
    }
    return volume;
}

static void dfplayer_save_volume_nvs(uint8_t volume)
{
    nvs_handle_t handle;
    esp_err_t ret = nvs_open(DFPLAYER_NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "nvs open failed: %s", esp_err_to_name(ret));
        return;
    }
    ret = nvs_set_u8(handle, DFPLAYER_NVS_VOLUME_KEY, volume);
    if (ret == ESP_OK) {
        ret = nvs_commit(handle);
    }
    nvs_close(handle);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "nvs save volume failed: %s", esp_err_to_name(ret));
    }
}

static void dfplayer_debug_task(void *arg)
{
    (void)arg;

    uint8_t rx_buf[32];
    TickType_t last_busy_log = 0;

    while (1) {
        int len = uart_read_bytes(DFPLAYER_UART_PORT,
                                  rx_buf,
                                  sizeof(rx_buf),
                                  pdMS_TO_TICKS(200));
        if (len > 0) {
            ESP_LOG_BUFFER_HEX(TAG, rx_buf, len);
        }

        TickType_t now = xTaskGetTickCount();
        if (now - last_busy_log >= pdMS_TO_TICKS(2000)) {
            last_busy_log = now;
            ESP_LOGI(TAG,
                     "BUSY GPIO%d=%d (%s)",
                     DFPLAYER_BUSY_GPIO,
                     gpio_get_level(DFPLAYER_BUSY_GPIO),
                     dfplayer_is_busy() ? "playing" : "idle");
        }
    }
}

esp_err_t dfplayer_init(void)
{
    if (g_dfplayer_initialized) {
        return ESP_OK;
    }

    const uart_config_t uart_config = {
        .baud_rate = DFPLAYER_UART_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    const gpio_config_t busy_config = {
        .pin_bit_mask = 1ULL << DFPLAYER_BUSY_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    ESP_RETURN_ON_ERROR(gpio_config(&busy_config), TAG, "config busy gpio failed");
    ESP_RETURN_ON_ERROR(uart_driver_install(DFPLAYER_UART_PORT,
                                            DFPLAYER_UART_BUF_SIZE,
                                            DFPLAYER_UART_BUF_SIZE,
                                            0,
                                            NULL,
                                            0),
                        TAG,
                        "install uart driver failed");
    ESP_RETURN_ON_ERROR(uart_param_config(DFPLAYER_UART_PORT, &uart_config),
                        TAG,
                        "config uart failed");
    ESP_RETURN_ON_ERROR(uart_set_pin(DFPLAYER_UART_PORT,
                                     DFPLAYER_UART_TX_GPIO,
                                     DFPLAYER_UART_RX_GPIO,
                                     UART_PIN_NO_CHANGE,
                                     UART_PIN_NO_CHANGE),
                        TAG,
                        "set uart pins failed");
    uart_flush_input(DFPLAYER_UART_PORT);

    g_dfplayer_initialized = true;
    g_volume = dfplayer_load_volume_nvs();

    ESP_LOGI(TAG,
             "DFPlayer initialized: uart=%d baud=%d busy=%d esp_tx=%d esp_rx=%d volume=%u",
             DFPLAYER_UART_PORT,
             DFPLAYER_UART_BAUD_RATE,
             DFPLAYER_BUSY_GPIO,
             DFPLAYER_UART_TX_GPIO,
             DFPLAYER_UART_RX_GPIO,
             (unsigned)g_volume);

    (void)dfplayer_send_cmd(DFPLAYER_CMD_RESET, 0);
    vTaskDelay(pdMS_TO_TICKS(1200));
    ESP_RETURN_ON_ERROR(dfplayer_set_volume(g_volume), TAG, "set volume failed");

    BaseType_t task_ret = xTaskCreate(dfplayer_debug_task,
                                      "dfplayer_debug",
                                      3072,
                                      NULL,
                                      5,
                                      NULL);
    return task_ret == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}

esp_err_t dfplayer_set_volume(uint8_t volume)
{
    if (volume > 30) {
        volume = 30;
    }

    ESP_LOGI(TAG, "set volume: %u", volume);
    esp_err_t ret = dfplayer_send_cmd(DFPLAYER_CMD_SET_VOLUME, volume);
    if (ret == ESP_OK) {
        g_volume = volume;
        dfplayer_save_volume_nvs(volume);
    }
    return ret;
}

uint8_t dfplayer_get_volume(void)
{
    return g_volume;
}

esp_err_t dfplayer_play_track(uint16_t track)
{
    if (track == 0) {
        track = 1;
    }

    ESP_LOGI(TAG, "play track: %u", track);
    return dfplayer_send_cmd(DFPLAYER_CMD_PLAY_TRACK, track);
}

esp_err_t dfplayer_pause(void)
{
    ESP_LOGI(TAG, "pause");
    return dfplayer_send_cmd(DFPLAYER_CMD_PAUSE, 0);
}

esp_err_t dfplayer_stop(void)
{
    ESP_LOGI(TAG, "stop");
    return dfplayer_send_cmd(DFPLAYER_CMD_STOP, 0);
}

bool dfplayer_is_busy(void)
{
    return gpio_get_level(DFPLAYER_BUSY_GPIO) == 0;
}
