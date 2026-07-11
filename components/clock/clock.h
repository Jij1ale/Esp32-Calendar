#pragma once

#include <stdbool.h>
#include <stdint.h>

#define CLOCK_ALARM_MAX 5
#define CLOCK_ALARM_TRACK_MAX 15
#define CLOCK_ALARM_TRACK_DEFAULT 1

#ifdef __cplusplus
extern "C" {
#endif

void clock_alarm_init(void);
void clock_alarm_deinit(void);
void clock_alarm_set(uint8_t hour, uint8_t minute, bool enabled);
void clock_alarm_get(uint8_t *hour, uint8_t *minute, bool *enabled);
void clock_alarm_set_at(uint8_t index, uint8_t hour, uint8_t minute, bool enabled);
void clock_alarm_get_at(uint8_t index, uint8_t *hour, uint8_t *minute, bool *enabled);
void clock_alarm_set_track_at(uint8_t index, uint16_t track);
uint16_t clock_alarm_get_track_at(uint8_t index);
bool clock_alarm_get_next(uint8_t *hour, uint8_t *minute, uint8_t *index);
void clock_alarm_enable(bool enabled);
void clock_alarm_close(void);
void clock_alarm_snooze_minutes(uint8_t minutes);
bool clock_alarm_is_enabled(void);
bool clock_alarm_is_active(void);

#ifdef __cplusplus
}
#endif