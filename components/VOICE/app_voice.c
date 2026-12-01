#include "app_voice.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app_microphone.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define APP_VOICE_CAPTURE_SECONDS 6
#define APP_VOICE_CHUNK_SAMPLES 240
#define APP_VOICE_TASK_STACK 4096
#define APP_VOICE_PACKET_START 1
#define APP_VOICE_PACKET_DATA 2
#define APP_VOICE_PACKET_END 3

static const char *TAG = "APP_VOICE";
extern bool app_bluetooth_is_connected(void);
extern esp_err_t app_bluetooth_send_voice_packet(const uint8_t *data, size_t length);
static app_voice_status_t s_status;
static TaskHandle_t s_capture_task;

static void put_u16_le(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put_u32_le(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

/* ICS-43434: signed 24-bit left-aligned in 32-bit I2S word (bits 31..8).
 * Keep the top 16 of those 24 bits (>> 8 + clamp). Using >> 16 alone leaves
 * normal speech near silence (~tens of LSB) for host ASR. */
static int16_t app_voice_raw_to_pcm16(int32_t raw)
{
    int32_t sample = raw >> 8;

    if (sample > INT16_MAX) {
        sample = INT16_MAX;
    } else if (sample < INT16_MIN) {
        sample = INT16_MIN;
    }

    return (int16_t)sample;
}

static void app_voice_capture_task(void *arg)
{
    (void)arg;
    int32_t raw[APP_VOICE_CHUNK_SAMPLES];
    uint8_t packet[1 + 2 + APP_VOICE_CHUNK_SAMPLES * 2];
    uint32_t total_samples = 0;
    uint16_t sequence = 0;
    uint32_t session_peak = 0;
    const uint32_t target_samples = APP_MIC_SAMPLE_RATE_HZ * APP_VOICE_CAPTURE_SECONDS;

    uint8_t start[8] = {APP_VOICE_PACKET_START, 1, 16, 0, 0, 0, 0, 0};
    put_u16_le(start + 3, APP_MIC_SAMPLE_RATE_HZ);
    put_u16_le(start + 5, APP_VOICE_CAPTURE_SECONDS * 1000);
    if (app_bluetooth_send_voice_packet(start, sizeof(start)) != ESP_OK) {
        s_status.listening = false;
        s_capture_task = NULL;
        vTaskDelete(NULL);
        return;
    }

    app_microphone_pause_monitor(true);
    ESP_LOGI(TAG, "BLE voice capture started, max=%d seconds", APP_VOICE_CAPTURE_SECONDS);

    while (total_samples < target_samples && app_bluetooth_is_connected()) {
        size_t count = 0;
        if (app_microphone_read_raw(raw, APP_VOICE_CHUNK_SAMPLES, &count,
                                    pdMS_TO_TICKS(250)) != ESP_OK || count == 0) {
            continue;
        }
        if (count > APP_VOICE_CHUNK_SAMPLES) count = APP_VOICE_CHUNK_SAMPLES;

        packet[0] = APP_VOICE_PACKET_DATA;
        put_u16_le(packet + 1, sequence++);
        uint64_t sum = 0;
        uint32_t peak = 0;
        for (size_t i = 0; i < count; i++) {
            int16_t pcm = app_voice_raw_to_pcm16(raw[i]);
            packet[3 + i * 2] = (uint8_t)pcm;
            packet[4 + i * 2] = (uint8_t)((uint16_t)pcm >> 8);
            uint32_t mag = (uint32_t)(pcm < 0 ? -pcm : pcm);
            sum += mag;
            if (mag > peak) peak = mag;
        }
        s_status.audio_level = (uint32_t)(sum / count);
        if (peak > s_status.max_audio_peak) s_status.max_audio_peak = peak;
        if (peak > session_peak) session_peak = peak;

        esp_err_t ret = app_bluetooth_send_voice_packet(packet, 3 + count * 2);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "BLE voice packet failed: %s", esp_err_to_name(ret));
            break;
        }
        total_samples += (uint32_t)count;
    }

    uint8_t end[7] = {APP_VOICE_PACKET_END, 0, 0, 0, 0, 0, 0};
    put_u32_le(end + 1, total_samples);
    put_u16_le(end + 5, sequence);
    (void)app_bluetooth_send_voice_packet(end, sizeof(end));
    app_microphone_pause_monitor(false);

    s_status.listening = false;
    s_status.cmd_count++;
    s_status.last_cmd_id = 1;
    snprintf(s_status.last_text, sizeof(s_status.last_text), "已发送到上位机");
    ESP_LOGI(TAG,
             "BLE voice capture finished, samples=%lu packets=%u peak=%lu",
             (unsigned long)total_samples,
             sequence,
             (unsigned long)session_peak);
    s_capture_task = NULL;
    vTaskDelete(NULL);
}

esp_err_t app_voice_start(void)
{
    if (s_status.initialized) return ESP_OK;
    esp_err_t ret = app_microphone_start();
    if (ret != ESP_OK) return ret;
    memset(&s_status, 0, sizeof(s_status));
    s_status.initialized = true;
    s_status.running = true;
    ESP_LOGI(TAG, "offline ESP-SR disabled; BLE voice forwarding ready");
    return ESP_OK;
}

esp_err_t app_voice_stop(void)
{
    if (s_status.listening) return ESP_ERR_INVALID_STATE;
    s_status.running = false;
    return ESP_OK;
}

esp_err_t app_voice_begin_listening(void)
{
    if (!s_status.initialized || !s_status.running) return ESP_ERR_INVALID_STATE;
    if (!app_bluetooth_is_connected()) return ESP_ERR_NOT_FOUND;
    if (s_capture_task != NULL || s_status.listening) return ESP_ERR_INVALID_STATE;
    s_status.listening = true;
    s_status.audio_level = 0;
    s_status.max_audio_peak = 0;
    s_status.last_cmd_id = 0;
    s_status.last_text[0] = '\0';
    if (xTaskCreate(app_voice_capture_task, "voice_ble", APP_VOICE_TASK_STACK, NULL,
                    5, &s_capture_task) != pdPASS) {
        s_status.listening = false;
        s_capture_task = NULL;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void app_voice_get_status(app_voice_status_t *status)
{
    if (status != NULL) *status = s_status;
}

esp_err_t app_voice_get_json(char *buffer, size_t buffer_size)
{
    if (buffer == NULL || buffer_size == 0) return ESP_ERR_INVALID_ARG;
    int n = snprintf(buffer, buffer_size,
                     "{\"initialized\":%s,\"running\":%s,\"listening\":%s,"
                     "\"audio_level\":%lu,\"peak\":%lu,\"text\":\"%s\"}",
                     s_status.initialized ? "true" : "false",
                     s_status.running ? "true" : "false",
                     s_status.listening ? "true" : "false",
                     (unsigned long)s_status.audio_level,
                     (unsigned long)s_status.max_audio_peak,
                     s_status.last_text);
    return n < 0 || (size_t)n >= buffer_size ? ESP_ERR_NO_MEM : ESP_OK;
}
