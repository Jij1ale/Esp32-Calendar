#include "app_wifi.h"
#include "app_weather.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_check.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "ui_clock.h"

static const char *TAG = "APP_WIFI";
static bool g_wifi_initialized;
static esp_netif_t *g_sta_netif;
static bool g_sta_connected;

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
        ESP_LOGW(TAG, "STA disconnected, retrying");
        app_wifi_set_ui_connected(false);
        esp_wifi_connect();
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
        app_wifi_set_ui_connected(true);
        ESP_LOGI(TAG, "STA got IP: " IPSTR, IP2STR(&event->ip_info.ip));
        xTaskCreate(app_wifi_weather_fetch_task, "weather_fetch", 8192, NULL, 5, NULL);
    }
}

esp_err_t app_wifi_init(void)
{
    if (g_wifi_initialized) {
        return ESP_OK;
    }

    ESP_RETURN_ON_ERROR(app_wifi_init_nvs(), TAG, "init nvs failed");
    ESP_RETURN_ON_ERROR(esp_netif_init(), TAG, "init netif failed");

    esp_err_t ret = esp_event_loop_create_default();
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        ESP_RETURN_ON_ERROR(ret, TAG, "create event loop failed");
    }

#if APP_WIFI_ENABLE_SOFTAP
    esp_netif_t *ap_netif = esp_netif_create_default_wifi_ap();
    if (ap_netif == NULL) {
        return ESP_FAIL;
    }
#endif

    g_sta_netif = esp_netif_create_default_wifi_sta();
    if (g_sta_netif == NULL) {
        return ESP_FAIL;
    }

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_RETURN_ON_ERROR(esp_wifi_init(&cfg), TAG, "init wifi failed");
    ESP_RETURN_ON_ERROR(esp_event_handler_instance_register(WIFI_EVENT,
                                                           ESP_EVENT_ANY_ID,
                                                           app_wifi_event_handler,
                                                           NULL,
                                                           NULL),
                        TAG,
                        "register wifi event failed");
    ESP_RETURN_ON_ERROR(esp_event_handler_instance_register(IP_EVENT,
                                                           IP_EVENT_STA_GOT_IP,
                                                           app_wifi_ip_event_handler,
                                                           NULL,
                                                           NULL),
                        TAG,
                        "register ip event failed");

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

    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_APSTA), TAG, "set wifi mode failed");
    ESP_RETURN_ON_ERROR(esp_wifi_set_config(WIFI_IF_AP, &wifi_config), TAG, "set ap config failed");
#else
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), TAG, "set wifi mode failed");
#endif
    ESP_RETURN_ON_ERROR(esp_wifi_start(), TAG, "start wifi failed");

    g_wifi_initialized = true;
#if APP_WIFI_ENABLE_SOFTAP
    ESP_LOGI(TAG,
             "SoftAP+STA started: ssid=%s password=%s channel=%d",
             APP_WIFI_AP_SSID,
             APP_WIFI_AP_PASSWORD,
             APP_WIFI_AP_CHANNEL);
#else
    ESP_LOGI(TAG, "WiFi STA ready (SoftAP disabled)");
#endif
    return ESP_OK;
}

esp_err_t app_wifi_connect_sta(const char *ssid, const char *password)
{
    wifi_config_t wifi_config = {0};

    if (ssid == NULL || ssid[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }

    ESP_RETURN_ON_ERROR(app_wifi_init(), TAG, "init wifi failed");

    snprintf((char *)wifi_config.sta.ssid, sizeof(wifi_config.sta.ssid), "%s", ssid);
    if (password != NULL) {
        snprintf((char *)wifi_config.sta.password, sizeof(wifi_config.sta.password), "%s", password);
    }

    wifi_config.sta.threshold.authmode = WIFI_AUTH_OPEN;
    wifi_config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;

    ESP_RETURN_ON_ERROR(esp_wifi_set_config(WIFI_IF_STA, &wifi_config), TAG, "set sta config failed");
    ESP_RETURN_ON_ERROR(esp_wifi_connect(), TAG, "connect sta failed");

    ESP_LOGI(TAG, "STA connecting: ssid=%s", ssid);
    return ESP_OK;
}

esp_err_t app_wifi_scan(app_wifi_ap_record_t *records, uint16_t max_records, uint16_t *count)
{
    uint16_t ap_count = APP_WIFI_SCAN_MAX_AP;
    wifi_ap_record_t *ap_records = NULL;
    esp_err_t ret = ESP_OK;
    wifi_scan_config_t scan_config = {
        .ssid = NULL,
        .bssid = NULL,
        .channel = 0,
        .show_hidden = true,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
    };

    if (records == NULL || count == NULL || max_records == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    if (max_records < ap_count) {
        ap_count = max_records;
    }

    ap_records = (wifi_ap_record_t *)calloc(ap_count, sizeof(wifi_ap_record_t));
    if (ap_records == NULL) {
        return ESP_ERR_NO_MEM;
    }

    ret = app_wifi_init();
    if (ret == ESP_OK) {
        ret = esp_wifi_scan_start(&scan_config, true);
    }
    if (ret == ESP_OK) {
        ret = esp_wifi_scan_get_ap_records(&ap_count, ap_records);
    }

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
