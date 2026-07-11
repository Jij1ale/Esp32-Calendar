#include "app_voice.h"

#include "app_microphone.h"
#include "app_voice_cmd.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_afe_sr_iface.h"
#include "esp_afe_sr_models.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_mn_iface.h"
#include "esp_mn_models.h"
#include "esp_mn_speech_commands.h"
#include "esp_process_sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "model_path.h"

#define APP_VOICE_FEED_STACK (8 * 1024)
#define APP_VOICE_DETECT_STACK (8 * 1024)
#define APP_VOICE_TASK_PRIO (5)

static const char *TAG = "APP_VOICE";

static srmodel_list_t *s_models;
static const esp_afe_sr_iface_t *s_afe;
static esp_afe_sr_data_t *s_afe_data;
static const esp_mn_iface_t *s_multinet;
static model_iface_data_t *s_mn_data;
static TaskHandle_t s_feed_task;
static TaskHandle_t s_detect_task;
static volatile bool s_task_run;
static volatile bool s_wakeup;
static volatile bool s_button_listen;
static volatile bool s_dump_next_pcm;
static app_voice_status_t s_status;

static int16_t app_voice_raw_to_pcm16(int32_t raw)
{
    /* ICS-43434 supplies signed 24-bit PCM in bits 31..8. Discard only the
     * eight padding/least-significant bits to obtain the 16-bit stream used
     * by ESP-SR. The corrected little-endian I2S setup makes this ordering
     * visible as e.g. raw 0x00040a00 -> PCM 1034. */
    int32_t sample = raw >> 8;

    if (sample > INT16_MAX) {
        sample = INT16_MAX;
    } else if (sample < INT16_MIN) {
        sample = INT16_MIN;
    }

    return (int16_t)sample;
}

static esp_err_t app_voice_register_commands(void)
{
    const app_voice_cmd_entry_t *table = NULL;
    size_t count = app_voice_cmd_table(&table);

    esp_mn_commands_alloc(s_multinet, s_mn_data);
    esp_mn_commands_clear();
    for (size_t i = 0; i < count; i++) {
        esp_err_t err = esp_mn_commands_add((int)table[i].id, table[i].pinyin);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "command add failed id=%d pinyin=%s", (int)table[i].id, table[i].pinyin);
            return err;
        }
    }

    esp_mn_error_t *err = esp_mn_commands_update();
    if (err != NULL) {
        ESP_LOGE(TAG, "command update failed");
        return ESP_FAIL;
    }

    s_multinet->print_active_speech_commands(s_mn_data);
    return ESP_OK;
}

static void app_voice_feed_task(void *arg)
{
    esp_afe_sr_data_t *afe_data = (esp_afe_sr_data_t *)arg;
    int chunk_size = s_afe->get_feed_chunksize(afe_data);
    int feed_channels = s_afe->get_feed_channel_num(afe_data);
    int32_t *raw = heap_caps_malloc((size_t)chunk_size * sizeof(int32_t),
                                    MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    int16_t *feed_buf = heap_caps_malloc((size_t)chunk_size * (size_t)feed_channels * sizeof(int16_t),
                                         MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);

    if (raw == NULL || feed_buf == NULL) {
        ESP_LOGE(TAG, "feed buffer alloc failed");
        free(raw);
        free(feed_buf);
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "feed task start chunksize=%d channels=%d", chunk_size, feed_channels);

    while (s_task_run) {
        size_t samples_read = 0;
        esp_err_t ret = app_microphone_read_raw(raw,
                                                (size_t)chunk_size,
                                                &samples_read,
                                                pdMS_TO_TICKS(200));
        if (ret != ESP_OK || samples_read == 0) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        bool dump_pcm = s_dump_next_pcm;
        s_dump_next_pcm = false;

        for (int i = 0; i < chunk_size; i++) {
            int16_t sample = 0;
            if ((size_t)i < samples_read) {
                sample = app_voice_raw_to_pcm16(raw[i]);
            }
            feed_buf[i * feed_channels] = sample;
            for (int ch = 1; ch < feed_channels; ch++) {
                feed_buf[i * feed_channels + ch] = 0;
            }
        }

        if (dump_pcm) {
            int16_t pcm_min = INT16_MAX;
            int16_t pcm_max = INT16_MIN;
            uint32_t zero_count = 0;
            for (int i = 0; i < chunk_size; i++) {
                int16_t sample = feed_buf[i * feed_channels];
                if (sample < pcm_min) pcm_min = sample;
                if (sample > pcm_max) pcm_max = sample;
                if (sample == 0) zero_count++;
            }
            ESP_LOGI(TAG,
                     "PCM_DUMP raw=%08" PRIx32 ",%08" PRIx32 ",%08" PRIx32 ",%08" PRIx32
                     " pcm=%d,%d,%d,%d min=%d max=%d zeros=%" PRIu32 "/%d",
                     (uint32_t)raw[0], (uint32_t)raw[1],
                     (uint32_t)raw[2], (uint32_t)raw[3],
                     feed_buf[0], feed_buf[feed_channels],
                     feed_buf[2 * feed_channels], feed_buf[3 * feed_channels],
                     pcm_min, pcm_max, zero_count, chunk_size);
        }

        uint64_t level_sum = 0;
        uint32_t peak = 0;
        for (int i = 0; i < chunk_size; i++) {
            int32_t sample = feed_buf[i * feed_channels];
            uint32_t magnitude = (uint32_t)(sample < 0 ? -sample : sample);
            level_sum += magnitude;
            if (magnitude > peak) {
                peak = magnitude;
            }
        }
        s_status.audio_level = chunk_size > 0 ? (uint32_t)(level_sum / (uint32_t)chunk_size) : 0;
        if (peak > s_status.max_audio_peak) {
            s_status.max_audio_peak = peak;
        }

        s_afe->feed(afe_data, feed_buf);
    }

    free(raw);
    free(feed_buf);
    s_feed_task = NULL;
    vTaskDelete(NULL);
}

static void app_voice_detect_task(void *arg)
{
    esp_afe_sr_data_t *afe_data = (esp_afe_sr_data_t *)arg;
    int afe_chunk_size = s_afe->get_fetch_chunksize(afe_data);
    int mn_chunk_size = s_multinet->get_samp_chunksize(s_mn_data);

    if (afe_chunk_size != mn_chunk_size) {
        ESP_LOGE(TAG, "chunk mismatch afe=%d mn=%d", afe_chunk_size, mn_chunk_size);
        s_detect_task = NULL;
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "detect task start, button-triggered command mode");

    while (s_task_run) {
        afe_fetch_result_t *res = s_afe->fetch(afe_data);
        if (!s_task_run) {
            break;
        }
        if (res == NULL || res->ret_value == ESP_FAIL) {
            continue;
        }

        s_status.afe_volume_db = (int)res->data_volume;
        if (s_status.listening && res->data != NULL && res->data_size > 0) {
            uint32_t output_peak = 0;
            int output_samples = res->data_size / (int)sizeof(int16_t);
            for (int i = 0; i < output_samples; i++) {
                int32_t sample = res->data[i];
                uint32_t magnitude = (uint32_t)(sample < 0 ? -sample : sample);
                if (magnitude > output_peak) {
                    output_peak = magnitude;
                }
            }
            if (output_peak > s_status.afe_output_peak) {
                s_status.afe_output_peak = output_peak;
            }
        }
        if (s_status.listening && res->vad_state == VAD_SPEECH) {
            s_status.vad_speech_frames++;
        }

        if (res->wakeup_state == WAKENET_DETECTED) {
            s_wakeup = true;
            s_status.listening = true;
            s_status.wake_count++;
            s_multinet->clean(s_mn_data);
            ESP_LOGI(TAG, "wake word detected");
        }

        if (!s_wakeup) {
            continue;
        }

        esp_mn_state_t mn_state = s_multinet->detect(s_mn_data, res->data);
        if (mn_state == ESP_MN_STATE_DETECTING) {
            continue;
        }

        if (mn_state == ESP_MN_STATE_DETECTED) {
            esp_mn_results_t *mn_result = s_multinet->get_results(s_mn_data);
            if (mn_result != NULL && mn_result->num > 0) {
                int cmd_id = mn_result->command_id[0];
                const char *text = mn_result->string;

                ESP_LOGI(TAG,
                         "command id=%d text=%s prob=%.2f",
                         cmd_id,
                         text,
                         mn_result->prob[0]);

                s_status.last_cmd_id = cmd_id;
                strncpy(s_status.last_text, text, sizeof(s_status.last_text) - 1);
                s_status.last_text[sizeof(s_status.last_text) - 1] = '\0';
                s_status.cmd_count++;

                if (app_voice_cmd_dispatch((app_voice_cmd_id_t)cmd_id) != ESP_OK) {
                    ESP_LOGW(TAG, "dispatch failed for id=%d", cmd_id);
                }
            }

            if (!s_button_listen) {
                s_afe->enable_wakenet(afe_data);
            }
            s_button_listen = false;
            s_wakeup = false;
            s_status.listening = false;
            continue;
        }

        if (mn_state == ESP_MN_STATE_TIMEOUT) {
            esp_mn_results_t *mn_result = s_multinet->get_results(s_mn_data);
            ESP_LOGI(TAG,
                     "command timeout text=%s raw=%s candidates=%d level=%" PRIu32 " peak=%" PRIu32
                     " afe_peak=%" PRIu32 " afe_db=%d vad_frames=%" PRIu32,
                     mn_result != NULL ? mn_result->string : "",
                     mn_result != NULL ? mn_result->raw_string : "",
                     mn_result != NULL ? mn_result->num : 0,
                     s_status.audio_level,
                     s_status.max_audio_peak,
                     s_status.afe_output_peak,
                     s_status.afe_volume_db,
                     s_status.vad_speech_frames);
            if (!s_button_listen) {
                s_afe->enable_wakenet(afe_data);
            }
            s_button_listen = false;
            s_wakeup = false;
            s_status.listening = false;
        }
    }

    s_detect_task = NULL;
    vTaskDelete(NULL);
}

esp_err_t app_voice_start(void)
{
    if (s_status.running) {
        return ESP_OK;
    }

    memset(&s_status, 0, sizeof(s_status));

    s_models = esp_srmodel_init("model");
    if (s_models == NULL) {
        ESP_LOGE(TAG, "sr model init failed, check model partition");
        return ESP_FAIL;
    }

    afe_config_t *afe_cfg = afe_config_init("M", s_models, AFE_TYPE_SR, AFE_MODE_LOW_COST);
    if (afe_cfg == NULL) {
        ESP_LOGE(TAG, "afe config init failed");
        return ESP_FAIL;
    }
    afe_cfg->memory_alloc_mode = AFE_MEMORY_ALLOC_MORE_PSRAM;
    afe_cfg->afe_mode = AFE_MODE_HIGH_PERF;
    afe_cfg->wakenet_init = false;
    afe_cfg->afe_linear_gain = 1.0f;
    afe_cfg->agc_init = false;
    afe_cfg->vad_mode = VAD_MODE_3;
    afe_cfg->vad_min_speech_ms = 96;
    afe_cfg->vad_min_noise_ms = 300;

    s_afe = esp_afe_handle_from_config(afe_cfg);
    s_afe_data = s_afe->create_from_config(afe_cfg);
    afe_config_free(afe_cfg);

    if (s_afe_data == NULL) {
        ESP_LOGE(TAG, "afe create failed (enable PSRAM: idf.py menuconfig -> ESP PSRAM)");
        return ESP_ERR_NO_MEM;
    }

    char *mn_name = esp_srmodel_filter(s_models, ESP_MN_PREFIX, ESP_MN_CHINESE);
    if (mn_name == NULL) {
        ESP_LOGE(TAG, "multinet model not found");
        return ESP_FAIL;
    }

    s_multinet = esp_mn_handle_from_name(mn_name);
    s_mn_data = s_multinet->create(mn_name, 6000);
    if (s_mn_data == NULL) {
        ESP_LOGE(TAG, "multinet create failed");
        return ESP_FAIL;
    }

    ESP_RETURN_ON_ERROR(app_voice_register_commands(), TAG, "register commands");
    (void)s_multinet->set_det_threshold(s_mn_data, 0.35f);
    s_multinet->open_log(s_mn_data);
    ESP_LOGI(TAG, "MultiNet detection threshold set to 0.35 after command update");

    esp_err_t mic_ret = app_microphone_start();
    if (mic_ret != ESP_OK) {
        ESP_LOGE(TAG, "microphone start failed: %s", esp_err_to_name(mic_ret));
        return mic_ret;
    }
    app_microphone_pause_monitor(true);

    s_task_run = true;
    s_wakeup = false;
    s_button_listen = false;

    BaseType_t ok = xTaskCreatePinnedToCore(app_voice_feed_task,
                                            "voice_feed",
                                            APP_VOICE_FEED_STACK,
                                            s_afe_data,
                                            APP_VOICE_TASK_PRIO,
                                            &s_feed_task,
                                            0);
    if (ok != pdPASS) {
        s_task_run = false;
        return ESP_ERR_NO_MEM;
    }

    ok = xTaskCreatePinnedToCore(app_voice_detect_task,
                                 "voice_detect",
                                 APP_VOICE_DETECT_STACK,
                                 s_afe_data,
                                 APP_VOICE_TASK_PRIO,
                                 &s_detect_task,
                                 1);
    if (ok != pdPASS) {
        s_task_run = false;
        while (s_feed_task != NULL) {
            vTaskDelay(pdMS_TO_TICKS(20));
        }
        return ESP_ERR_NO_MEM;
    }

    s_status.initialized = true;
    s_status.running = true;
    ESP_LOGI(TAG, "offline voice ready (button mode, WakeNet disabled)");
    return ESP_OK;
}

esp_err_t app_voice_stop(void)
{
    if (!s_status.running) {
        return ESP_OK;
    }

    s_task_run = false;
    s_wakeup = false;
    s_button_listen = false;

    while (s_feed_task != NULL || s_detect_task != NULL) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }

    if (s_mn_data != NULL && s_multinet != NULL) {
        s_multinet->destroy(s_mn_data);
        s_mn_data = NULL;
    }

    if (s_afe_data != NULL && s_afe != NULL) {
        s_afe->destroy(s_afe_data);
        s_afe_data = NULL;
    }

    s_multinet = NULL;
    s_afe = NULL;
    s_models = NULL;

    app_microphone_pause_monitor(false);

    s_status.running = false;
    s_status.listening = false;
    return ESP_OK;
}

esp_err_t app_voice_begin_listening(void)
{
    if (!s_status.running || s_afe == NULL || s_afe_data == NULL ||
        s_multinet == NULL || s_mn_data == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    s_multinet->clean(s_mn_data);
    s_button_listen = true;
    s_wakeup = true;
    s_dump_next_pcm = true;
    s_status.listening = true;
    s_status.last_cmd_id = 0;
    s_status.last_text[0] = '\0';
    s_status.audio_level = 0;
    s_status.max_audio_peak = 0;
    s_status.vad_speech_frames = 0;
    s_status.afe_output_peak = 0;
    s_status.afe_volume_db = -96;
    ESP_LOGI(TAG, "button listening started");
    return ESP_OK;
}

void app_voice_get_status(app_voice_status_t *status)
{
    if (status == NULL) {
        return;
    }

    *status = s_status;
}

esp_err_t app_voice_get_json(char *buffer, size_t buffer_size)
{
    if (buffer == NULL || buffer_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    int written = snprintf(buffer,
                           buffer_size,
                           "{\"initialized\":%s,\"running\":%s,\"listening\":%s,\"wake_count\":%" PRIu32 ",\"cmd_count\":%" PRIu32 ",\"audio_level\":%" PRIu32 ",\"max_audio_peak\":%" PRIu32 ",\"vad_speech_frames\":%" PRIu32 ",\"afe_output_peak\":%" PRIu32 ",\"afe_volume_db\":%d,\"last_cmd_id\":%d,\"last_text\":\"%s\"}",
                           s_status.initialized ? "true" : "false",
                           s_status.running ? "true" : "false",
                           s_status.listening ? "true" : "false",
                           s_status.wake_count,
                           s_status.cmd_count,
                           s_status.audio_level,
                           s_status.max_audio_peak,
                           s_status.vad_speech_frames,
                           s_status.afe_output_peak,
                           s_status.afe_volume_db,
                           s_status.last_cmd_id,
                           s_status.last_text);
    if (written < 0 || (size_t)written >= buffer_size) {
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}
