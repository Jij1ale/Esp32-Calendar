#include "ui_events.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"

static ui_event_item_t s_events[UI_EVENTS_MAX_COUNT];
static uint8_t s_event_count;
static portMUX_TYPE s_events_lock = portMUX_INITIALIZER_UNLOCKED;

static bool utf8_is_continuation(unsigned char ch)
{
    return (ch & 0xC0U) == 0x80U;
}

static bool utf8_sequence_valid(const char *src, size_t char_len)
{
    for (size_t i = 1; i < char_len; i++) {
        if (!utf8_is_continuation((unsigned char)src[i])) {
            return false;
        }
    }

    return true;
}

static void copy_utf8_text(char *dst, size_t dst_size, const char *src)
{
    size_t read_pos = 0;
    size_t write_pos = 0;

    if (dst == NULL || dst_size == 0) {
        return;
    }
    dst[0] = '\0';
    if (src == NULL) {
        return;
    }

    while (src[read_pos] != '\0' && write_pos + 1 < dst_size) {
        unsigned char ch = (unsigned char)src[read_pos];
        size_t char_len = 1;

        if ((ch & 0x80U) == 0) {
            if (ch < 0x20U) {
                read_pos++;
                continue;
            }
            char_len = 1;
        } else if ((ch & 0xE0U) == 0xC0U) {
            char_len = 2;
        } else if ((ch & 0xF0U) == 0xE0U) {
            char_len = 3;
        } else if ((ch & 0xF8U) == 0xF0U) {
            read_pos++;
            continue;
        } else {
            read_pos++;
            continue;
        }

        if (write_pos + char_len >= dst_size) {
            break;
        }

        for (size_t i = 0; i < char_len; i++) {
            if (src[read_pos + i] == '\0') {
                dst[write_pos] = '\0';
                return;
            }
        }

        if (!utf8_sequence_valid(&src[read_pos], char_len)) {
            read_pos++;
            continue;
        }

        for (size_t i = 0; i < char_len; i++) {
            dst[write_pos + i] = src[read_pos + i];
        }
        read_pos += char_len;
        write_pos += char_len;
    }

    dst[write_pos] = '\0';
}

static uint64_t event_key(const ui_event_item_t *event)
{
    return (uint64_t)event->year * 100000000ULL +
           (uint64_t)event->month * 1000000ULL +
           (uint64_t)event->day * 10000ULL +
           (uint64_t)event->hour * 100ULL +
           (uint64_t)event->minute;
}

static bool event_valid(const ui_event_item_t *event)
{
    if (event == NULL || event->content[0] == '\0') {
        return false;
    }

    if (event->year < 2000 || event->year > 2099 ||
        event->month < 1 || event->month > 12 ||
        event->day < 1 || event->day > 31 ||
        event->hour > 23 ||
        event->minute > 59) {
        return false;
    }

    return true;
}

static void sort_events_locked(void)
{
    for (uint8_t i = 0; i < s_event_count; i++) {
        for (uint8_t j = (uint8_t)(i + 1); j < s_event_count; j++) {
            if (event_key(&s_events[j]) < event_key(&s_events[i])) {
                ui_event_item_t tmp = s_events[i];
                s_events[i] = s_events[j];
                s_events[j] = tmp;
            }
        }
    }
}

static bool tomorrow_from_text(const char *today_text, uint16_t *year, uint8_t *month, uint8_t *day)
{
    unsigned y = 0;
    unsigned m = 0;
    unsigned d = 0;
    struct tm tmv = {0};
    time_t next = 0;

    if (today_text == NULL || sscanf(today_text, "%u-%u-%u", &y, &m, &d) != 3) {
        return false;
    }

    tmv.tm_year = (int)y - 1900;
    tmv.tm_mon = (int)m - 1;
    tmv.tm_mday = (int)d + 1;
    tmv.tm_isdst = -1;

    next = mktime(&tmv);
    if (next < 0) {
        return false;
    }

    localtime_r(&next, &tmv);
    *year = (uint16_t)(tmv.tm_year + 1900);
    *month = (uint8_t)(tmv.tm_mon + 1);
    *day = (uint8_t)tmv.tm_mday;
    return true;
}

bool ui_events_add(const ui_event_item_t *event)
{
    ui_event_item_t copy;

    if (!event_valid(event)) {
        return false;
    }

    copy = *event;
    copy_utf8_text(copy.content, sizeof(copy.content), event->content);

    portENTER_CRITICAL(&s_events_lock);
    if (s_event_count >= UI_EVENTS_MAX_COUNT) {
        memmove(&s_events[0], &s_events[1], sizeof(s_events[0]) * (UI_EVENTS_MAX_COUNT - 1));
        s_event_count = UI_EVENTS_MAX_COUNT - 1;
    }
    s_events[s_event_count++] = copy;
    sort_events_locked();
    portEXIT_CRITICAL(&s_events_lock);

    return true;
}

bool ui_events_remove(const ui_event_item_t *event)
{
    bool removed = false;

    if (event == NULL) {
        return false;
    }

    portENTER_CRITICAL(&s_events_lock);
    for (uint8_t i = 0; i < s_event_count; i++) {
        const ui_event_item_t *cur = &s_events[i];
        if (cur->year == event->year &&
            cur->month == event->month &&
            cur->day == event->day &&
            cur->hour == event->hour &&
            cur->minute == event->minute &&
            strcmp(cur->content, event->content) == 0) {
            if (i + 1U < s_event_count) {
                memmove(&s_events[i],
                        &s_events[i + 1],
                        sizeof(s_events[0]) * (s_event_count - i - 1U));
            }
            s_event_count--;
            memset(&s_events[s_event_count], 0, sizeof(s_events[0]));
            removed = true;
            break;
        }
    }
    portEXIT_CRITICAL(&s_events_lock);

    return removed;
}

static bool content_fuzzy_match(const char *stored, const char *needle)
{
    if (stored == NULL || needle == NULL || needle[0] == '\0') {
        return false;
    }
    /* Bidirectional fuzzy: "开会" matches "明天开会" and vice versa. */
    return (strcmp(stored, needle) == 0) ||
           (strstr(stored, needle) != NULL) ||
           (strstr(needle, stored) != NULL);
}

bool ui_events_remove_matching(const char *content, int year, int month, int day, int hour, int minute)
{
    bool removed = false;

    if (content == NULL || content[0] == '\0') {
        return false;
    }

    portENTER_CRITICAL(&s_events_lock);
    for (uint8_t i = 0; i < s_event_count; i++) {
        const ui_event_item_t *cur = &s_events[i];
        if (!content_fuzzy_match(cur->content, content)) {
            continue;
        }
        if (year >= 0 && cur->year != (uint16_t)year) {
            continue;
        }
        if (month >= 0 && cur->month != (uint8_t)month) {
            continue;
        }
        if (day >= 0 && cur->day != (uint8_t)day) {
            continue;
        }
        if (hour >= 0 && cur->hour != (uint8_t)hour) {
            continue;
        }
        if (minute >= 0 && cur->minute != (uint8_t)minute) {
            continue;
        }

        if (i + 1U < s_event_count) {
            memmove(&s_events[i],
                    &s_events[i + 1],
                    sizeof(s_events[0]) * (s_event_count - i - 1U));
        }
        s_event_count--;
        memset(&s_events[s_event_count], 0, sizeof(s_events[0]));
        removed = true;
        break;
    }
    portEXIT_CRITICAL(&s_events_lock);

    return removed;
}

int ui_events_remove_all_matching(const char *content)
{
    int removed = 0;

    if (content == NULL || content[0] == '\0') {
        return 0;
    }

    portENTER_CRITICAL(&s_events_lock);
    for (uint8_t i = 0; i < s_event_count; ) {
        if (!content_fuzzy_match(s_events[i].content, content)) {
            i++;
            continue;
        }
        if (i + 1U < s_event_count) {
            memmove(&s_events[i],
                    &s_events[i + 1],
                    sizeof(s_events[0]) * (s_event_count - i - 1U));
        }
        s_event_count--;
        memset(&s_events[s_event_count], 0, sizeof(s_events[0]));
        removed++;
        /* stay on same index — next item shifted down */
    }
    portEXIT_CRITICAL(&s_events_lock);

    return removed;
}

void ui_events_clear(void)
{
    portENTER_CRITICAL(&s_events_lock);
    memset(s_events, 0, sizeof(s_events));
    s_event_count = 0;
    portEXIT_CRITICAL(&s_events_lock);
}

uint8_t ui_events_count(void)
{
    uint8_t count;

    portENTER_CRITICAL(&s_events_lock);
    count = s_event_count;
    portEXIT_CRITICAL(&s_events_lock);

    return count;
}

bool ui_events_get(uint8_t index, ui_event_item_t *event)
{
    if (event == NULL) {
        return false;
    }

    portENTER_CRITICAL(&s_events_lock);
    if (index >= s_event_count) {
        portEXIT_CRITICAL(&s_events_lock);
        return false;
    }
    *event = s_events[index];
    portEXIT_CRITICAL(&s_events_lock);

    return true;
}

static uint64_t now_event_key(void)
{
    time_t now = time(NULL);
    struct tm tmv = {0};

    if (now > 0) {
        localtime_r(&now, &tmv);
    }
    if (tmv.tm_year + 1900 < 2024) {
        return 0;
    }

    ui_event_item_t cur = {
        .year = (uint16_t)(tmv.tm_year + 1900),
        .month = (uint8_t)(tmv.tm_mon + 1),
        .day = (uint8_t)tmv.tm_mday,
        .hour = (uint8_t)tmv.tm_hour,
        .minute = (uint8_t)tmv.tm_min,
    };
    return event_key(&cur);
}

uint8_t ui_events_get_upcoming(ui_event_item_t *out, uint8_t max_count)
{
    uint8_t written = 0;
    uint64_t now_key;

    if (out == NULL || max_count == 0) {
        return 0;
    }

    now_key = now_event_key();

    portENTER_CRITICAL(&s_events_lock);
    for (uint8_t i = 0; i < s_event_count && written < max_count; i++) {
        if (event_key(&s_events[i]) < now_key) {
            continue;
        }
        out[written++] = s_events[i];
    }
    portEXIT_CRITICAL(&s_events_lock);

    return written;
}

size_t ui_events_build_tomorrow_ticker(const char *today_text, char *buffer, size_t buffer_size)
{
    uint16_t year = 0;
    uint8_t month = 0;
    uint8_t day = 0;
    size_t used = 0;
    uint8_t shown = 0;
    uint8_t match_count = 0;

    if (buffer == NULL || buffer_size == 0) {
        return 0;
    }
    buffer[0] = '\0';

    if (!tomorrow_from_text(today_text, &year, &month, &day)) {
        return 0;
    }

    portENTER_CRITICAL(&s_events_lock);
    for (uint8_t i = 0; i < s_event_count; i++) {
        const ui_event_item_t *event = &s_events[i];
        if (event->year == year && event->month == month && event->day == day) {
            match_count++;
        }
    }

    for (uint8_t i = 0; i < s_event_count; i++) {
        const ui_event_item_t *event = &s_events[i];
        char content[UI_EVENT_CONTENT_MAX_LEN];
        int written;

        if (event->year != year || event->month != month || event->day != day) {
            continue;
        }

        /* Keep ticker on one horizontal line. */
        snprintf(content, sizeof(content), "%s", event->content);
        for (char *p = content; *p != '\0'; p++) {
            if (*p == '\n' || *p == '\r' || *p == '\t') {
                *p = ' ';
            }
        }

        if (match_count <= 1U) {
            written = snprintf(buffer + used,
                               buffer_size - used,
                               "%02u:%02u %s",
                               event->hour,
                               event->minute,
                               content);
        } else {
            written = snprintf(buffer + used,
                               buffer_size - used,
                               "%s%u.%02u:%02u %s",
                               shown == 0 ? "" : "  ",
                               (unsigned)shown + 1U,
                               event->hour,
                               event->minute,
                               content);
        }
        if (written < 0) {
            break;
        }
        if ((size_t)written >= buffer_size - used) {
            used = buffer_size - 1;
            buffer[used] = '\0';
            break;
        }
        used += (size_t)written;
        shown++;
    }
    portEXIT_CRITICAL(&s_events_lock);

    return used;
}
