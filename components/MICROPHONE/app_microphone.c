#include "app_microphone.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "driver/i2s_std.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/task.h"

#define APP_MIC_DMA_DESC_NUM 4
#define APP_MIC_DMA_FRAME_NUM 256
#define APP_MIC_MONITOR_SAMPLES 128
#define APP_MIC_READ_TIMEOUT_MS 200
#define APP_MIC_MONITOR_TASK_STACK 5120

static const char *TAG = "MICROPHONE";

typedef struct {
    gpio_num_t bclk;
    gpio_num_t ws;
    gpio_num_t din;
} app_mic_pin_cfg_t;

static i2s_chan_handle_t s_rx_chan;
static TaskHandle_t s_monitor_task;
static volatile bool s_capture_paused = false;
static bool s_pins_probed = false;
static gpio_num_t s_active_bclk = APP_MIC_SCK_GPIO;
static gpio_num_t s_active_ws = APP_MIC_LR_GPIO;
static gpio_num_t s_active_din = APP_MIC_SD_GPIO;
static app_microphone_status_t s_status = {
    .sample_rate_hz = APP_MIC_SAMPLE_RATE_HZ,
};
static portMUX_TYPE s_status_lock = portMUX_INITIALIZER_UNLOCKED;
static int32_t s_monitor_samples[APP_MIC_MONITOR_SAMPLES];

static int32_t app_microphone_sample_abs(int32_t sample)
{
    return sample < 0 ? -sample : sample;
}

static int32_t app_microphone_sign_extend24(uint32_t value)
{
    int32_t sample = (int32_t)(value & 0x00FFFFFFU);

    if (sample & 0x00800000) {
        sample |= (int32_t)0xFF000000U;
    }

    return sample;
}

static int32_t app_microphone_sample_magnitude(int32_t raw_sample)
{
    uint8_t bytes[4];
    int32_t mag;

    memcpy(bytes, &raw_sample, sizeof(bytes));

    mag = app_microphone_sample_abs(raw_sample);

    int32_t shift8 = app_microphone_sample_abs(raw_sample >> 8);
    if (shift8 > mag) {
        mag = shift8;
    }

    int32_t shift16 = app_microphone_sample_abs(raw_sample >> 16);
    if (shift16 > mag) {
        mag = shift16;
    }

    int32_t be24 = app_microphone_sign_extend24(((uint32_t)bytes[0] << 16) |
                                                 ((uint32_t)bytes[1] << 8) |
                                                 (uint32_t)bytes[2]);
    int32_t be24_abs = app_microphone_sample_abs(be24);
    if (be24_abs > mag) {
        mag = be24_abs;
    }

    int32_t le24 = app_microphone_sign_extend24(((uint32_t)bytes[3] << 16) |
                                                 ((uint32_t)bytes[2] << 8) |
                                                 (uint32_t)bytes[1]);
    int32_t le24_abs = app_microphone_sample_abs(le24);
    if (le24_abs > mag) {
        mag = le24_abs;
    }

    return mag;
}

static int32_t app_microphone_convert_sample(int32_t raw_sample)
{
    return app_microphone_sample_magnitude(raw_sample);
}

static i2s_std_slot_config_t app_microphone_make_slot_cfg(i2s_std_slot_mask_t mask)
{
    i2s_std_slot_config_t slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
        I2S_DATA_BIT_WIDTH_32BIT,
        mask == I2S_STD_SLOT_BOTH ? I2S_SLOT_MODE_STEREO : I2S_SLOT_MODE_MONO);

    slot_cfg.slot_bit_width = I2S_SLOT_BIT_WIDTH_32BIT;
    slot_cfg.slot_mask = mask;
    slot_cfg.ws_width = 32;
    slot_cfg.ws_pol = false;
    slot_cfg.bit_shift = true;
    slot_cfg.left_align = true;
    /* ICS-43434 uses standard Philips/MSB-first framing. Keep the ESP-IDF
     * default byte order so a 32-bit DMA word can be converted with >> 16. */
    slot_cfg.big_endian = false;
    slot_cfg.bit_order_lsb = false;
    return slot_cfg;
}

static esp_err_t app_microphone_measure_pins(gpio_num_t bclk,
                                             gpio_num_t ws,
                                             gpio_num_t din,
                                             int32_t *out_mag,
                                             int32_t *out_raw,
                                             uint32_t *out_nonzero)
{
    i2s_chan_handle_t rx = NULL;
    int32_t buf[64];
    size_t bytes_read = 0;
    int32_t peak = 0;
    uint32_t nonzero = 0;

    if (out_mag != NULL) {
        *out_mag = 0;
    }
    if (out_raw != NULL) {
        *out_raw = 0;
    }
    if (out_nonzero != NULL) {
        *out_nonzero = 0;
    }

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = 2;
    chan_cfg.dma_frame_num = 128;

    ESP_RETURN_ON_ERROR(i2s_new_channel(&chan_cfg, NULL, &rx), TAG, "probe new channel");

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(APP_MIC_SAMPLE_RATE_HZ),
        .slot_cfg = app_microphone_make_slot_cfg(I2S_STD_SLOT_BOTH),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = bclk,
            .ws = ws,
            .dout = I2S_GPIO_UNUSED,
            .din = din,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };

    esp_err_t ret = i2s_channel_init_std_mode(rx, &std_cfg);
    if (ret != ESP_OK) {
        i2s_del_channel(rx);
        return ret;
    }

    ret = i2s_channel_enable(rx);
    if (ret != ESP_OK) {
        i2s_del_channel(rx);
        return ret;
    }

    vTaskDelay(pdMS_TO_TICKS(80));

    for (int i = 0; i < 10; i++) {
        bytes_read = 0;
        if (i2s_channel_read(rx, buf, sizeof(buf), &bytes_read, 150) != ESP_OK) {
            continue;
        }

        size_t count = bytes_read / sizeof(int32_t);
        for (size_t j = 0; j < count; j++) {
            if (buf[j] != 0) {
                nonzero++;
            }

            int32_t mag = app_microphone_sample_magnitude(buf[j]);
            if (mag > peak) {
                peak = mag;
            }
        }
    }

    i2s_channel_disable(rx);
    i2s_del_channel(rx);

    if (out_mag != NULL) {
        *out_mag = peak;
    }
    if (out_raw != NULL) {
        *out_raw = buf[0];
    }
    if (out_nonzero != NULL) {
        *out_nonzero = nonzero;
    }

    return ESP_OK;
}

static void app_microphone_store_active_pins(void)
{
    portENTER_CRITICAL(&s_status_lock);
    s_status.bclk_gpio = (uint8_t)s_active_bclk;
    s_status.ws_gpio = (uint8_t)s_active_ws;
    s_status.din_gpio = (uint8_t)s_active_din;
    portEXIT_CRITICAL(&s_status_lock);
}

static void app_microphone_autodetect_pins(void)
{
    static const app_mic_pin_cfg_t permutations[] = {
        {APP_MIC_SCK_GPIO, APP_MIC_LR_GPIO, APP_MIC_SD_GPIO},
        {APP_MIC_SCK_GPIO, APP_MIC_SD_GPIO, APP_MIC_LR_GPIO},
        {APP_MIC_LR_GPIO, APP_MIC_SCK_GPIO, APP_MIC_SD_GPIO},
        {APP_MIC_LR_GPIO, APP_MIC_SD_GPIO, APP_MIC_SCK_GPIO},
        {APP_MIC_SD_GPIO, APP_MIC_SCK_GPIO, APP_MIC_LR_GPIO},
        {APP_MIC_SD_GPIO, APP_MIC_LR_GPIO, APP_MIC_SCK_GPIO},
    };
    static const gpio_num_t din_alts[] = {
        GPIO_NUM_13,
        GPIO_NUM_10,
        GPIO_NUM_9,
        GPIO_NUM_38,
        GPIO_NUM_42,
        GPIO_NUM_3,
    };

    app_mic_pin_cfg_t best = {
        .bclk = APP_MIC_SCK_GPIO,
        .ws = APP_MIC_LR_GPIO,
        .din = APP_MIC_SD_GPIO,
    };
    int32_t best_mag = -1;
    uint32_t best_nonzero = 0;

    for (size_t i = 0; i < sizeof(permutations) / sizeof(permutations[0]); i++) {
        int32_t mag = 0;
        int32_t raw = 0;
        uint32_t nonzero = 0;

        if (app_microphone_measure_pins(permutations[i].bclk,
                                        permutations[i].ws,
                                        permutations[i].din,
                                        &mag,
                                        &raw,
                                        &nonzero) != ESP_OK) {
            continue;
        }

        ESP_LOGI(TAG,
                 "probe BCLK=%d WS=%d DIN=%d nz=%" PRIu32 " mag=%" PRId32 " raw=%08" PRIX32,
                 permutations[i].bclk,
                 permutations[i].ws,
                 permutations[i].din,
                 nonzero,
                 mag,
                 (uint32_t)raw);

        if (nonzero > best_nonzero || (nonzero == best_nonzero && mag > best_mag)) {
            best = permutations[i];
            best_mag = mag;
            best_nonzero = nonzero;
        }
    }

    if (best_nonzero == 0) {
        for (size_t i = 0; i < sizeof(din_alts) / sizeof(din_alts[0]); i++) {
            int32_t mag = 0;
            int32_t raw = 0;
            uint32_t nonzero = 0;

            if (app_microphone_measure_pins(APP_MIC_SCK_GPIO,
                                            APP_MIC_LR_GPIO,
                                            din_alts[i],
                                            &mag,
                                            &raw,
                                            &nonzero) != ESP_OK) {
                continue;
            }

            ESP_LOGI(TAG,
                     "probe alt DIN=%d nz=%" PRIu32 " mag=%" PRId32 " raw=%08" PRIX32,
                     din_alts[i],
                     nonzero,
                     mag,
                     (uint32_t)raw);

            if (nonzero > best_nonzero || (nonzero == best_nonzero && mag > best_mag)) {
                best.bclk = APP_MIC_SCK_GPIO;
                best.ws = APP_MIC_LR_GPIO;
                best.din = din_alts[i];
                best_mag = mag;
                best_nonzero = nonzero;
            }
        }
    }

    s_active_bclk = best.bclk;
    s_active_ws = best.ws;
    s_active_din = best.din;
    s_pins_probed = true;
    app_microphone_store_active_pins();

    if (best_nonzero == 0) {
        ESP_LOGW(TAG, "pin autodetect: no I2S data on any tested pin");
    } else {
        ESP_LOGI(TAG,
                 "pin autodetect selected BCLK=%d WS=%d DIN=%d mag=%" PRId32,
                 s_active_bclk,
                 s_active_ws,
                 s_active_din,
                 best_mag);
    }
}

static void app_microphone_update_level_raw(const int32_t *raw_samples, size_t sample_count)
{
    int32_t peak = 0;
    uint64_t sum_abs = 0;
    int32_t last_raw = sample_count > 0 ? raw_samples[0] : 0;

    for (size_t i = 0; i < sample_count; i++) {
        int32_t mag = app_microphone_sample_magnitude(raw_samples[i]);

        if (mag > peak) {
            peak = mag;
        }
        sum_abs += (uint32_t)mag;
    }

    portENTER_CRITICAL(&s_status_lock);
    s_status.peak = peak;
    s_status.level = sample_count > 0 ? (uint32_t)(sum_abs / sample_count) : 0;
    s_status.last_raw = last_raw;
    s_status.frame_count++;
    portEXIT_CRITICAL(&s_status_lock);
}

static void app_microphone_note_read_error(void)
{
    portENTER_CRITICAL(&s_status_lock);
    s_status.read_errors++;
    portEXIT_CRITICAL(&s_status_lock);
}

static esp_err_t app_microphone_read_raw_internal(int32_t *samples,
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

    if (samples_read != NULL) {
        *samples_read = bytes_read / sizeof(int32_t);
    }

    return ESP_OK;
}

static void app_microphone_monitor_task(void *arg)
{
    size_t samples_read = 0;
    uint32_t timeout_log_ticks = 0;

    (void)arg;

    while (1) {
        if (s_capture_paused) {
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        esp_err_t ret = app_microphone_read_raw_internal(s_monitor_samples,
                                                APP_MIC_MONITOR_SAMPLES,
                                                &samples_read,
                                                pdMS_TO_TICKS(APP_MIC_READ_TIMEOUT_MS));
        if (ret == ESP_OK && samples_read > 0) {
            app_microphone_update_level_raw(s_monitor_samples, samples_read);
        } else if (ret == ESP_ERR_TIMEOUT) {
            if (++timeout_log_ticks >= 20U) {
                timeout_log_ticks = 0;
                ESP_LOGW(TAG, "I2S read timeout");
            }
            app_microphone_note_read_error();
        } else if (ret != ESP_OK) {
            app_microphone_note_read_error();
            ESP_LOGW(TAG, "I2S read failed: %s", esp_err_to_name(ret));
            vTaskDelay(pdMS_TO_TICKS(200));
        }
    }
}

static void app_microphone_teardown_channel(void)
{
    if (s_rx_chan != NULL) {
        if (s_status.running) {
            (void)i2s_channel_disable(s_rx_chan);
        }
        i2s_del_channel(s_rx_chan);
        s_rx_chan = NULL;
    }

    portENTER_CRITICAL(&s_status_lock);
    s_status.initialized = false;
    s_status.running = false;
    portEXIT_CRITICAL(&s_status_lock);
}

esp_err_t app_microphone_init(void)
{
    if (s_status.initialized) {
        return ESP_OK;
    }

    if (!s_pins_probed) {
        s_active_bclk = APP_MIC_SCK_GPIO;
        s_active_ws = APP_MIC_LR_GPIO;
        s_active_din = APP_MIC_SD_GPIO;
        s_pins_probed = true;
        app_microphone_store_active_pins();
    }

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = APP_MIC_DMA_DESC_NUM;
    chan_cfg.dma_frame_num = APP_MIC_DMA_FRAME_NUM;

    ESP_RETURN_ON_ERROR(i2s_new_channel(&chan_cfg, NULL, &s_rx_chan), TAG, "create I2S RX channel");

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(APP_MIC_SAMPLE_RATE_HZ),
        .slot_cfg = app_microphone_make_slot_cfg(APP_MIC_I2S_SLOT_MASK),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = s_active_bclk,
            .ws = s_active_ws,
            .dout = I2S_GPIO_UNUSED,
            .din = s_active_din,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };

    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(s_rx_chan, &std_cfg), TAG, "init I2S standard mode");

    portENTER_CRITICAL(&s_status_lock);
    s_status.initialized = true;
    s_status.sample_rate_hz = APP_MIC_SAMPLE_RATE_HZ;
    s_status.slot_mode = (uint8_t)APP_MIC_I2S_SLOT_MASK;
    portEXIT_CRITICAL(&s_status_lock);

    app_microphone_store_active_pins();

    ESP_LOGI(TAG,
             "ICS-43434 I2S configured: BCLK=%d DIN=%d WS=%d rate=%" PRIu32,
             s_active_bclk,
             s_active_din,
             s_active_ws,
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

        vTaskDelay(pdMS_TO_TICKS(50));
    }

    if (s_monitor_task == NULL) {
        BaseType_t ok = xTaskCreate(app_microphone_monitor_task,
                                    "mic_monitor",
                                    APP_MIC_MONITOR_TASK_STACK,
                                    NULL,
                                    4,
                                    &s_monitor_task);
        if (ok != pdPASS) {
            ESP_LOGE(TAG, "monitor task create failed, free=%u largest=%u",
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
                     (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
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
    s_status.last_raw = 0;
    portEXIT_CRITICAL(&s_status_lock);

    return ESP_OK;
}

esp_err_t app_microphone_rescan_pins(void)
{
    if (s_monitor_task != NULL) {
        TaskHandle_t task = s_monitor_task;
        s_monitor_task = NULL;
        vTaskDelete(task);
    }

    app_microphone_teardown_channel();
    s_pins_probed = false;

    portENTER_CRITICAL(&s_status_lock);
    s_status.peak = 0;
    s_status.level = 0;
    s_status.last_raw = 0;
    s_status.frame_count = 0;
    s_status.read_errors = 0;
    portEXIT_CRITICAL(&s_status_lock);

    app_microphone_autodetect_pins();
    return app_microphone_start();
}

esp_err_t app_microphone_read_raw(int32_t *samples,
                                  size_t sample_count,
                                  size_t *samples_read,
                                  TickType_t timeout_ticks)
{
    return app_microphone_read_raw_internal(samples, sample_count, samples_read, timeout_ticks);
}

esp_err_t app_microphone_read(int32_t *samples,
                              size_t sample_count,
                              size_t *samples_read,
                              TickType_t timeout_ticks)
{
    esp_err_t ret = app_microphone_read_raw(samples, sample_count, samples_read, timeout_ticks);
    if (ret != ESP_OK) {
        return ret;
    }

    size_t count = samples_read != NULL ? *samples_read : 0;
    for (size_t i = 0; i < count; i++) {
        samples[i] = app_microphone_convert_sample(samples[i]);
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
                           "{\"initialized\":%s,\"running\":%s,\"sample_rate\":%" PRIu32 ",\"peak\":%" PRId32 ",\"level\":%" PRIu32 ",\"last_raw\":%" PRId32 ",\"slot_mode\":%u,\"bclk\":%u,\"ws\":%u,\"din\":%u,\"frame_count\":%" PRIu32 ",\"read_errors\":%" PRIu32 "}",
                           status.initialized ? "true" : "false",
                           status.running ? "true" : "false",
                           status.sample_rate_hz,
                           status.peak,
                           status.level,
                           status.last_raw,
                           (unsigned)status.slot_mode,
                           (unsigned)status.bclk_gpio,
                           (unsigned)status.ws_gpio,
                           (unsigned)status.din_gpio,
                           status.frame_count,
                           status.read_errors);
    if (written < 0 || (size_t)written >= buffer_size) {
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

void app_microphone_pause_monitor(bool pause)
{
    s_capture_paused = pause;
}
