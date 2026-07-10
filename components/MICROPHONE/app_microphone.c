#include "app_microphone.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/i2s_std.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/task.h"

#define APP_MIC_DMA_DESC_NUM 4
#define APP_MIC_DMA_FRAME_NUM 256
#define APP_MIC_MONITOR_SAMPLES 256
#define APP_MIC_MONITOR_PERIOD_MS 100
#define APP_MIC_RECORD_CHUNK_SAMPLES 256

static const char *TAG = "MICROPHONE";

static i2s_chan_handle_t s_rx_chan;
static TaskHandle_t s_monitor_task;
static TaskHandle_t s_record_task;
static bool s_monitor_enabled = true;
static volatile bool s_recording = false;
static int16_t *s_record_buf;
static size_t s_record_cap;
static size_t s_record_count;
static int32_t s_record_peak;
static TickType_t s_record_start_tick;
static app_microphone_status_t s_status = {
    .sample_rate_hz = APP_MIC_SAMPLE_RATE_HZ,
};
static portMUX_TYPE s_status_lock = portMUX_INITIALIZER_UNLOCKED;

static int32_t app_microphone_convert_sample(int32_t raw_sample)
{
    return raw_sample >> 8;
}

static void app_microphone_update_level(const int32_t *samples, size_t sample_count)
{
    int32_t peak = 0;
    uint64_t sum_abs = 0;

    for (size_t i = 0; i < sample_count; i++) {
        int32_t sample = samples[i];
        int32_t abs_sample = sample < 0 ? -sample : sample;

        if (abs_sample > peak) {
            peak = abs_sample;
        }
        sum_abs += (uint32_t)abs_sample;
    }

    portENTER_CRITICAL(&s_status_lock);
    s_status.peak = peak;
    s_status.level = sample_count > 0 ? (uint32_t)(sum_abs / sample_count) : 0;
    s_status.frame_count++;
    portEXIT_CRITICAL(&s_status_lock);
}

static void app_microphone_note_read_error(void)
{
    portENTER_CRITICAL(&s_status_lock);
    s_status.read_errors++;
    portEXIT_CRITICAL(&s_status_lock);
}

static void app_microphone_monitor_task(void *arg)
{
    int32_t samples[APP_MIC_MONITOR_SAMPLES];
    size_t samples_read = 0;

    (void)arg;

    while (1) {
        if (!s_monitor_enabled || s_recording) {
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        esp_err_t ret = app_microphone_read(samples,
                                            APP_MIC_MONITOR_SAMPLES,
                                            &samples_read,
                                            pdMS_TO_TICKS(APP_MIC_MONITOR_PERIOD_MS));
        if (ret == ESP_OK && samples_read > 0) {
            app_microphone_update_level(samples, samples_read);
        } else if (ret != ESP_ERR_TIMEOUT) {
            app_microphone_note_read_error();
            ESP_LOGW(TAG, "I2S read failed: %s", esp_err_to_name(ret));
            vTaskDelay(pdMS_TO_TICKS(200));
        }
    }
}

esp_err_t app_microphone_init(void)
{
    if (s_status.initialized) {
        return ESP_OK;
    }

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = APP_MIC_DMA_DESC_NUM;
    chan_cfg.dma_frame_num = APP_MIC_DMA_FRAME_NUM;

    ESP_RETURN_ON_ERROR(i2s_new_channel(&chan_cfg, NULL, &s_rx_chan), TAG, "create I2S RX channel");

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(APP_MIC_SAMPLE_RATE_HZ),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = APP_MIC_SCK_GPIO,
            .ws = APP_MIC_LR_GPIO,
            .dout = I2S_GPIO_UNUSED,
            .din = APP_MIC_SD_GPIO,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };
    std_cfg.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;

    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(s_rx_chan, &std_cfg), TAG, "init I2S standard mode");

    portENTER_CRITICAL(&s_status_lock);
    s_status.initialized = true;
    s_status.sample_rate_hz = APP_MIC_SAMPLE_RATE_HZ;
    portEXIT_CRITICAL(&s_status_lock);

    ESP_LOGI(TAG,
             "ICS-43434 I2S microphone configured: SCK/BCLK=%d SD/DIN=%d LR/WS=%d sample_rate=%" PRIu32,
             APP_MIC_SCK_GPIO,
             APP_MIC_SD_GPIO,
             APP_MIC_LR_GPIO,
             (uint32_t)APP_MIC_SAMPLE_RATE_HZ);
    return ESP_OK;
}

esp_err_t app_microphone_start(void)
{
    esp_err_t ret = app_microphone_init();
    if (ret != ESP_OK) {
        return ret;
    }

    if (!s_status.running) {
        ESP_RETURN_ON_ERROR(i2s_channel_enable(s_rx_chan), TAG, "enable I2S RX channel");

        portENTER_CRITICAL(&s_status_lock);
        s_status.running = true;
        portEXIT_CRITICAL(&s_status_lock);
    }

    if (s_monitor_task == NULL) {
        BaseType_t ok = xTaskCreate(app_microphone_monitor_task,
                                    "mic_monitor",
                                    4096,
                                    NULL,
                                    4,
                                    &s_monitor_task);
        if (ok != pdPASS) {
            return ESP_ERR_NO_MEM;
        }
    }

    return ESP_OK;
}

esp_err_t app_microphone_stop(void)
{
    if (!s_status.initialized || !s_status.running) {
        return ESP_OK;
    }

    if (s_monitor_task != NULL) {
        TaskHandle_t task = s_monitor_task;
        s_monitor_task = NULL;
        vTaskDelete(task);
    }

    ESP_RETURN_ON_ERROR(i2s_channel_disable(s_rx_chan), TAG, "disable I2S RX channel");

    portENTER_CRITICAL(&s_status_lock);
    s_status.running = false;
    s_status.peak = 0;
    s_status.level = 0;
    portEXIT_CRITICAL(&s_status_lock);

    return ESP_OK;
}

esp_err_t app_microphone_read(int32_t *samples,
                              size_t sample_count,
                              size_t *samples_read,
                              TickType_t timeout_ticks)
{
    if (samples_read != NULL) {
        *samples_read = 0;
    }

    if (samples == NULL || sample_count == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_status.initialized || !s_status.running || s_rx_chan == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    size_t bytes_read = 0;
    esp_err_t ret = i2s_channel_read(s_rx_chan,
                                     samples,
                                     sample_count * sizeof(int32_t),
                                     &bytes_read,
                                     pdTICKS_TO_MS(timeout_ticks));
    if (ret != ESP_OK) {
        return ret;
    }

    size_t count = bytes_read / sizeof(int32_t);
    for (size_t i = 0; i < count; i++) {
        samples[i] = app_microphone_convert_sample(samples[i]);
    }

    if (samples_read != NULL) {
        *samples_read = count;
    }

    return ESP_OK;
}

void app_microphone_get_status(app_microphone_status_t *status)
{
    if (status == NULL) {
        return;
    }

    portENTER_CRITICAL(&s_status_lock);
    *status = s_status;
    portEXIT_CRITICAL(&s_status_lock);
}

esp_err_t app_microphone_get_json(char *buffer, size_t buffer_size)
{
    app_microphone_status_t status;

    if (buffer == NULL || buffer_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    app_microphone_get_status(&status);
    int written = snprintf(buffer,
                           buffer_size,
                           "{\"initialized\":%s,\"running\":%s,\"sample_rate\":%" PRIu32 ",\"peak\":%" PRId32 ",\"level\":%" PRIu32 ",\"frame_count\":%" PRIu32 ",\"read_errors\":%" PRIu32 "}",
                           status.initialized ? "true" : "false",
                           status.running ? "true" : "false",
                           status.sample_rate_hz,
                           status.peak,
                           status.level,
                           status.frame_count,
                           status.read_errors);
    if (written < 0 || (size_t)written >= buffer_size) {
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}
