#include "app_bluetooth.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app_control.h"
#include "app_security.h"
#include "app_smoke.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "clock.h"
#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_check.h"
#include "esp_gap_ble_api.h"
#include "esp_gatts_api.h"
#include "esp_log.h"
#include "esp_gatt_common_api.h"
#include "nvs_flash.h"
#include "ui_clock.h"

#define APP_BLE_PROFILE_APP_ID      0
#define APP_BLE_CONN_ID_INVALID     0xFFFF
#define APP_BLE_SERVICE_UUID        0x00FF
#define APP_BLE_STATUS_CHAR_UUID    0xFF01
#define APP_BLE_COMMAND_CHAR_UUID   0xFF02
#define APP_BLE_VOICE_CHAR_UUID     0xFF03
#define APP_BLE_HANDLE_COUNT        8
#define APP_BLE_COMMAND_TASK_STACK  4096
#define APP_BLE_STATUS_JSON_MAX_LEN 1024
#define APP_BLE_ALARMS_JSON_MAX_LEN 512
#define APP_BLE_COMMAND_RESPONSE_JSON_MAX_LEN 256
#define APP_BLE_LOCAL_MTU           512

static const char *TAG = "APP_BLE";
static bool g_ble_initialized;
static uint16_t g_gatts_if = ESP_GATT_IF_NONE;
static uint16_t g_conn_id = APP_BLE_CONN_ID_INVALID;
static uint16_t g_service_handle;
static uint16_t g_status_char_handle;
static uint16_t g_command_char_handle;
static uint16_t g_voice_char_handle;
static bool g_voice_notify_enabled;
static char g_ble_status_json[APP_BLE_STATUS_JSON_MAX_LEN];
static char g_ble_alarms_json[APP_BLE_ALARMS_JSON_MAX_LEN];
static esp_attr_control_t g_char_control = {
    .auto_rsp = ESP_GATT_RSP_BY_APP,
};
static esp_attr_control_t g_auto_control = {
    .auto_rsp = ESP_GATT_AUTO_RSP,
};

bool app_bluetooth_is_connected(void)
{
    return g_conn_id != APP_BLE_CONN_ID_INVALID && g_voice_notify_enabled;
}

esp_err_t app_bluetooth_send_voice_packet(const uint8_t *data, size_t length)
{
    if (data == NULL || length == 0 || length > 500) return ESP_ERR_INVALID_ARG;
    if (!app_bluetooth_is_connected() || g_gatts_if == ESP_GATT_IF_NONE) return ESP_ERR_INVALID_STATE;
    return esp_ble_gatts_send_indicate(g_gatts_if, g_conn_id, g_voice_char_handle,
                                       (uint16_t)length, (uint8_t *)data, false);
}

static esp_ble_adv_params_t g_adv_params = {
    .adv_int_min = 0x20,
    .adv_int_max = 0x40,
    .adv_type = ADV_TYPE_IND,
    .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
    .channel_map = ADV_CHNL_ALL,
    .adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
};

static uint8_t g_adv_raw_data[] = {
    0x02, ESP_BLE_AD_TYPE_FLAG, ESP_BLE_ADV_FLAG_GEN_DISC | ESP_BLE_ADV_FLAG_BREDR_NOT_SPT,
    0x11, ESP_BLE_AD_TYPE_NAME_CMPL,
    'E', 'S', 'P', '3', '2', 'S', '3', '-', 'H', 'a', 'r', 'd', 'w', 'a', 'r', 'e',
};

static esp_err_t app_ble_init_nvs(void)
{
    esp_err_t ret = nvs_flash_init();

    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_RETURN_ON_ERROR(nvs_flash_erase(), TAG, "erase nvs failed");
        ret = nvs_flash_init();
    }

    return ret;
}

static void app_ble_set_connected(bool connected)
{
    ui_clock_data_t data;

    ui_clock_get_data(&data);
    data.bluetooth_connected = connected;
    ui_clock_set_data(&data);
}

static void app_ble_gap_cb(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param)
{
    switch (event) {
    case ESP_GAP_BLE_ADV_DATA_RAW_SET_COMPLETE_EVT:
        if (param->adv_data_raw_cmpl.status == ESP_BT_STATUS_SUCCESS) {
            ESP_LOGI(TAG, "raw advertising data configured");
            esp_ble_gap_start_advertising(&g_adv_params);
        } else {
            ESP_LOGE(TAG, "raw advertising data config failed: status=%d", param->adv_data_raw_cmpl.status);
        }
        break;

    case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
        if (param->adv_start_cmpl.status == ESP_BT_STATUS_SUCCESS) {
            ESP_LOGI(TAG, "BLE advertising started: name=%s", APP_BLE_DEVICE_NAME);
        } else {
            ESP_LOGE(TAG, "BLE advertising start failed: status=%d", param->adv_start_cmpl.status);
        }
        break;

    case ESP_GAP_BLE_ADV_STOP_COMPLETE_EVT:
        ESP_LOGI(TAG, "BLE advertising stopped: status=%d", param->adv_stop_cmpl.status);
        break;

    default:
        break;
    }
}

static esp_err_t app_ble_get_status_json(char *buffer, size_t buffer_size)
{
    ui_clock_data_t data;
    unsigned year = 2026;
    unsigned month = 1;
    unsigned day = 1;
    char *alarms_json = g_ble_alarms_json;
    size_t alarms_used = 0;

    if (buffer == NULL || buffer_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    ui_clock_get_data(&data);
    clock_alarm_get(&data.alarm_hour, &data.alarm_minute, &data.alarm_enabled);
    (void)sscanf(data.date_text, "%u-%u-%u", &year, &month, &day);

    app_security_status_t security;
    app_smoke_status_t smoke;
    app_security_get_status(&security);
    app_smoke_get_status(&smoke);
    bool magnet_present = app_security_magnet_is_present();

    alarms_used = (size_t)snprintf(alarms_json, APP_BLE_ALARMS_JSON_MAX_LEN, "[");
    for (uint8_t i = 0; i < CLOCK_ALARM_MAX && alarms_used < APP_BLE_ALARMS_JSON_MAX_LEN; i++) {
        uint8_t hour = 0;
        uint8_t minute = 0;
        bool enabled = false;
        uint16_t track = clock_alarm_get_track_at(i);
        clock_alarm_get_at(i, &hour, &minute, &enabled);
        int item_written = snprintf(alarms_json + alarms_used,
                                    APP_BLE_ALARMS_JSON_MAX_LEN - alarms_used,
                                    "%s{\"i\":%u,\"e\":%s,\"h\":%u,\"m\":%u,\"t\":%u}",
                                    i == 0 ? "" : ",",
                                    i,
                                    enabled ? "true" : "false",
                                    hour,
                                    minute,
                                    track);
        if (item_written < 0 || (size_t)item_written >= APP_BLE_ALARMS_JSON_MAX_LEN - alarms_used) {
            return ESP_ERR_NO_MEM;
        }
        alarms_used += (size_t)item_written;
    }
    if (alarms_used + 2 > APP_BLE_ALARMS_JSON_MAX_LEN) {
        return ESP_ERR_NO_MEM;
    }
    snprintf(alarms_json + alarms_used, APP_BLE_ALARMS_JSON_MAX_LEN - alarms_used, "]");

    int written = snprintf(buffer,
                           buffer_size,
                           "{\"ok\":true,"
                           "\"security\":{\"unlocked\":%s,\"magnet_present\":%s},"
                           "\"temperature_c\":%d,"
                           "\"humidity_percent\":%u,"
                           "\"time\":{\"year\":%u,\"month\":%u,\"day\":%u,\"hour\":%u,\"minute\":%u,\"second\":%u,\"use_24h\":%s},"
                           "\"alarms\":%s,"
                           "\"smoke\":{\"alarm_active\":%s,\"raw\":%u,\"filtered\":%u,\"threshold\":%u}"
                           "}",
                           security.user_unlocked ? "true" : "false",
                           magnet_present ? "true" : "false",
                           data.temperature,
                           data.humidity,
                           year,
                           month,
                           day,
                           data.hour,
                           data.minute,
                           data.second,
                           data.use_24h ? "true" : "false",
                           alarms_json,
                           smoke.alarm_active ? "true" : "false",
                           smoke.raw,
                           smoke.filtered,
                           smoke.threshold);

    if (written < 0 || (size_t)written >= buffer_size) {
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}
static void app_ble_send_read_response(esp_gatt_if_t gatts_if,
                                       esp_ble_gatts_cb_param_t *param,
                                       const char *text)
{
    esp_gatt_rsp_t rsp;
    size_t total = text != NULL ? strlen(text) : 0;
    size_t offset = (size_t)param->read.offset;
    size_t remaining = offset < total ? total - offset : 0;
    size_t len = remaining;

    if (len > ESP_GATT_MAX_ATTR_LEN) {
        len = ESP_GATT_MAX_ATTR_LEN;
    }

    memset(&rsp, 0, sizeof(rsp));
    rsp.attr_value.handle = param->read.handle;
    rsp.attr_value.offset = (uint16_t)offset;
    rsp.attr_value.len = (uint16_t)len;
    if (len > 0) {
        memcpy(rsp.attr_value.value, text + offset, len);
    }

    esp_ble_gatts_send_response(gatts_if,
                                param->read.conn_id,
                                param->read.trans_id,
                                ESP_GATT_OK,
                                &rsp);
}

static void app_ble_command_task(void *arg)
{
    char *command = (char *)arg;
    char response[APP_BLE_COMMAND_RESPONSE_JSON_MAX_LEN];

    if (command == NULL) {
        vTaskDelete(NULL);
        return;
    }

    if (app_control_handle_command_json(command, response, sizeof(response)) != ESP_OK) {
        snprintf(response, sizeof(response), "{\"ok\":false}");
    }

    ESP_LOGI(TAG, "BLE command processed: %s -> %s", command, response);
    free(command);
    vTaskDelete(NULL);
}
static void app_ble_gatts_cb(esp_gatts_cb_event_t event,
                             esp_gatt_if_t gatts_if,
                             esp_ble_gatts_cb_param_t *param)
{
    switch (event) {
    case ESP_GATTS_REG_EVT: {
        g_gatts_if = gatts_if;
        esp_gatt_srvc_id_t service_id = {
            .is_primary = true,
            .id = {
                .inst_id = 0,
                .uuid = {
                    .len = ESP_UUID_LEN_16,
                    .uuid.uuid16 = APP_BLE_SERVICE_UUID,
                },
            },
        };

        esp_ble_gap_set_device_name(APP_BLE_DEVICE_NAME);
        esp_ble_gap_config_adv_data_raw(g_adv_raw_data, sizeof(g_adv_raw_data));
        esp_ble_gatts_create_service(gatts_if, &service_id, APP_BLE_HANDLE_COUNT);
        break;
    }

    case ESP_GATTS_CREATE_EVT: {
        g_service_handle = param->create.service_handle;
        esp_ble_gatts_start_service(g_service_handle);

        esp_bt_uuid_t status_uuid = {
            .len = ESP_UUID_LEN_16,
            .uuid.uuid16 = APP_BLE_STATUS_CHAR_UUID,
        };
        esp_attr_value_t status_value = {
            .attr_max_len = APP_BLE_STATUS_JSON_MAX_LEN,
            .attr_len = 2,
            .attr_value = (uint8_t *)"{}",
        };
        esp_ble_gatts_add_char(g_service_handle,
                               &status_uuid,
                               ESP_GATT_PERM_READ,
                               ESP_GATT_CHAR_PROP_BIT_READ,
                               &status_value,
                               &g_char_control);
        break;
    }

    case ESP_GATTS_ADD_CHAR_EVT:
        if (param->add_char.char_uuid.uuid.uuid16 == APP_BLE_STATUS_CHAR_UUID) {
            g_status_char_handle = param->add_char.attr_handle;

            esp_bt_uuid_t command_uuid = {
                .len = ESP_UUID_LEN_16,
                .uuid.uuid16 = APP_BLE_COMMAND_CHAR_UUID,
            };
            esp_attr_value_t command_value = {
                .attr_max_len = APP_CONTROL_COMMAND_JSON_MAX_LEN,
                .attr_len = 0,
                .attr_value = NULL,
            };
            esp_ble_gatts_add_char(g_service_handle,
                                   &command_uuid,
                                   ESP_GATT_PERM_WRITE,
                                   ESP_GATT_CHAR_PROP_BIT_WRITE,
                                   &command_value,
                                   &g_char_control);
        } else if (param->add_char.char_uuid.uuid.uuid16 == APP_BLE_COMMAND_CHAR_UUID) {
            g_command_char_handle = param->add_char.attr_handle;
            esp_bt_uuid_t voice_uuid = {
                .len = ESP_UUID_LEN_16,
                .uuid.uuid16 = APP_BLE_VOICE_CHAR_UUID,
            };
            esp_attr_value_t voice_value = {
                .attr_max_len = 500,
                .attr_len = 0,
                .attr_value = NULL,
            };
            esp_ble_gatts_add_char(g_service_handle, &voice_uuid, ESP_GATT_PERM_READ,
                                   ESP_GATT_CHAR_PROP_BIT_NOTIFY, &voice_value, &g_char_control);
        } else if (param->add_char.char_uuid.uuid.uuid16 == APP_BLE_VOICE_CHAR_UUID) {
            g_voice_char_handle = param->add_char.attr_handle;
            esp_bt_uuid_t ccc_uuid = {
                .len = ESP_UUID_LEN_16,
                .uuid.uuid16 = ESP_GATT_UUID_CHAR_CLIENT_CONFIG,
            };
            uint8_t ccc_value[2] = {0, 0};
            esp_attr_value_t ccc = {
                .attr_max_len = sizeof(ccc_value),
                .attr_len = sizeof(ccc_value),
                .attr_value = ccc_value,
            };
            esp_ble_gatts_add_char_descr(g_service_handle, &ccc_uuid,
                                         ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE,
                                         &ccc, &g_auto_control);
            ESP_LOGI(TAG,
                     "BLE service ready: service=0x%04x status=0x%04x command=0x%04x voice=0x%04x",
                     g_service_handle,
                     g_status_char_handle,
                     g_command_char_handle,
                     g_voice_char_handle);
        }
        break;

    case ESP_GATTS_CONNECT_EVT:
        g_conn_id = param->connect.conn_id;
        g_voice_notify_enabled = false;
        app_ble_set_connected(true);
        ESP_LOGI(TAG, "BLE connected, conn_id=%d", g_conn_id);
        break;

    case ESP_GATTS_DISCONNECT_EVT:
        g_conn_id = APP_BLE_CONN_ID_INVALID;
        g_voice_notify_enabled = false;
        app_ble_set_connected(false);
        ESP_LOGI(TAG, "BLE disconnected");
        esp_ble_gap_start_advertising(&g_adv_params);
        break;

    case ESP_GATTS_READ_EVT:
        if (param->read.handle == g_status_char_handle) {
            if (app_ble_get_status_json(g_ble_status_json, sizeof(g_ble_status_json)) != ESP_OK) {
                snprintf(g_ble_status_json, sizeof(g_ble_status_json), "{\"ok\":false}");
            }
            app_ble_send_read_response(gatts_if, param, g_ble_status_json);
        } else {
            app_ble_send_read_response(gatts_if, param, "{}");
        }
        break;

    case ESP_GATTS_WRITE_EVT:
        if (param->write.handle != g_command_char_handle && param->write.len == 2) {
            uint16_t ccc = (uint16_t)param->write.value[0] | ((uint16_t)param->write.value[1] << 8);
            g_voice_notify_enabled = (ccc & 0x0001U) != 0;
            ESP_LOGI(TAG, "voice notifications %s", g_voice_notify_enabled ? "enabled" : "disabled");
            break;
        }
        if (param->write.handle == g_command_char_handle) {
            size_t len = param->write.len;
            if (len >= APP_CONTROL_COMMAND_JSON_MAX_LEN) {
                len = APP_CONTROL_COMMAND_JSON_MAX_LEN - 1;
            }

            char *command = (char *)malloc(len + 1);
            if (command != NULL) {
                memcpy(command, param->write.value, len);
                command[len] = '\0';
            }

            if (param->write.need_rsp) {
                esp_ble_gatts_send_response(gatts_if,
                                            param->write.conn_id,
                                            param->write.trans_id,
                                            ESP_GATT_OK,
                                            NULL);
            }

            if (command == NULL) {
                ESP_LOGE(TAG, "BLE command allocation failed");
                break;
            }

            if (xTaskCreate(app_ble_command_task,
                            "ble_cmd",
                            APP_BLE_COMMAND_TASK_STACK,
                            command,
                            tskIDLE_PRIORITY + 1,
                            NULL) != pdPASS) {
                ESP_LOGE(TAG, "BLE command task create failed");
                free(command);
                break;
            }

            ESP_LOGI(TAG, "BLE command queued, len=%u", (unsigned)len);
        }
        break;

    default:
        break;
    }
}

esp_err_t app_bluetooth_init_ble(void)
{
    if (g_ble_initialized) {
        return ESP_OK;
    }

    ESP_RETURN_ON_ERROR(app_ble_init_nvs(), TAG, "init nvs failed");

    esp_err_t release_ret = esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT);
    if (release_ret != ESP_OK && release_ret != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "release classic bt memory skipped: %s", esp_err_to_name(release_ret));
    }

    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    ESP_RETURN_ON_ERROR(esp_bt_controller_init(&bt_cfg), TAG, "init bt controller failed");
    ESP_RETURN_ON_ERROR(esp_bt_controller_enable(ESP_BT_MODE_BLE), TAG, "enable ble controller failed");
    ESP_RETURN_ON_ERROR(esp_bluedroid_init(), TAG, "init bluedroid failed");
    ESP_RETURN_ON_ERROR(esp_bluedroid_enable(), TAG, "enable bluedroid failed");
    esp_err_t mtu_ret = esp_ble_gatt_set_local_mtu(APP_BLE_LOCAL_MTU);
    if (mtu_ret != ESP_OK) {
        ESP_LOGW(TAG, "set local mtu failed: %s", esp_err_to_name(mtu_ret));
    }
    esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_DEFAULT, ESP_PWR_LVL_P9);
    esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_ADV, ESP_PWR_LVL_P9);
    ESP_RETURN_ON_ERROR(esp_ble_gap_register_callback(app_ble_gap_cb), TAG, "register gap callback failed");
    ESP_RETURN_ON_ERROR(esp_ble_gatts_register_callback(app_ble_gatts_cb), TAG, "register gatts callback failed");
    ESP_RETURN_ON_ERROR(esp_ble_gatts_app_register(APP_BLE_PROFILE_APP_ID), TAG, "register gatts app failed");

    g_ble_initialized = true;
    return ESP_OK;
}
