#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void clock_alarm_init(void);
void clock_alarm_deinit(void);
void clock_alarm_set(uint8_t hour, uint8_t minute, bool enabled);
void clock_alarm_get(uint8_t *hour, uint8_t *minute, bool *enabled);
void clock_alarm_enable(bool enabled);
void clock_alarm_close(void);
void clock_alarm_snooze_minutes(uint8_t minutes);
bool clock_alarm_is_enabled(void);
bool clock_alarm_is_active(void);

#ifdef __cplusplus
}
#endif