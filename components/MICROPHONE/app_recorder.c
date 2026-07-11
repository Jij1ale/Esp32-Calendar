#include "app_recorder.h"

#include "app_microphone.h"
#include "dfplayer.h"

#include <dirent.h>
#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_vfs_fat.h"
#include "wear_levelling.h"

#define APP_REC_MOUNT_PATH "/rec"
#define APP_REC_READ_SAMPLES 128
#define APP_REC_TASK_STACK 6144
#define APP_REC_WRITE_CHUNK 512

static const char *TAG = "RECORDER";

static wl_handle_t s_wl_handle = WL_INVALID_HANDLE;
static bool s_storage_ready = false;
static bool s_recording = false;
static TaskHandle_t s_record_task = NULL;
static FILE *s_record_file = NULL;
static uint16_t s_current_id = 0;
static uint32_t s_pcm_bytes = 0;
static TickType_t s_record_start_tick = 0;
static uint32_t s_live_level = 0;
static int32_t s_live_peak = 0;

static int32_t app_recorder_raw_to_pcm16(int32_t raw)
{
    int32_t sample = raw >> 16;

    if (sample > INT16_MAX) {
        sample = INT16_MAX;
    } else if (sample < INT16_MIN) {
        sample = INT16_MIN;
    }

    return sample;
}

static void app_recorder_write_wav_header(FILE *fp, uint32_t data_bytes)
{
    if (fp == NULL) {
        return;
    }

    uint32_t chunk_size = data_bytes + 36;
    uint32_t byte_rate = APP_MIC_SAMPLE_RATE_HZ * 2;
    uint16_t block_align = 2;
    uint16_t bits = 16;
    uint16_t channels = 1;

    rewind(fp);
    fwrite("RIFF", 1, 4, fp);
    fwrite(&chunk_size, 1, 4, fp);
    fwrite("WAVE", 1, 4, fp);
    fwrite("fmt ", 1, 4, fp);
    uint32_t fmt_size = 16;
    uint16_t audio_format = 1;
    fwrite(&fmt_size, 1, 4, fp);
    fwrite(&audio_format, 1, 2, fp);
    fwrite(&channels, 1, 2, fp);
    uint32_t sample_rate = APP_MIC_SAMPLE_RATE_HZ;
    fwrite(&sample_rate, 1, 4, fp);
    fwrite(&byte_rate, 1, 4, fp);
    fwrite(&block_align, 1, 2, fp);
    fwrite(&bits, 1, 2, fp);
    fwrite("data", 1, 4, fp);
    fwrite(&data_bytes, 1, 4, fp);
}

static esp_err_t app_recorder_next_id(uint16_t *out_id)
{
    app_recorder_item_t items[APP_RECORDER_MAX_ITEMS];
    size_t count = 0;
    uint16_t max_id = 0;

    ESP_RETURN_ON_ERROR(app_recorder_list(items, APP_RECORDER_MAX_ITEMS, &count), TAG, "list failed");

    for (size_t i = 0; i < count; i++) {
        if (items[i].id > max_id) {
            max_id = items[i].id;
        }
    }

    *out_id = (uint16_t)(max_id + 1U);
    return ESP_OK;
}

static esp_err_t app_recorder_build_path(uint16_t id, char *path, size_t path_size)
{
    int written = snprintf(path, path_size, APP_REC_MOUNT_PATH "/%04u.wav", (unsigned)id);
    if (written < 0 || (size_t)written >= path_size) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

static void app_recorder_update_live(const int32_t *raw, size_t count)
{
    uint64_t sum = 0;
    int32_t peak = 0;

    for (size_t i = 0; i < count; i++) {
        int32_t pcm = app_recorder_raw_to_pcm16(raw[i]);
        int32_t abs_pcm = pcm < 0 ? -pcm : pcm;

        sum += (uint32_t)abs_pcm;
        if (abs_pcm > peak) {
            peak = abs_pcm;
        }
    }

    s_live_level = count > 0 ? (uint32_t)(sum / count) : 0;
    s_live_peak = peak;
}

static void app_recorder_task(void *arg)
{
    int32_t raw[APP_REC_READ_SAMPLES];
    int16_t pcm_chunk[APP_REC_WRITE_CHUNK];
    size_t pcm_count = 0;

    (void)arg;

    while (s_recording && s_record_file != NULL) {
        size_t samples_read = 0;
        esp_err_t ret = app_microphone_read_raw(raw,
                                            APP_REC_READ_SAMPLES,
                                            &samples_read,
                                            pdMS_TO_TICKS(200));
        if (ret != ESP_OK || samples_read == 0) {
            if (ret != ESP_ERR_TIMEOUT) {
                vTaskDelay(pdMS_TO_TICKS(20));
            }
            continue;
        }

        app_recorder_update_live(raw, samples_read);

        for (size_t i = 0; i < samples_read && s_recording; i++) {
            pcm_chunk[pcm_count++] = (int16_t)app_recorder_raw_to_pcm16(raw[i]);
            if (pcm_count >= APP_REC_WRITE_CHUNK) {
                size_t written = fwrite(pcm_chunk, sizeof(int16_t), pcm_count, s_record_file);
                if (written != pcm_count) {
                    ESP_LOGW(TAG, "write failed, stop recording");
                    s_recording = false;
                    break;
                }
                s_pcm_bytes += (uint32_t)(written * sizeof(int16_t));
                pcm_count = 0;
            }
        }
    }

    if (pcm_count > 0 && s_record_file != NULL) {
        size_t written = fwrite(pcm_chunk, sizeof(int16_t), pcm_count, s_record_file);
        if (written == pcm_count) {
            s_pcm_bytes += (uint32_t)(written * sizeof(int16_t));
        }
    }

    if (s_record_file != NULL) {
        app_recorder_write_wav_header(s_record_file, s_pcm_bytes);
        fclose(s_record_file);
        s_record_file = NULL;
    }

    s_recording = false;
    s_record_task = NULL;
    ESP_LOGI(TAG, "saved %04u.wav bytes=%" PRIu32, (unsigned)s_current_id, s_pcm_bytes);
    vTaskDelete(NULL);
}

esp_err_t app_recorder_init(void)
{
    if (s_storage_ready) {
        return ESP_OK;
    }

    esp_vfs_fat_mount_config_t mount_config = {
        .format_if_mount_failed = true,
        .max_files = 6,
        .allocation_unit_size = 4096,
    };

    esp_err_t ret = esp_vfs_fat_spiflash_mount_rw_wl(APP_REC_MOUNT_PATH,
                                                     "vfs",
                                                     &mount_config,
                                                     &s_wl_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "mount /rec failed: %s", esp_err_to_name(ret));
        return ret;
    }

    s_storage_ready = true;
    ESP_LOGI(TAG, "storage mounted at %s (ESP32 flash, copy WAV to DFPlayer SD to play)", APP_REC_MOUNT_PATH);
    return ESP_OK;
}

esp_err_t app_recorder_list(app_recorder_item_t *items, size_t max_items, size_t *count)
{
    if (count != NULL) {
        *count = 0;
    }
    if (items == NULL || max_items == 0 || count == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_storage_ready) {
        return ESP_ERR_INVALID_STATE;
    }

    DIR *dir = opendir(APP_REC_MOUNT_PATH);
    if (dir == NULL) {
        return ESP_FAIL;
    }

    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL && *count < max_items) {
        unsigned id = 0;
        if (sscanf(entry->d_name, "%4u.wav", &id) != 1 || id == 0) {
            continue;
        }

        char path[64];
        if (app_recorder_build_path((uint16_t)id, path, sizeof(path)) != ESP_OK) {
            continue;
        }

        struct stat st;
        if (stat(path, &st) != 0 || st.st_size <= 44) {
            continue;
        }

        app_recorder_item_t *item = &items[*count];
        item->id = (uint16_t)id;
        snprintf(item->name, sizeof(item->name), "录音%u", (unsigned)id);
        uint32_t data_bytes = (uint32_t)st.st_size - 44U;
        item->duration_ms = data_bytes / (APP_MIC_SAMPLE_RATE_HZ * 2U / 1000U);
        (*count)++;
    }

    closedir(dir);

    for (size_t i = 0; i + 1 < *count; i++) {
        for (size_t j = i + 1; j < *count; j++) {
            if (items[j].id < items[i].id) {
                app_recorder_item_t tmp = items[i];
                items[i] = items[j];
                items[j] = tmp;
            }
        }
    }

    return ESP_OK;
}

esp_err_t app_recorder_start(void)
{
    if (s_recording) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!s_storage_ready) {
        ESP_RETURN_ON_ERROR(app_recorder_init(), TAG, "init storage");
    }

    esp_err_t ret = app_microphone_start();
    if (ret != ESP_OK) {
        return ret;
    }

    uint16_t id = 0;
    ESP_RETURN_ON_ERROR(app_recorder_next_id(&id), TAG, "next id");

    char path[64];
    ESP_RETURN_ON_ERROR(app_recorder_build_path(id, path, sizeof(path)), TAG, "build path");

    FILE *fp = fopen(path, "wb");
    if (fp == NULL) {
        return ESP_FAIL;
    }

    app_recorder_write_wav_header(fp, 0);

    s_current_id = id;
    s_pcm_bytes = 0;
    s_live_level = 0;
    s_live_peak = 0;
    s_record_file = fp;
    s_recording = true;
    s_record_start_tick = xTaskGetTickCount();
    app_microphone_pause_monitor(true);

    BaseType_t ok = xTaskCreate(app_recorder_task,
                                "rec_save",
                                APP_REC_TASK_STACK,
                                NULL,
                                5,
                                &s_record_task);
    if (ok != pdPASS) {
        s_recording = false;
        fclose(fp);
        s_record_file = NULL;
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "recording -> %s", path);
    return ESP_OK;
}

esp_err_t app_recorder_stop(void)
{
    if (!s_recording) {
        return ESP_OK;
    }

    s_recording = false;
    app_microphone_pause_monitor(false);

    for (int i = 0; i < 100 && s_record_task != NULL; i++) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }

    return ESP_OK;
}

bool app_recorder_is_recording(void)
{
    return s_recording;
}

uint32_t app_recorder_elapsed_ms(void)
{
    if (!s_recording || s_record_start_tick == 0) {
        return 0;
    }

    return (uint32_t)((xTaskGetTickCount() - s_record_start_tick) * portTICK_PERIOD_MS);
}

esp_err_t app_recorder_delete(uint16_t id)
{
    if (s_recording) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!s_storage_ready) {
        return ESP_ERR_INVALID_STATE;
    }

    char path[64];
    ESP_RETURN_ON_ERROR(app_recorder_build_path(id, path, sizeof(path)), TAG, "build path");

    if (remove(path) != 0) {
        return ESP_FAIL;
    }

    return ESP_OK;
}

esp_err_t app_recorder_play(uint16_t id)
{
    if (id == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    (void)dfplayer_stop();
    vTaskDelay(pdMS_TO_TICKS(120));
    return dfplayer_play_track(id);
}

esp_err_t app_recorder_get_live_level(uint32_t *level, int32_t *peak)
{
    if (level != NULL) {
        *level = s_live_level;
    }
    if (peak != NULL) {
        *peak = s_live_peak;
    }
    return ESP_OK;
}
