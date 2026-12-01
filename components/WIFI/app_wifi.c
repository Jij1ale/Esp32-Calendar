#include "app_wifi.h"
#include "app_weather.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_check.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "ui_clock.h"

static const char *TAG = "APP_WIFI";
static bool g_wifi_initialized;
static bool g_wifi_initializing;
static esp_netif_t *g_sta_netif;
static bool g_sta_connected;
/* While scanning / manual connect setup, do not auto-reconnect from DISCONNECTED. */
static volatile bool g_suppress_auto_reconnect;
static uint32_t g_reconnect_delay_ms = 1000;
static TickType_t g_next_reconnect_tick;

static esp_err_t app_wifi_init_nvs(void)
{
    esp_err_t ret = nvs_flash_init();

    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_RETURN_ON_ERROR(nvs_flash_erase(), TAG, "erase nvs failed");
        ret = nvs_flash_init();
    }

    return ret;
}

static void app_wifi_set_ui_connected(bool connected)
{
    ui_clock_data_t data;

    ui_clock_get_data(&data);
    g_sta_connected = connected;
    data.wifi_connected = connected;
    ui_clock_set_data_silent(&data);
}

static void app_wifi_try_auto_reconnect(uint8_t reason)
{
    wifi_config_t saved = {0};
    TickType_t now;

    if (g_suppress_auto_reconnect) {
        return;
    }
    if (esp_wifi_get_config(WIFI_IF_STA, &saved) != ESP_OK || saved.sta.ssid[0] == '\0') {
        return;
    }

    /* reason 201 = NO_AP_FOUND: back off hard so scan can run. */
    if (reason == WIFI_REASON_NO_AP_FOUND ||
        reason == WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY ||
        reason == WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD ||
        reason == WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD ||
        reason == WIFI_REASON_AUTH_FAIL ||
        reason == WIFI_REASON_HANDSHAKE_TIMEOUT) {
        if (g_reconnect_delay_ms < 5000) {
            g_reconnect_delay_ms = 5000;
        } else if (g_reconnect_delay_ms < 30000) {
            g_reconnect_delay_ms *= 2;
        }
    } else if (g_reconnect_delay_ms < 2000) {
        g_reconnect_delay_ms = 2000;
    }

    now = xTaskGetTickCount();
    if (now < g_next_reconnect_tick) {
        ESP_LOGW(TAG, "skip reconnect (backoff), reason=%u ssid=%s",
                 (unsigned)reason,
                 (const char *)saved.sta.ssid);
        return;
    }
    g_next_reconnect_tick = now + pdMS_TO_TICKS(g_reconnect_delay_ms);

    ESP_LOGI(TAG, "auto-reconnect ssid=%s delay_next=%ums reason=%u",
             (const char *)saved.sta.ssid,
             (unsigned)g_reconnect_delay_ms,
             (unsigned)reason);
    (void)esp_wifi_connect();
}

static void app_wifi_event_handler(void *arg,
                                   esp_event_base_t event_base,
                                   int32_t event_id,
                                   void *event_data)
{
    (void)arg;
    (void)event_base;

#if APP_WIFI_ENABLE_SOFTAP
    if (event_id == WIFI_EVENT_AP_STACONNECTED) {
        const wifi_event_ap_staconnected_t *event = (const wifi_event_ap_staconnected_t *)event_data;
        ESP_LOGI(TAG, "station connected, aid=%d", event->aid);
    } else if (event_id == WIFI_EVENT_AP_STADISCONNECTED) {
        const wifi_event_ap_stadisconnected_t *event = (const wifi_event_ap_stadisconnected_t *)event_data;
        ESP_LOGI(TAG, "station disconnected, aid=%d", event->aid);
    } else
#endif
    if (event_id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *disc =
            (const wifi_event_sta_disconnected_t *)event_data;
        uint8_t reason = disc != NULL ? disc->reason : 0;
        ESP_LOGW(TAG, "STA disconnected reason=%u suppress=%d",
                 (unsigned)reason,
                 (int)g_suppress_auto_reconnect);
        app_wifi_set_ui_connected(false);
        app_wifi_try_auto_reconnect(reason);
    } else if (event_id == WIFI_EVENT_SCAN_DONE) {
        ESP_LOGI(TAG, "WIFI_EVENT_SCAN_DONE");
    }
}

static void app_wifi_weather_fetch_task(void *arg)
{
    (void)arg;
    esp_err_t ret = app_weather_fetch_now();
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "weather fetch after WiFi connect failed: %s", esp_err_to_name(ret));
    }
    vTaskDelete(NULL);
}

static void app_wifi_ip_event_handler(void *arg,
                                      esp_event_base_t event_base,
                                      int32_t event_id,
                                      void *event_data)
{
    (void)arg;
    (void)event_base;

    if (event_id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *event = (const ip_event_got_ip_t *)event_data;
        g_reconnect_delay_ms = 1000;
        g_next_reconnect_tick = 0;
        app_wifi_set_ui_connected(true);
        ESP_LOGI(TAG, "STA got IP: " IPSTR, IP2STR(&event->ip_info.ip));
        /* HTTPS/TLS needs a large stack; 4KB overflows in mbedtls. */
        BaseType_t ok = xTaskCreate(app_wifi_weather_fetch_task,
                                    "weather_fetch",
                                    12288,
                                    NULL,
                                    5,
                                    NULL);
        if (ok != pdPASS) {
            ESP_LOGW(TAG, "weather_fetch task create failed");
        }
    }
}

esp_err_t app_wifi_init(void)
{
    if (g_wifi_initialized) {
        return ESP_OK;
    }
    if (g_wifi_initializing) {
        return ESP_ERR_INVALID_STATE;
    }
    g_wifi_initializing = true;

    ESP_LOGI(TAG,
             "wifi init begin: internal=%u largest=%u",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));

    esp_err_t ret = app_wifi_init_nvs();
    if (ret != ESP_OK) {
        g_wifi_initializing = false;
        return ret;
    }
    ret = esp_netif_init();
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        g_wifi_initializing = false;
        return ret;
    }

    ret = esp_event_loop_create_default();
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        g_wifi_initializing = false;
        return ret;
    }

#if APP_WIFI_ENABLE_SOFTAP
    esp_netif_t *ap_netif = esp_netif_create_default_wifi_ap();
    if (ap_netif == NULL) {
        g_wifi_initializing = false;
        return ESP_FAIL;
    }
#endif

    if (g_sta_netif == NULL) {
        g_sta_netif = esp_netif_create_default_wifi_sta();
    }
    if (g_sta_netif == NULL) {
        g_wifi_initializing = false;
        return ESP_FAIL;
    }

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    /* Lower static buffers — BLE coexistence + LVGL leave little internal RAM. */
    cfg.static_rx_buf_num = 6;
    cfg.dynamic_rx_buf_num = 16;
    if (cfg.static_tx_buf_num > 8) {
        cfg.static_tx_buf_num = 8;
    }
    if (cfg.cache_tx_buf_num > 16) {
        cfg.cache_tx_buf_num = 16;
    }
    if (cfg.rx_mgmt_buf_num > 4) {
        cfg.rx_mgmt_buf_num = 4;
    }
    /* mgmt_sbuf_num minimum is 6 per ESP-IDF. */
    if (cfg.mgmt_sbuf_num > 8) {
        cfg.mgmt_sbuf_num = 8;
    }
    if (cfg.mgmt_sbuf_num < 6) {
        cfg.mgmt_sbuf_num = 6;
    }

    ret = esp_wifi_init(&cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "init wifi failed: %s (internal=%u largest=%u)",
                 esp_err_to_name(ret),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
        esp_err_t deinit_ret = esp_wifi_deinit();
        if (deinit_ret != ESP_OK && deinit_ret != ESP_ERR_WIFI_NOT_INIT) {
            ESP_LOGW(TAG, "rollback wifi driver failed: %s", esp_err_to_name(deinit_ret));
        }
        esp_netif_destroy_default_wifi(g_sta_netif);
        g_sta_netif = NULL;
        g_wifi_initializing = false;
        return ret;
    }

    ret = esp_event_handler_instance_register(WIFI_EVENT,
                                              ESP_EVENT_ANY_ID,
                                              app_wifi_event_handler,
                                              NULL,
                                              NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "register wifi event failed: %s", esp_err_to_name(ret));
        goto fail_wifi;
    }
    ret = esp_event_handler_instance_register(IP_EVENT,
                                              IP_EVENT_STA_GOT_IP,
                                              app_wifi_ip_event_handler,
                                              NULL,
                                              NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "register ip event failed: %s", esp_err_to_name(ret));
        goto fail_wifi;
    }

#if APP_WIFI_ENABLE_SOFTAP
    wifi_config_t wifi_config = {
        .ap = {
            .ssid = APP_WIFI_AP_SSID,
            .ssid_len = strlen(APP_WIFI_AP_SSID),
            .channel = APP_WIFI_AP_CHANNEL,
            .password = APP_WIFI_AP_PASSWORD,
            .max_connection = APP_WIFI_AP_MAX_CONN,
            .authmode = WIFI_AUTH_WPA2_PSK,
            .pmf_cfg = {
                .required = false,
            },
        },
    };

    if (strlen(APP_WIFI_AP_PASSWORD) == 0) {
        wifi_config.ap.authmode = WIFI_AUTH_OPEN;
    }

    ret = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (ret != ESP_OK) {
        goto fail_wifi;
    }
    ret = esp_wifi_set_config(WIFI_IF_AP, &wifi_config);
    if (ret != ESP_OK) {
        goto fail_wifi;
    }
#else
    ret = esp_wifi_set_mode(WIFI_MODE_STA);
    if (ret != ESP_OK) {
        goto fail_wifi;
    }
#endif
    ret = esp_wifi_start();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "esp_wifi_start failed: %s", esp_err_to_name(ret));
        goto fail_wifi;
    }

    /* Reconnect to last NVS-saved STA credentials after power-up. */
    wifi_config_t saved = {0};
    if (esp_wifi_get_config(WIFI_IF_STA, &saved) == ESP_OK && saved.sta.ssid[0] != '\0') {
        esp_err_t cret = esp_wifi_connect();
        ESP_LOGI(TAG, "auto-connect saved ssid=%s ret=%s",
                 (const char *)saved.sta.ssid,
                 esp_err_to_name(cret));
    } else {
        ESP_LOGI(TAG, "no saved STA credentials");
    }

    g_wifi_initialized = true;
    g_wifi_initializing = false;
#if APP_WIFI_ENABLE_SOFTAP
    ESP_LOGI(TAG,
             "SoftAP+STA started: ssid=%s password=%s channel=%d",
             APP_WIFI_AP_SSID,
             APP_WIFI_AP_PASSWORD,
             APP_WIFI_AP_CHANNEL);
#else
    ESP_LOGI(TAG, "WiFi STA ready (SoftAP disabled)");
#endif
    ESP_LOGI(TAG,
             "wifi init done: internal=%u largest=%u",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    return ESP_OK;

fail_wifi:
    ESP_LOGE(TAG, "wifi init aborted: %s", esp_err_to_name(ret));
    (void)esp_wifi_deinit();
    if (g_sta_netif != NULL) {
        esp_netif_destroy_default_wifi(g_sta_netif);
        g_sta_netif = NULL;
    }
    g_wifi_initializing = false;
    return ret;
}

esp_err_t app_wifi_connect_sta(const char *ssid, const char *password)
{
    wifi_config_t wifi_config = {0};

    if (ssid == NULL || ssid[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }

    ESP_RETURN_ON_ERROR(app_wifi_init(), TAG, "init wifi failed");

    g_suppress_auto_reconnect = true;
    (void)esp_wifi_disconnect();
    vTaskDelay(pdMS_TO_TICKS(150));

    snprintf((char *)wifi_config.sta.ssid, sizeof(wifi_config.sta.ssid), "%s", ssid);
    if (password != NULL) {
        snprintf((char *)wifi_config.sta.password, sizeof(wifi_config.sta.password), "%s", password);
    }

    wifi_config.sta.threshold.authmode = WIFI_AUTH_OPEN;
    wifi_config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;

    esp_err_t ret = esp_wifi_set_config(WIFI_IF_STA, &wifi_config);
    if (ret != ESP_OK) {
        g_suppress_auto_reconnect = false;
        ESP_LOGE(TAG, "set sta config failed: %s", esp_err_to_name(ret));
        return ret;
    }

    g_reconnect_delay_ms = 1000;
    g_next_reconnect_tick = 0;
    ret = esp_wifi_connect();
    g_suppress_auto_reconnect = false;
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "connect sta failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "STA connecting: ssid=%s", ssid);
    return ESP_OK;
}

esp_err_t app_wifi_scan(app_wifi_ap_record_t *records, uint16_t max_records, uint16_t *count)
{
    uint16_t ap_count = APP_WIFI_SCAN_MAX_AP;
    wifi_ap_record_t *ap_records = NULL;
    wifi_config_t saved = {0};
    wifi_config_t empty = {0};
    bool had_ssid = false;
    esp_err_t ret = ESP_OK;
    wifi_scan_config_t scan_config = {
        .ssid = NULL,
        .bssid = NULL,
        .channel = 0,
        .show_hidden = true,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
        .scan_time = {
            .active = {
                .min = 120,
                .max = 300,
            },
        },
    };

    if (records == NULL || count == NULL || max_records == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    if (max_records < ap_count) {
        ap_count = max_records;
    }

    ap_records = (wifi_ap_record_t *)heap_caps_calloc(ap_count,
                                                      sizeof(wifi_ap_record_t),
                                                      MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (ap_records == NULL) {
        ap_records = (wifi_ap_record_t *)calloc(ap_count, sizeof(wifi_ap_record_t));
    }
    if (ap_records == NULL) {
        return ESP_ERR_NO_MEM;
    }

    ret = app_wifi_init();
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "scan aborted, wifi init: %s", esp_err_to_name(ret));
        *count = 0;
        free(ap_records);
        return ret;
    }

    /*
     * Connecting STA blocks scan (ESP_ERR_WIFI_STATE).
     * Clear STA config temporarily so disconnect cannot immediately reconnect.
     */
    g_suppress_auto_reconnect = true;
    (void)esp_wifi_scan_stop();
    if (esp_wifi_get_config(WIFI_IF_STA, &saved) == ESP_OK && saved.sta.ssid[0] != '\0') {
        had_ssid = true;
    }
    (void)esp_wifi_set_config(WIFI_IF_STA, &empty);
    (void)esp_wifi_disconnect();
    vTaskDelay(pdMS_TO_TICKS(500));

    for (int attempt = 0; attempt < 5; attempt++) {
        ret = esp_wifi_scan_start(&scan_config, true);
        if (ret == ESP_OK) {
            break;
        }
        ESP_LOGW(TAG, "scan_start attempt %d failed: %s", attempt + 1, esp_err_to_name(ret));
        if (ret == ESP_ERR_WIFI_STATE || ret == ESP_ERR_WIFI_CONN) {
            (void)esp_wifi_disconnect();
            vTaskDelay(pdMS_TO_TICKS(400));
            continue;
        }
        break;
    }

    if (ret == ESP_OK) {
        ret = esp_wifi_scan_get_ap_records(&ap_count, ap_records);
    }

    /* Restore credentials; do not auto-connect after scan — user may pick another AP. */
    if (had_ssid) {
        (void)esp_wifi_set_config(WIFI_IF_STA, &saved);
    }
    g_suppress_auto_reconnect = false;

    if (ret == ESP_OK) {
        for (uint16_t i = 0; i < ap_count; i++) {
            snprintf(records[i].ssid, sizeof(records[i].ssid), "%s", (const char *)ap_records[i].ssid);
            records[i].rssi = ap_records[i].rssi;
            records[i].authmode = ap_records[i].authmode;
        }
        *count = ap_count;
        ESP_LOGI(TAG, "scan done, ap_count=%u", (unsigned)ap_count);
    } else {
        *count = 0;
        ESP_LOGW(TAG, "scan failed: %s", esp_err_to_name(ret));
    }

    free(ap_records);
    return ret;
}

bool app_wifi_is_sta_connected(void)
{
    return g_sta_connected;
}
