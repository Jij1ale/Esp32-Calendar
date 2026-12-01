#include "app_voice_cmd.h"

#include <stdio.h>

#include "clock.h"
#include "esp_log.h"

static const char *TAG = "VOICE_CMD";

static const app_voice_cmd_entry_t s_cmds[] = {
    {APP_VOICE_CMD_ALARM_730, "设置闹钟七点半", "she zhi nao zhong qi dian ban"},
    {APP_VOICE_CMD_ALARM_730, "七点半", "qi dian ban"},
    {APP_VOICE_CMD_ALARM_800, "设置闹钟八点", "she zhi nao zhong ba dian"},
    {APP_VOICE_CMD_ALARM_800, "八点", "ba dian"},
    {APP_VOICE_CMD_ALARM_OFF, "关闭闹钟", "guan bi nao zhong"},
    {APP_VOICE_CMD_ALARM_ON, "打开闹钟", "da kai nao zhong"},
    {APP_VOICE_CMD_ALARM_830, "设置闹钟时间为八点半", "she zhi nao zhong shi jian wei ba dian ban"},
    {APP_VOICE_CMD_ALARM_830, "设置闹钟八点半", "she zhi nao zhong ba dian ban"},
    {APP_VOICE_CMD_ALARM_830, "闹钟八点半", "nao zhong ba dian ban"},
    {APP_VOICE_CMD_ALARM_830, "八点半", "ba dian ban"},
};

size_t app_voice_cmd_table(const app_voice_cmd_entry_t **out)
{
    if (out != NULL) {
        *out = s_cmds;
    }
    return sizeof(s_cmds) / sizeof(s_cmds[0]);
}

esp_err_t app_voice_cmd_dispatch(app_voice_cmd_id_t id)
{
    switch (id) {
    case APP_VOICE_CMD_ALARM_730:
        clock_alarm_set_at(0, 7, 30, true);
        ESP_LOGI(TAG, "alarm set to 07:30");
        return ESP_OK;
    case APP_VOICE_CMD_ALARM_800:
        clock_alarm_set_at(0, 8, 0, true);
        ESP_LOGI(TAG, "alarm set to 08:00");
        return ESP_OK;
    case APP_VOICE_CMD_ALARM_830:
        clock_alarm_set_at(0, 8, 30, true);
        ESP_LOGI(TAG, "alarm set to 08:30");
        return ESP_OK;
    case APP_VOICE_CMD_ALARM_OFF: {
        uint8_t hour = 0;
        uint8_t minute = 0;
        bool enabled = false;
        clock_alarm_get_at(0, &hour, &minute, &enabled);
        clock_alarm_set_at(0, hour, minute, false);
        ESP_LOGI(TAG, "alarm disabled");
        return ESP_OK;
    }
    case APP_VOICE_CMD_ALARM_ON: {
        uint8_t hour = 0;
        uint8_t minute = 0;
        bool enabled = false;
        clock_alarm_get_at(0, &hour, &minute, &enabled);
        clock_alarm_set_at(0, hour, minute, true);
        ESP_LOGI(TAG, "alarm enabled");
        return ESP_OK;
    }
    default:
        ESP_LOGW(TAG, "unknown command id=%d", (int)id);
        return ESP_ERR_NOT_FOUND;
    }
}
