#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define UI_EVENTS_MAX_COUNT 16
#define UI_EVENT_CONTENT_MAX_LEN 128

typedef struct {
    uint16_t year;
    uint8_t month;
    uint8_t day;
    uint8_t hour;
    uint8_t minute;
    char content[UI_EVENT_CONTENT_MAX_LEN];
} ui_event_item_t;

bool ui_events_add(const ui_event_item_t *event);
void ui_events_clear(void);
uint8_t ui_events_count(void);
bool ui_events_get(uint8_t index, ui_event_item_t *event);
/** Copy upcoming (not yet past) events into out[], sorted ascending. Returns count. */
uint8_t ui_events_get_upcoming(ui_event_item_t *out, uint8_t max_count);
size_t ui_events_build_tomorrow_ticker(const char *today_text, char *buffer, size_t buffer_size);

#ifdef __cplusplus
}
#endif
