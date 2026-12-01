#include "ui_clock.h"

#include "clock.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <stdlib.h>

#include "app_security.h"
#include "esp_err.h"
#include "esp_lvgl_port.h"
#include "fonts.h"
#include "ui_events.h"
#include "ui_menu.h"
#include "ui_lunar_calendar.h"

#ifndef UI_CLOCK_FONT_SMALL
#define UI_CLOCK_FONT_SMALL   LV_FONT_DEFAULT
#endif

#ifndef UI_CLOCK_FONT_NORMAL
#define UI_CLOCK_FONT_NORMAL  (&font_cn_24)
#endif

#define UI_COLOR_BG           lv_color_hex(0x000000)
#define UI_COLOR_WHITE        lv_color_hex(0xFFFFFF)
#define UI_COLOR_GRAY         lv_color_hex(0x777777)
#define UI_COLOR_YELLOW       lv_color_hex(0xFFD447)
#define UI_COLOR_ORANGE       lv_color_hex(0xFF8A00)
#define UI_COLOR_BLUE         lv_color_hex(0x4DA3FF)
#define UI_COLOR_CYAN         lv_color_hex(0x5EEAD4)
#define UI_COLOR_GREEN        lv_color_hex(0x66DD66)
#define UI_COLOR_RED          lv_color_hex(0xFF3B30)

#define UI_CLOCK_DEBUG_BOX    0
#define UI_CLOCK_MIN_VALID_YEAR 2024
#define UI_CLOCK_ALERT_MS     2000

typedef struct {
    lv_obj_t *root;

    lv_obj_t *wifi_icon;
    lv_obj_t *wifi_cross_1;
    lv_obj_t *wifi_cross_2;

    lv_obj_t *bt_icon;
    lv_obj_t *bt_cross_1;
    lv_obj_t *bt_cross_2;

    lv_obj_t *weekday_box;
    lv_obj_t *weekday_label;
    uint8_t weekday_drawn;

    lv_obj_t *weather_icon_box;
    uint8_t weather_drawn;
    lv_obj_t *weather_text_label;

    lv_obj_t *solar_term_label;

    lv_obj_t *date_label;
    lv_obj_t *lunar_date_label;

    lv_obj_t *menu_box;
    lv_obj_t *menu_label;

    lv_obj_t *event_box;
    lv_obj_t *event_icon_box;
    lv_obj_t *event_ticker_label;

    lv_obj_t *time_box;
    uint8_t time_drawn_hour;
    uint8_t time_drawn_minute;
    uint8_t time_drawn_second;
    bool time_drawn_colon;
    bool time_drawn_valid;

    lv_obj_t *alarm_label;
    lv_obj_t *lock_label;
    lv_obj_t *lock_icon_box;
    bool lock_icon_unlocked;
    bool lock_icon_drawn;
    lv_obj_t *lock_btn;
    lv_obj_t *alert_label;
    lv_timer_t *alert_timer;

    lv_obj_t *temperature_label;
    lv_obj_t *humidity_label;
    bool temperature_drawn_valid;
    bool humidity_drawn_valid;
    int8_t temperature_drawn;
    uint8_t humidity_drawn;
    lv_obj_t *format_label;

    lv_timer_t *timer;
} ui_clock_obj_t;

static ui_clock_obj_t g_ui;
static bool g_clock_screen_active;

static ui_clock_data_t g_data = {
    .wifi_connected = false,
    .wifi_strength = 3,

    .bluetooth_connected = false,

    .weekday = "\xE5\x91\xA8\xE4\xBA\x94",

    .weather = UI_WEATHER_SUNNY,
    .weather_text = "\xE6\x99\xB4",

    .solar_term = "\xE8\x8A\x92\xE7\xA7\x8D",

    .date_text = "2026-06-12",
    .lunar_date_text = "\xE4\xBA\x94\xE6\x9C\x88\xE5\x88\x9D\xE5\x85\xAB",

    .alarm_enabled = true,
    .alarm_hour = 7,
    .alarm_minute = 30,

    .unread_count = 0,
    .smoke_value = 0,

    .unlocked = false,

    .temperature = 25,
    .humidity = 60,

    .use_24h = true,

    .hour = 12,
    .minute = 0,
    .second = 0,

    .sync_from_system_time = true,
};

static bool g_colon_visible = true;
static uint32_t g_manual_time_last_tick;
static bool g_manual_time_tick_valid;

static void ui_clock_refresh_no_lock(void);
static void update_lunar_from_date(void);
static void ui_clock_open_menu_async(void *user_data);

static void advance_clock_seconds(uint32_t seconds)
{
    if (seconds == 0) {
        return;
    }

    uint32_t total = (uint32_t)g_data.hour * 3600U +
                     (uint32_t)g_data.minute * 60U +
                     (uint32_t)g_data.second;

    total = (total + seconds) % 86400U;

    g_data.hour = (uint8_t)(total / 3600U);
    g_data.minute = (uint8_t)((total / 60U) % 60U);
    g_data.second = (uint8_t)(total % 60U);
}

static void reset_manual_time_tick(void)
{
    g_manual_time_last_tick = lv_tick_get();
    g_manual_time_tick_valid = true;
}
static void copy_text(char *dst, size_t dst_size, const char *src)
{
    if (dst == NULL || dst_size == 0) {
        return;
    }

    if (src == NULL) {
        dst[0] = '\0';
        return;
    }

    snprintf(dst, dst_size, "%s", src);
}

static lv_obj_t *create_area(lv_obj_t *parent,
                             int32_t x,
                             int32_t y,
                             int32_t w,
                             int32_t h)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);

    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);

    lv_obj_set_style_bg_color(obj, UI_COLOR_BG, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);

#if UI_CLOCK_DEBUG_BOX
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(0x333333), 0);
    lv_obj_set_style_border_opa(obj, LV_OPA_COVER, 0);
#else
    lv_obj_set_style_border_width(obj, 0, 0);
#endif

    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);

    return obj;
}

static lv_obj_t *create_label(lv_obj_t *parent,
                              const lv_font_t *font,
                              lv_text_align_t align)
{
    lv_obj_t *label = lv_label_create(parent);

    lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(label, LV_PCT(100));

    lv_obj_set_style_text_color(label, UI_COLOR_WHITE, 0);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_align(label, align, 0);

    lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);

    return label;
}

static void set_label_text(lv_obj_t *label, const char *text)
{
    if (label != NULL) {
        lv_label_set_text(label, text);
    }
}

static void line_points_delete_cb(lv_event_t *e)
{
    void *points = lv_event_get_user_data(e);
    if (points != NULL) {
        free(points);
    }
}

static lv_obj_t *create_line(lv_obj_t *parent,
                             const lv_point_precise_t *points,
                             uint32_t point_num,
                             lv_color_t color,
                             int32_t width)
{
    lv_obj_t *line = lv_line_create(parent);
    if (line == NULL) {
        return NULL;
    }

    lv_point_precise_t *points_copy = malloc(sizeof(lv_point_precise_t) * point_num);
    if (points_copy == NULL) {
        lv_obj_delete(line);
        return NULL;
    }

    memcpy(points_copy, points, sizeof(lv_point_precise_t) * point_num);

    lv_obj_remove_style_all(line);

    lv_obj_set_pos(line, 0, 0);
    lv_obj_set_size(line, LV_PCT(100), LV_PCT(100));

    lv_line_set_points(line, points_copy, point_num);

    lv_obj_set_style_line_color(line, color, 0);
    lv_obj_set_style_line_width(line, width, 0);
    lv_obj_set_style_line_rounded(line, true, 0);
    lv_obj_set_style_line_opa(line, LV_OPA_COVER, 0);

    lv_obj_clear_flag(line, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_add_event_cb(line, line_points_delete_cb, LV_EVENT_DELETE, points_copy);

    return line;
}

static void create_cross_lines(lv_obj_t *parent,
                                lv_obj_t **cross_1,
                                lv_obj_t **cross_2)
{  
/*
* parent ??24x24??
* ????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????
*/
    static const lv_point_precise_t p1[] = {
        {5, 5},
        {19, 19},
    };

    static const lv_point_precise_t p2[] = {
        {19, 5},
        {5, 19},
    };

    *cross_1 = create_line(parent, p1, 2, UI_COLOR_WHITE, 2);
    *cross_2 = create_line(parent, p2, 2, UI_COLOR_WHITE, 2);

    lv_obj_move_foreground(*cross_1);
    lv_obj_move_foreground(*cross_2);

    lv_obj_add_flag(*cross_1, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(*cross_2, LV_OBJ_FLAG_HIDDEN);
}

static void create_menu_icon(lv_obj_t *parent)
{
    static const lv_point_precise_t line_1[] = {
        {8, 10},
        {24, 10},
    };

    static const lv_point_precise_t line_2[] = {
        {8, 16},
        {24, 16},
    };

    static const lv_point_precise_t line_3[] = {
        {8, 22},
        {24, 22},
    };

    create_line(parent, line_1, 2, UI_COLOR_WHITE, 2);
    create_line(parent, line_2, 2, UI_COLOR_WHITE, 2);
    create_line(parent, line_3, 2, UI_COLOR_WHITE, 2);
}

static lv_obj_t *create_filled_rect(lv_obj_t *parent,
                                    int32_t x,
                                    int32_t y,
                                    int32_t w,
                                    int32_t h,
                                    int32_t radius,
                                    lv_color_t color)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);

    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_bg_color(obj, color, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);

    return obj;
}

static lv_obj_t *create_filled_circle(lv_obj_t *parent,
                                      int32_t x,
                                      int32_t y,
                                      int32_t size,
                                      lv_color_t color)
{
    return create_filled_rect(parent, x, y, size, size, LV_RADIUS_CIRCLE, color);
}

static void create_event_icon(lv_obj_t *parent)
{
    create_filled_rect(parent, 12, 8, 44, 48, 5, UI_COLOR_WHITE);
    create_filled_rect(parent, 15, 18, 38, 35, 3, UI_COLOR_BG);
    create_filled_rect(parent, 18, 6, 6, 10, 2, UI_COLOR_WHITE);
    create_filled_rect(parent, 44, 6, 6, 10, 2, UI_COLOR_WHITE);
    create_filled_rect(parent, 21, 25, 6, 5, 1, UI_COLOR_YELLOW);
    create_filled_rect(parent, 31, 25, 6, 5, 1, UI_COLOR_YELLOW);
    create_filled_rect(parent, 41, 25, 6, 5, 1, UI_COLOR_YELLOW);
    create_filled_rect(parent, 21, 36, 6, 5, 1, UI_COLOR_YELLOW);
    create_filled_rect(parent, 31, 36, 6, 5, 1, UI_COLOR_YELLOW);
    create_filled_rect(parent, 41, 36, 6, 5, 1, UI_COLOR_YELLOW);
}
static void create_settings_icon(lv_obj_t *parent)
{
    static const lv_point_precise_t top[] = {
        {16, 5},
        {16, 9},
    };

    static const lv_point_precise_t bottom[] = {
        {16, 23},
        {16, 27},
    };

    static const lv_point_precise_t left[] = {
        {5, 16},
        {9, 16},
    };

    static const lv_point_precise_t right[] = {
        {23, 16},
        {27, 16},
    };

    static const lv_point_precise_t diag_1[] = {
        {8, 8},
        {11, 11},
    };

    static const lv_point_precise_t diag_2[] = {
        {24, 8},
        {21, 11},
    };

    static const lv_point_precise_t diag_3[] = {
        {8, 24},
        {11, 21},
    };

    static const lv_point_precise_t diag_4[] = {
        {24, 24},
        {21, 21},
    };

    create_line(parent, top, 2, UI_COLOR_WHITE, 2);
    create_line(parent, bottom, 2, UI_COLOR_WHITE, 2);
    create_line(parent, left, 2, UI_COLOR_WHITE, 2);
    create_line(parent, right, 2, UI_COLOR_WHITE, 2);
    create_line(parent, diag_1, 2, UI_COLOR_WHITE, 2);
    create_line(parent, diag_2, 2, UI_COLOR_WHITE, 2);
    create_line(parent, diag_3, 2, UI_COLOR_WHITE, 2);
    create_line(parent, diag_4, 2, UI_COLOR_WHITE, 2);

    create_filled_circle(parent, 10, 10, 12, UI_COLOR_WHITE);
    create_filled_circle(parent, 13, 13, 6, UI_COLOR_BG);
}

static void create_large_status_icon(lv_obj_t *parent)
{
    lv_obj_set_style_border_width(parent, 1, 0);
    lv_obj_set_style_border_color(parent, UI_COLOR_WHITE, 0);
    lv_obj_set_style_border_opa(parent, LV_OPA_60, 0);
    lv_obj_set_style_radius(parent, 6, 0);

    create_filled_circle(parent, 12, 14, 18, UI_COLOR_YELLOW);
    create_filled_circle(parent, 38, 20, 24, UI_COLOR_WHITE);
    create_filled_circle(parent, 58, 14, 30, UI_COLOR_WHITE);
    create_filled_circle(parent, 82, 24, 20, UI_COLOR_WHITE);
    create_filled_rect(parent, 44, 36, 52, 16, 7, UI_COLOR_WHITE);
}

static const uint8_t alarm_bitmap_16x16[] = {
    0x38, 0x1c,
    0x7c, 0x3e,
    0x70, 0x0e,
    0x67, 0xe6,
    0x5e, 0x7a,
    0x18, 0x1c,
    0x30, 0x8c,
    0x30, 0x8c,
    0x61, 0x86,
    0x61, 0xc6,
    0x30, 0x64,
    0x30, 0x0c,
    0x38, 0x1c,
    0x1c, 0x38,
    0x1f, 0xf8,
    0x13, 0xc8,
};

static bool alarm_bitmap_pixel(uint8_t x, uint8_t y)
{
    uint16_t byte_index = (uint16_t)y * 2U + (uint16_t)x / 8U;
    uint8_t mask = (uint8_t)(0x80U >> (x % 8U));
    return (alarm_bitmap_16x16[byte_index] & mask) != 0;
}

static void create_alarm_icon(lv_obj_t *parent)
{
    const int32_t icon_x = 4;
    const int32_t icon_y = 6;

    for (uint8_t y = 0; y < 16; y++) {
        uint8_t run_start = 0;
        bool in_run = false;

        for (uint8_t x = 0; x <= 16; x++) {
            bool pixel = x < 16 && alarm_bitmap_pixel(x, y);

            if (pixel && !in_run) {
                run_start = x;
                in_run = true;
            } else if ((!pixel || x == 16) && in_run) {
                create_filled_rect(parent,
                                   icon_x + run_start,
                                   icon_y + y,
                                   (int32_t)x - run_start,
                                   1,
                                   0,
                                   UI_COLOR_WHITE);
                in_run = false;
            }
        }
    }
}
static void create_lock_icon(lv_obj_t *parent)
{
    static const lv_point_precise_t shackle[] = {
        {8, 13},
        {8, 8},
        {12, 5},
        {16, 8},
        {16, 13},
    };

    create_line(parent, shackle, 5, UI_COLOR_WHITE, 2);
    create_filled_rect(parent, 5, 13, 14, 11, 2, UI_COLOR_WHITE);
    create_filled_circle(parent, 10, 16, 4, UI_COLOR_BG);
    create_filled_rect(parent, 11, 19, 2, 3, 1, UI_COLOR_BG);
}

/* Open padlock: left leg locked in, right leg lifted clear of the body. */
static void create_open_lock_icon(lv_obj_t *parent)
{
    static const lv_point_precise_t shackle[] = {
        {8, 13},
        {8, 6},
        {12, 3},
        {16, 6},
        {16, 9},
    };

    create_line(parent, shackle, 5, UI_COLOR_WHITE, 2);
    create_filled_rect(parent, 5, 13, 14, 11, 2, UI_COLOR_WHITE);
    create_filled_circle(parent, 10, 16, 4, UI_COLOR_BG);
    create_filled_rect(parent, 11, 19, 2, 3, 1, UI_COLOR_BG);
}

static void create_thermo_icon(lv_obj_t *parent)
{
    create_filled_rect(parent, 10, 5, 5, 15, 2, UI_COLOR_WHITE);
    create_filled_circle(parent, 7, 17, 11, UI_COLOR_WHITE);
    create_filled_rect(parent, 12, 7, 1, 12, 1, UI_COLOR_BG);
}

static const unsigned char humidity_bitmap_bytes[] = {
    0x01, 0x80,
    0x03, 0xc0,
    0x07, 0xe0,
    0x0f, 0xf0,
    0x0f, 0xf0,
    0x1f, 0xf8,
    0x1f, 0xf8,
    0x3f, 0xfc,
    0x3f, 0xfc,
    0x3f, 0xfc,
    0x3f, 0xfc,
    0x3f, 0xfc,
    0x3f, 0xfc,
    0x1f, 0xf8,
    0x0f, 0xf0,
    0x07, 0xe0,
};

static bool humidity_bitmap_pixel(uint8_t x, uint8_t y)
{
    uint8_t byte = humidity_bitmap_bytes[(uint16_t)y * 2U + (uint16_t)x / 8U];
    uint8_t mask = (uint8_t)(0x80U >> (x % 8U));
    return (byte & mask) != 0;
}

static void create_humidity_icon(lv_obj_t *parent)
{
    const int32_t icon_x = 6;
    const int32_t icon_y = 10;

    for (uint8_t y = 0; y < 16; y++) {
        uint8_t run_start = 0;
        bool in_run = false;

        for (uint8_t x = 0; x <= 16; x++) {
            bool pixel = x < 16 && humidity_bitmap_pixel(x, y);

            if (pixel && !in_run) {
                run_start = x;
                in_run = true;
            } else if ((!pixel || x == 16) && in_run) {
                create_filled_rect(parent,
                                   icon_x + run_start,
                                   icon_y + y,
                                   (int32_t)x - run_start,
                                   1,
                                   0,
                                   UI_COLOR_BLUE);
                in_run = false;
            }
        }
    }
}

static const uint8_t digit_bitmap_4x7[10][7] = {
    {0x6, 0x9, 0xB, 0xD, 0x9, 0x9, 0x6},
    {0x2, 0x6, 0x2, 0x2, 0x2, 0x2, 0x7},
    {0xE, 0x1, 0x1, 0x6, 0x8, 0x8, 0xF},
    {0xE, 0x1, 0x1, 0x6, 0x1, 0x1, 0xE},
    {0x9, 0x9, 0x9, 0xF, 0x1, 0x1, 0x1},
    {0xF, 0x8, 0x8, 0xE, 0x1, 0x1, 0xE},
    {0x6, 0x8, 0x8, 0xE, 0x9, 0x9, 0x6},
    {0xF, 0x1, 0x1, 0x2, 0x4, 0x4, 0x4},
    {0x6, 0x9, 0x9, 0x6, 0x9, 0x9, 0x6},
    {0x6, 0x9, 0x9, 0x7, 0x1, 0x1, 0x6},
};

static const uint8_t sensor_glyph_c[7] = {
    0x6, 0x9, 0x8, 0x8, 0x8, 0x9, 0x6,
};

static const uint8_t sensor_glyph_percent[7] = {
    0x9, 0x9, 0x2, 0x4, 0x8, 0x9, 0x9,
};

static const uint8_t sensor_glyph_minus[7] = {
    0x0, 0x0, 0x0, 0xf, 0x0, 0x0, 0x0,
};

static const uint8_t *sensor_glyph_for_char(char ch)
{
    if (ch >= '0' && ch <= '9') {
        return digit_bitmap_4x7[ch - '0'];
    }

    switch (ch) {
    case 'C':
        return sensor_glyph_c;
    case '%':
        return sensor_glyph_percent;
    case '-':
        return sensor_glyph_minus;
    default:
        return NULL;
    }
}

static int32_t sensor_text_width(const char *text, int32_t scale)
{
    int32_t width = 0;

    if (text == NULL) {
        return 0;
    }

    for (size_t i = 0; text[i] != '\0'; i++) {
        const uint8_t *glyph = sensor_glyph_for_char(text[i]);
        if (glyph == NULL) {
            continue;
        }

        if (width > 0) {
            width += scale;
        }
        width += 4 * scale;
    }

    return width;
}

static void draw_sensor_glyph(lv_obj_t *parent,
                              int32_t x,
                              int32_t y,
                              const uint8_t *glyph,
                              int32_t scale)
{
    if (glyph == NULL) {
        return;
    }

    for (uint8_t row = 0; row < 7; row++) {
        for (uint8_t col = 0; col < 4; col++) {
            if ((glyph[row] & (1U << (3 - col))) == 0) {
                continue;
            }

            create_filled_rect(parent,
                               x + col * scale,
                               y + row * scale,
                               scale,
                               scale,
                               0,
                               UI_COLOR_WHITE);
        }
    }
}

static void draw_sensor_text(lv_obj_t *parent, const char *text)
{
    const int32_t scale = 2;
    const int32_t glyph_h = 7 * scale;
    int32_t area_w = lv_obj_get_width(parent);
    int32_t area_h = lv_obj_get_height(parent);
    int32_t text_w = sensor_text_width(text, scale);
    int32_t x = (area_w - text_w) / 2;
    int32_t y = (area_h - glyph_h) / 2;

    lv_obj_clean(parent);

    if (x < 0) {
        x = 0;
    }
    if (y < 0) {
        y = 0;
    }

    for (size_t i = 0; text != NULL && text[i] != '\0'; i++) {
        const uint8_t *glyph = sensor_glyph_for_char(text[i]);
        if (glyph == NULL) {
            continue;
        }

        draw_sensor_glyph(parent, x, y, glyph, scale);
        x += 5 * scale;
    }
}

static void draw_big_digit(lv_obj_t *parent,
                           int32_t x,
                           int32_t y,
                           uint8_t digit,
                           int32_t scale)
{
    if (digit > 9) {
        return;
    }

    for (uint8_t row = 0; row < 7; row++) {
        for (uint8_t col = 0; col < 4; col++) {
            if ((digit_bitmap_4x7[digit][row] & (1U << (3 - col))) == 0) {
                continue;
            }

            create_filled_rect(parent,
                               x + col * scale,
                               y + row * scale,
                               scale - 1,
                               scale - 1,
                               1,
                               UI_COLOR_WHITE);
        }
    }
}

static void draw_big_colon(lv_obj_t *parent,
                           int32_t x,
                           int32_t y,
                           int32_t scale)
{
    create_filled_rect(parent,
                       x,
                       y + 2 * scale,
                       scale - 1,
                       scale - 1,
                       1,
                       UI_COLOR_WHITE);

    create_filled_rect(parent,
                       x,
                       y + 4 * scale,
                       scale - 1,
                       scale - 1,
                       1,
                       UI_COLOR_WHITE);
}

static void draw_big_time(lv_obj_t *parent,
                          uint8_t hour,
                          uint8_t minute,
                          uint8_t second,
                          bool colon_visible)
{
    const int32_t scale = 6;
    const int32_t digit_w = 4 * scale;
    const int32_t colon_w = scale;
    const int32_t glyph_h = 7 * scale;
    const int32_t gap = 3;
    const int32_t total_w = digit_w * 6 + colon_w * 2 + gap * 7;
    int32_t area_w = lv_obj_get_width(parent);
    int32_t area_h = lv_obj_get_height(parent);
    int32_t x = (area_w - total_w) / 2;
    const int32_t y = (area_h - glyph_h) / 2;

    uint8_t digits[] = {
        hour / 10,
        hour % 10,
        minute / 10,
        minute % 10,
        second / 10,
        second % 10,
    };

    draw_big_digit(parent, x, y, digits[0], scale);
    x += digit_w + gap;

    draw_big_digit(parent, x, y, digits[1], scale);
    x += digit_w + gap;

    if (colon_visible) {
        draw_big_colon(parent, x, y, scale);
    }
    x += colon_w + gap;

    draw_big_digit(parent, x, y, digits[2], scale);
    x += digit_w + gap;

    draw_big_digit(parent, x, y, digits[3], scale);
    x += digit_w + gap;

    if (colon_visible) {
        draw_big_colon(parent, x, y, scale);
    }
    x += colon_w + gap;

    draw_big_digit(parent, x, y, digits[4], scale);
    x += digit_w + gap;

    draw_big_digit(parent, x, y, digits[5], scale);
}

static lv_color_t icon_pixel_color(char pixel)
{
    switch (pixel) {
    case 'Y':
        return UI_COLOR_YELLOW;
    case 'B':
        return UI_COLOR_BLUE;
    case 'C':
        return UI_COLOR_CYAN;
    case 'G':
        return lv_color_hex(0xBBBBBB);
    case 'W':
    default:
        return UI_COLOR_WHITE;
    }
}

static void draw_icon_map(lv_obj_t *parent,
                          const char *map[16],
                          int32_t x,
                          int32_t y,
                          int32_t scale)
{
    for (int32_t row = 0; row < 16; row++) {
        for (int32_t col = 0; col < 16; col++) {
            char pixel = map[row][col];

            if (pixel == '.') {
                continue;
            }

            create_filled_rect(parent,
                               x + col * scale,
                               y + row * scale,
                               scale,
                               scale,
                               0,
                               icon_pixel_color(pixel));
        }
    }
}

static const unsigned char weather_sunny_32[] = {
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x01, 0x80, 0x00,
    0x00, 0x01, 0x80, 0x00,
    0x00, 0x01, 0x80, 0x00,
    0x00, 0x01, 0x80, 0x00,
    0x04, 0x01, 0x80, 0x20,
    0x02, 0x01, 0x80, 0x40,
    0x01, 0x01, 0x80, 0x80,
    0x00, 0x87, 0xe1, 0x00,
    0x00, 0x5f, 0xfa, 0x00,
    0x00, 0x3f, 0xfc, 0x00,
    0x00, 0x7f, 0xfe, 0x00,
    0x00, 0x7f, 0xfe, 0x00,
    0x00, 0xff, 0xff, 0x00,
    0x00, 0xff, 0xff, 0x00,
    0x7f, 0xff, 0xff, 0xfe,
    0x7f, 0xff, 0xff, 0xfe,
    0x00, 0xff, 0xff, 0x00,
    0x00, 0xff, 0xff, 0x00,
    0x00, 0x7f, 0xfe, 0x00,
    0x00, 0x7f, 0xfe, 0x00,
    0x00, 0x3f, 0xfc, 0x00,
    0x00, 0x5f, 0xfa, 0x00,
    0x00, 0x87, 0xe1, 0x00,
    0x01, 0x01, 0x80, 0x80,
    0x02, 0x01, 0x80, 0x40,
    0x04, 0x01, 0x80, 0x20,
    0x00, 0x01, 0x80, 0x00,
    0x00, 0x01, 0x80, 0x00,
    0x00, 0x01, 0x80, 0x00,
    0x00, 0x01, 0x80, 0x00,
    0x00, 0x00, 0x00, 0x00,
};

static bool weather_sunny_pixel(uint8_t x, uint8_t y)
{
    uint8_t byte = weather_sunny_32[(uint16_t)y * 4U + (uint16_t)x / 8U];
    uint8_t mask = (uint8_t)(0x80U >> (x % 8U));
    return (byte & mask) != 0;
}

static void draw_sunny_icon(lv_obj_t *parent)
{
    const int32_t ox = 1;
    const int32_t oy = 0;

    for (uint8_t y = 0; y < 32; y++) {
        uint8_t run_start = 0;
        bool in_run = false;

        for (uint8_t x = 0; x <= 32; x++) {
            bool pixel = x < 32 && weather_sunny_pixel(x, y);

            if (pixel && !in_run) {
                run_start = x;
                in_run = true;
            } else if ((!pixel || x == 32) && in_run) {
                create_filled_rect(parent,
                                   ox + run_start,
                                   oy + y,
                                   (int32_t)x - run_start,
                                   1,
                                   0,
                                   UI_COLOR_ORANGE);
                in_run = false;
            }
        }
    }
}

static const char *weather_cloudy_16[16] = {
    "................",
    "......YYYY......",
    ".....YYYYYY.....",
    "....YYYYYYYY....",
    ".....YYYY.WWW...",
    ".......WWWWWWW..",
    "......WWWWWWWWW.",
    "....WWWWWWWWWWW.",
    "...WWWWWWWWWWWWW",
    "...WWWWWWWWWWWWW",
    "....WWWWWWWWWWW.",
    "......WWWWWWWW..",
    "................",
    "................",
    "................",
    "................",
};

static const char *weather_overcast_16[16] = {
    "................",
    "................",
    "................",
    "......GGGG......",
    "....GGGGGGGG....",
    "...GGGGGGGGGG...",
    "..GGGGGGGGGGGG..",
    ".GGGGGGGGGGGGGG.",
    ".GGGGGGGGGGGGGG.",
    "..GGGGGGGGGGGG..",
    "...GGGGGGGGGG...",
    "....GGGGGGGG....",
    "......GGGG......",
    "................",
    "................",
    "................",
};

static const char *weather_rain_16[16] = {
    "................",
    "................",
    "......WWWW......",
    "....WWWWWWWW....",
    "...WWWWWWWWWW...",
    "..WWWWWWWWWWWW..",
    ".WWWWWWWWWWWWWW.",
    ".WWWWWWWWWWWWWW.",
    "..WWWWWWWWWWWW..",
    "...WWWWWWWWWW...",
    "................",
    "...B...B...B....",
    "....B...B...B...",
    "...B...B...B....",
    "....B...B...B...",
    "................",
};

static const char *weather_snow_16[16] = {
    "................",
    "................",
    "......WWWW......",
    "....WWWWWWWW....",
    "...WWWWWWWWWW...",
    "..WWWWWWWWWWWW..",
    ".WWWWWWWWWWWWWW.",
    ".WWWWWWWWWWWWWW.",
    "..WWWWWWWWWWWW..",
    "...WWWWWWWWWW...",
    "................",
    "...C...C...C....",
    "..CCC.CCC.CCC...",
    "...C...C...C....",
    "................",
    "................",
};

static void draw_weather_icon(lv_obj_t *parent, ui_weather_t weather)
{
    switch (weather) {
    case UI_WEATHER_SUNNY:
        draw_sunny_icon(parent);
        break;

    case UI_WEATHER_CLOUDY:
        draw_icon_map(parent, weather_cloudy_16, 1, 0, 2);
        break;

    case UI_WEATHER_OVERCAST:
        draw_icon_map(parent, weather_overcast_16, 1, 0, 2);
        break;

    case UI_WEATHER_RAIN:
        draw_icon_map(parent, weather_rain_16, 1, 0, 2);
        break;

    case UI_WEATHER_SNOW:
        draw_icon_map(parent, weather_snow_16, 1, 0, 2);
        break;

    default:
        draw_icon_map(parent, weather_cloudy_16, 1, 0, 2);
        break;
    }
}

static lv_obj_t *create_wifi_icon(lv_obj_t *parent)
{
    /*
     * parent ??24x24??
     * WiFi ?????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????18x18????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????
     */
    lv_obj_t *box = create_area(parent, 3, 3, 18, 18);

    static const lv_point_precise_t arc1[] = {
        {2, 8},
        {5, 5},
        {9, 4},
        {13, 5},
        {16, 8},
    };

    static const lv_point_precise_t arc2[] = {
        {5, 11},
        {7, 9},
        {9, 8},
        {11, 9},
        {13, 11},
    };

    create_line(box, arc1, 5, UI_COLOR_WHITE, 2);
    create_line(box, arc2, 5, UI_COLOR_WHITE, 2);

    /*
     * WiFi ??????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????
     */
    lv_obj_t *dot = lv_obj_create(box);
    lv_obj_remove_style_all(dot);

    lv_obj_set_size(dot, 4, 4);
    lv_obj_set_pos(dot, 7, 14);

    lv_obj_set_style_bg_color(dot, UI_COLOR_WHITE, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);

    lv_obj_clear_flag(dot, LV_OBJ_FLAG_SCROLLABLE);

    return box;
}

static lv_obj_t *create_bluetooth_icon(lv_obj_t *parent)
{
    /*
     * parent ??24x24??
     * ?????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????18x18????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????????
     */
    lv_obj_t *box = create_area(parent, 3, 3, 18, 18);

    static const lv_point_precise_t mid[] = {
        {9, 2},
        {9, 16},
    };

    static const lv_point_precise_t upper[] = {
        {9, 2},
        {14, 6},
        {9, 9},
        {5, 6},
    };

    static const lv_point_precise_t lower_right[] = {
        {9, 9},
        {14, 12},
        {9, 16},
    };

    static const lv_point_precise_t lower_left[] = {
        {5, 12},
        {9, 9},
    };

    create_line(box, mid, 2, UI_COLOR_WHITE, 2);
    create_line(box, upper, 4, UI_COLOR_WHITE, 2);
    create_line(box, lower_right, 3, UI_COLOR_WHITE, 2);
    create_line(box, lower_left, 2, UI_COLOR_WHITE, 2);

    return box;
}

static void glyph_line(lv_obj_t *parent,
    int32_t x1,
    int32_t y1,
    int32_t x2,
    int32_t y2)
{
const lv_point_precise_t p[] = {
{x1, y1},
{x2, y2},
};

create_line(parent, p, 2, UI_COLOR_WHITE, 2);
}

static void draw_glyph_zhou(lv_obj_t *obj)
{
glyph_line(obj, 4, 3, 20, 3);
glyph_line(obj, 4, 3, 4, 21);
glyph_line(obj, 20, 3, 20, 21);

glyph_line(obj, 8, 7, 16, 7);
glyph_line(obj, 12, 5, 12, 12);
glyph_line(obj, 7, 11, 17, 11);

glyph_line(obj, 8, 14, 16, 14);
glyph_line(obj, 8, 14, 8, 20);
glyph_line(obj, 16, 14, 16, 20);
glyph_line(obj, 8, 20, 16, 20);
}

static void draw_glyph_yi(lv_obj_t *obj)
{
glyph_line(obj, 5, 12, 19, 12);
}

static void draw_glyph_er(lv_obj_t *obj)
{
glyph_line(obj, 6, 8, 18, 8);
glyph_line(obj, 4, 17, 20, 17);
}

static void draw_glyph_san(lv_obj_t *obj)
{
glyph_line(obj, 6, 6, 18, 6);
glyph_line(obj, 7, 12, 17, 12);
glyph_line(obj, 4, 19, 20, 19);
}

static void draw_glyph_si(lv_obj_t *obj)
{
glyph_line(obj, 5, 5, 19, 5);
glyph_line(obj, 5, 5, 5, 19);
glyph_line(obj, 19, 5, 19, 19);
glyph_line(obj, 5, 19, 19, 19);

glyph_line(obj, 10, 7, 10, 16);
glyph_line(obj, 14, 7, 14, 16);
}

static void draw_glyph_wu(lv_obj_t *obj)
{
glyph_line(obj, 5, 5, 19, 5);
glyph_line(obj, 8, 5, 7, 12);
glyph_line(obj, 7, 12, 17, 12);
glyph_line(obj, 17, 12, 16, 19);
glyph_line(obj, 4, 19, 20, 19);
}

static void draw_glyph_liu(lv_obj_t *obj)
{
glyph_line(obj, 12, 4, 12, 7);
glyph_line(obj, 5, 10, 19, 10);
glyph_line(obj, 11, 13, 6, 20);
glyph_line(obj, 13, 13, 18, 20);
}

static void draw_glyph_ri(lv_obj_t *obj)
{
glyph_line(obj, 6, 4, 18, 4);
glyph_line(obj, 6, 4, 6, 20);
glyph_line(obj, 18, 4, 18, 20);
glyph_line(obj, 6, 20, 18, 20);
glyph_line(obj, 6, 12, 18, 12);
}

static uint8_t get_weekday_index_from_text(const char *text)
{
    if (text == NULL) {
        return 5;
    }

    if (strstr(text, "\xE4\xB8\x80")) return 1;
    if (strstr(text, "\xE4\xBA\x8C")) return 2;
    if (strstr(text, "\xE4\xB8\x89")) return 3;
    if (strstr(text, "\xE5\x9B\x9B")) return 4;
    if (strstr(text, "\xE4\xBA\x94")) return 5;
    if (strstr(text, "\xE5\x85\xAD")) return 6;
    if (strstr(text, "\xE6\x97\xA5")) return 7;
    if (strstr(text, "\xE5\xA4\xA9")) return 7;

    return 5;
}
static void draw_weekday_glyph(lv_obj_t *parent, uint8_t weekday)
{
    lv_obj_t *zhou = create_area(parent, 3, 4, 24, 24);
    draw_glyph_zhou(zhou);

    lv_obj_t *day = create_area(parent, 29, 4, 24, 24);

    switch (weekday) {
        case 1:
            draw_glyph_yi(day);
            break;

        case 2:
            draw_glyph_er(day);
            break;

        case 3:
            draw_glyph_san(day);
            break;

        case 4:
            draw_glyph_si(day);
            break;

        case 5:
            draw_glyph_wu(day);
            break;

        case 6:
            draw_glyph_liu(day);
            break;

        case 7:
            draw_glyph_ri(day);
            break;

        default:
            draw_glyph_wu(day);
            break;
    }
}

static void refresh_weekday(void)
{
    if (g_ui.weekday_label == NULL) {
        return;
    }

    uint8_t weekday = get_weekday_index_from_text(g_data.weekday);

    if (g_ui.weekday_drawn == weekday) {
        return;
    }

    g_ui.weekday_drawn = weekday;
    set_label_text(g_ui.weekday_label, g_data.weekday);
}

static const char *short_date_text(const char *text)
{
    if (text == NULL) {
        return "";
    }

    return text;
}

static void set_cross_visible(lv_obj_t *cross_1,
                              lv_obj_t *cross_2,
                              bool visible)
{
    if (cross_1 == NULL || cross_2 == NULL) {
        return;
    }

    if (visible) {
        lv_obj_remove_flag(cross_1, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(cross_2, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(cross_1);
        lv_obj_move_foreground(cross_2);
    } else {
        lv_obj_add_flag(cross_1, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(cross_2, LV_OBJ_FLAG_HIDDEN);
    }
}

static const char *short_weather_text(const char *text)
{
    if (text == NULL) {
        return "";
    }

    if (strstr(text, "\xE6\x99\xB4")) {
        return "\xE6\x99\xB4";
    }

    if (strstr(text, "\xE9\x98\xB4")) {
        return "\xE9\x98\xB4";
    }

    if (strstr(text, "\xE4\xBA\x91")) {
        return "\xE4\xBA\x91";
    }

    if (strstr(text, "\xE9\x9B\xA8")) {
        return "\xE9\x9B\xA8";
    }

    if (strstr(text, "\xE9\x9B\xAA")) {
        return "\xE9\x9B\xAA";
    }

    return text;
}
static const char *system_weekday_text(int wday)
{
    static const char *days[] = {
        "\xE5\x91\xA8\xE6\x97\xA5",
        "\xE5\x91\xA8\xE4\xB8\x80",
        "\xE5\x91\xA8\xE4\xBA\x8C",
        "\xE5\x91\xA8\xE4\xB8\x89",
        "\xE5\x91\xA8\xE5\x9B\x9B",
        "\xE5\x91\xA8\xE4\xBA\x94",
        "\xE5\x91\xA8\xE5\x85\xAD",
    };

    if (wday < 0 || wday > 6) {
        return days[0];
    }
    return days[wday];
}

static bool system_time_is_valid(const struct tm *timeinfo)
{
    return timeinfo != NULL &&
           timeinfo->tm_year + 1900 >= UI_CLOCK_MIN_VALID_YEAR &&
           timeinfo->tm_year + 1900 <= 2099;
}

static void advance_fallback_time(uint32_t now_tick)
{
    if (!g_manual_time_tick_valid) {
        g_manual_time_last_tick = now_tick;
        g_manual_time_tick_valid = true;
        return;
    }

    uint32_t elapsed = now_tick - g_manual_time_last_tick;
    if (elapsed >= 1000U) {
        uint32_t seconds = elapsed / 1000U;
        advance_clock_seconds(seconds);
        g_manual_time_last_tick += seconds * 1000U;
    }
}
static void refresh_time_from_system(void)
{
    uint32_t now_tick = lv_tick_get();

    if (!g_data.sync_from_system_time) {
        advance_fallback_time(now_tick);
        return;
    }

    time_t now = 0;
    struct tm timeinfo = {0};

    time(&now);
    localtime_r(&now, &timeinfo);

    if (!system_time_is_valid(&timeinfo)) {
        advance_fallback_time(now_tick);
        return;
    }

    g_manual_time_tick_valid = false;

    g_data.hour = (uint8_t)timeinfo.tm_hour;
    g_data.minute = (uint8_t)timeinfo.tm_min;
    g_data.second = (uint8_t)timeinfo.tm_sec;

    char date_buf[sizeof(g_data.date_text)];
    strftime(date_buf, sizeof(date_buf), "%Y-%m-%d", &timeinfo);
    if (strcmp(g_data.date_text, date_buf) != 0) {
        copy_text(g_data.date_text, sizeof(g_data.date_text), date_buf);
        copy_text(g_data.weekday, sizeof(g_data.weekday), system_weekday_text(timeinfo.tm_wday));
        update_lunar_from_date();
    }
}

static void refresh_wifi(void)
{
    set_cross_visible(g_ui.wifi_cross_1,
                      g_ui.wifi_cross_2,
                      !g_data.wifi_connected);
}

static void refresh_bluetooth(void)
{
    set_cross_visible(g_ui.bt_cross_1,
                      g_ui.bt_cross_2,
                      !g_data.bluetooth_connected);
}

static void refresh_weather(void)
{
    if (g_ui.weather_icon_box != NULL && g_ui.weather_drawn != g_data.weather) {
        g_ui.weather_drawn = g_data.weather;
        lv_obj_clean(g_ui.weather_icon_box);
        draw_weather_icon(g_ui.weather_icon_box, g_data.weather);
    }

    set_label_text(g_ui.weather_text_label, short_weather_text(g_data.weather_text));
}

static void refresh_time(void)
{
    uint8_t hour_show = g_data.hour % 24;

    if (!g_data.use_24h) {
        hour_show %= 12;
        if (hour_show == 0) {
            hour_show = 12;
        }
    }

    if (g_ui.time_box == NULL) {
        return;
    }

    if (g_ui.time_drawn_valid &&
        g_ui.time_drawn_hour == hour_show &&
        g_ui.time_drawn_minute == g_data.minute &&
        g_ui.time_drawn_second == g_data.second &&
        g_ui.time_drawn_colon == g_colon_visible) {
        return;
    }

    g_ui.time_drawn_hour = hour_show;
    g_ui.time_drawn_minute = g_data.minute;
    g_ui.time_drawn_second = g_data.second;
    g_ui.time_drawn_colon = g_colon_visible;
    g_ui.time_drawn_valid = true;

    lv_obj_clean(g_ui.time_box);
    draw_big_time(g_ui.time_box,
                  hour_show,
                  g_data.minute,
                  g_data.second,
                  g_colon_visible);
}

static void refresh_alarm(void)
{
    char buf[32];
    uint8_t hour = 0;
    uint8_t minute = 0;

    if (clock_alarm_get_next(&hour, &minute, NULL)) {
        if (g_data.use_24h) {
            snprintf(buf, sizeof(buf), "%u:%02u", hour, minute);
        } else {
            uint8_t display_hour = (uint8_t)(hour % 12);
            if (display_hour == 0) {
                display_hour = 12;
            }
            snprintf(buf,
                     sizeof(buf),
                     "%s %u:%02u",
                     hour < 12 ? "AM" : "PM",
                     display_hour,
                     minute);
        }
    } else {
        snprintf(buf, sizeof(buf), "--:--");
    }

    set_label_text(g_ui.alarm_label, buf);
}

static void refresh_lock(void)
{
    bool unlocked = app_security_is_unlocked();

    g_data.unlocked = unlocked;
    if (unlocked) {
        /* 已解锁 */
        set_label_text(g_ui.lock_label, "\xE5\xB7\xB2\xE8\xA7\xA3\xE9\x94\x81");
    } else {
        /* 未解锁 */
        set_label_text(g_ui.lock_label, "\xE6\x9C\xAA\xE8\xA7\xA3\xE9\x94\x81");
    }

    if (g_ui.lock_icon_box == NULL || !lv_obj_is_valid(g_ui.lock_icon_box)) {
        return;
    }

    if (g_ui.lock_icon_drawn && g_ui.lock_icon_unlocked == unlocked) {
        return;
    }

    lv_obj_clean(g_ui.lock_icon_box);
    if (unlocked) {
        create_open_lock_icon(g_ui.lock_icon_box);
    } else {
        create_lock_icon(g_ui.lock_icon_box);
    }
    g_ui.lock_icon_unlocked = unlocked;
    g_ui.lock_icon_drawn = true;
}

static void refresh_temperature(void)
{
    char buf[24];

    snprintf(buf, sizeof(buf), "%d\xC2\xB0""C", g_data.temperature);
    set_label_text(g_ui.temperature_label, buf);
}

static void refresh_humidity(void)
{
    char buf[24];

    snprintf(buf, sizeof(buf), "%u%%", g_data.humidity);
    set_label_text(g_ui.humidity_label, buf);
}

static void refresh_format(void)
{
    if (g_data.use_24h) {
        set_label_text(g_ui.format_label, "24H");
    } else {
        if (g_data.hour < 12) {
            set_label_text(g_ui.format_label, "AM");
        } else {
            set_label_text(g_ui.format_label, "PM");
        }
    }
}

static void refresh_event_ticker(void)
{
    char text[256];
    size_t len = ui_events_build_tomorrow_ticker(g_data.date_text, text, sizeof(text));
    const char *show;
    const char *cur;
    lv_point_t size;
    int32_t area_w;
    lv_label_long_mode_t mode;
    lv_label_long_mode_t cur_mode;

    if (g_ui.event_box == NULL || g_ui.event_ticker_label == NULL) {
        return;
    }

    if (len == 0) {
        /* 明日无事 */
        show = "\xE6\x98\x8E\xE6\x97\xA5\xE6\x97\xA0\xE4\xBA\x8B";
    } else {
        show = text;
    }

    /*
     * Clock timer refreshes every 1s. Re-setting long_mode deletes the
     * scroll anim and resets offset to 0, so only update when text changes.
     */
    cur = lv_label_get_text(g_ui.event_ticker_label);
    if (cur != NULL && strcmp(cur, show) == 0) {
        return;
    }

    lv_label_set_text(g_ui.event_ticker_label, show);
    lv_obj_remove_flag(g_ui.event_ticker_label, LV_OBJ_FLAG_HIDDEN);

    /* Single-line width; scroll horizontally only when text overflows. */
    lv_text_get_size(&size,
                     show,
                     UI_CLOCK_FONT_NORMAL,
                     0,
                     0,
                     LV_COORD_MAX,
                     LV_TEXT_FLAG_NONE);
    area_w = lv_obj_get_content_width(g_ui.event_ticker_label);
    if (area_w <= 0) {
        area_w = 224;
    }

    if (size.x > area_w) {
        /* ~20 px/s; avoid lv_anim_speed*() — its max duration is capped at 10s. */
        uint32_t ms = (uint32_t)((size.x * 1000) / 20);
        if (ms < 5000U) {
            ms = 5000U;
        } else if (ms > 45000U) {
            ms = 45000U;
        }
        lv_obj_set_style_anim_duration(g_ui.event_ticker_label, ms, 0);
        mode = LV_LABEL_LONG_SCROLL_CIRCULAR;
    } else {
        mode = LV_LABEL_LONG_CLIP;
    }

    cur_mode = lv_label_get_long_mode(g_ui.event_ticker_label);
    if (cur_mode != mode) {
        lv_label_set_long_mode(g_ui.event_ticker_label, mode);
    }
}

static void ui_clock_refresh_no_lock(void)
{
    if (!g_clock_screen_active || g_ui.root == NULL || !lv_obj_is_valid(g_ui.root)) {
        return;
    }

    refresh_time_from_system();

    refresh_wifi();
    refresh_bluetooth();

    refresh_weekday();

    refresh_weather();

    set_label_text(g_ui.solar_term_label, g_data.solar_term);
    set_label_text(g_ui.date_label, short_date_text(g_data.date_text));
    set_label_text(g_ui.lunar_date_label, g_data.lunar_date_text);

    refresh_time();
    refresh_alarm();
    refresh_lock();
    refresh_temperature();
    refresh_humidity();
    refresh_format();
    refresh_event_ticker();
}

static void ui_clock_timer_cb(lv_timer_t *timer)
{
    (void)timer;

    g_colon_visible = !g_colon_visible;
    ui_clock_refresh_no_lock();
}

static void ui_clock_open_menu_async(void *user_data)
{
    (void)user_data;
    g_clock_screen_active = false;
    g_ui.root = NULL;
    ui_menu_create();
}

static void ui_menu_open_remote_async(void *user_data)
{
    (void)user_data;
    ui_clock_leave_for_page();
    ui_menu_create();
}

esp_err_t ui_menu_open_remote(void)
{
    if (!app_security_is_unlocked()) {
        return ESP_ERR_INVALID_STATE;
    }

    lv_async_call(ui_menu_open_remote_async, NULL);
    return ESP_OK;
}

static void ui_clock_open_lock_async(void *user_data)
{
    (void)user_data;
    g_clock_screen_active = false;
    g_ui.root = NULL;
    ui_lock_create();
}

static void ui_clock_alert_hide_cb(lv_timer_t *timer)
{
    (void)timer;
    if (g_ui.alert_label != NULL && lv_obj_is_valid(g_ui.alert_label)) {
        lv_obj_add_flag(g_ui.alert_label, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_ui.alert_timer != NULL) {
        lv_timer_delete(g_ui.alert_timer);
        g_ui.alert_timer = NULL;
    }
}

static void ui_clock_show_menu_alert(void)
{
    if (g_ui.alert_label == NULL || !lv_obj_is_valid(g_ui.alert_label)) {
        return;
    }

    lv_obj_remove_flag(g_ui.alert_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_ui.alert_label);
    lv_obj_invalidate(g_ui.alert_label);

    if (g_ui.alert_timer != NULL) {
        lv_timer_delete(g_ui.alert_timer);
        g_ui.alert_timer = NULL;
    }
    g_ui.alert_timer = lv_timer_create(ui_clock_alert_hide_cb, UI_CLOCK_ALERT_MS, NULL);
    lv_timer_set_repeat_count(g_ui.alert_timer, 1);
}

static void ui_clock_menu_clicked(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }

    if (!app_security_is_unlocked()) {
        ui_clock_show_menu_alert();
        return;
    }

    if (g_ui.timer != NULL) {
        lv_timer_delete(g_ui.timer);
        g_ui.timer = NULL;
    }

    lv_async_call(ui_clock_open_menu_async, NULL);
}

static void ui_clock_lock_btn_clicked(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }

    if (app_security_is_unlocked()) {
        (void)app_security_lock();
        refresh_lock();
        return;
    }

    if (g_ui.timer != NULL) {
        lv_timer_delete(g_ui.timer);
        g_ui.timer = NULL;
    }

    lv_async_call(ui_clock_open_lock_async, NULL);
}

void ui_clock_create(lv_obj_t *parent)
{
    if (parent == NULL) {
        return;
    }

    if (g_ui.timer != NULL) {
        lv_timer_delete(g_ui.timer);
        g_ui.timer = NULL;
    }

    if (g_ui.alert_timer != NULL) {
        lv_timer_delete(g_ui.alert_timer);
        g_ui.alert_timer = NULL;
    }

    if (g_ui.root != NULL && lv_obj_is_valid(g_ui.root)) {
        lv_obj_delete(g_ui.root);
    }

    memset(&g_ui, 0, sizeof(g_ui));
    g_clock_screen_active = true;

    g_ui.root = create_area(parent, 0, 0, 320, 240);
    parent = g_ui.root;

    lv_obj_set_style_bg_color(parent, UI_COLOR_BG, 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);

    /* Status bar (WiFi / BT / alarm / lock) | content separator */
    {
        static const lv_point_precise_t sep[] = {
            {0, 34}, {320, 34},
        };
        create_line(parent, sep, 2, UI_COLOR_WHITE, 2);
    }

    lv_obj_t *wifi_area = create_area(parent, 4, 4, 28, 28);
    g_ui.wifi_icon = create_wifi_icon(wifi_area);
    create_cross_lines(wifi_area, &g_ui.wifi_cross_1, &g_ui.wifi_cross_2);

    lv_obj_t *bt_area = create_area(parent, 36, 4, 28, 28);
    g_ui.bt_icon = create_bluetooth_icon(bt_area);
    create_cross_lines(bt_area, &g_ui.bt_cross_1, &g_ui.bt_cross_2);

    lv_obj_t *alarm_area = create_area(parent, 68, 4, 128, 28);
    create_alarm_icon(alarm_area);
    lv_obj_t *alarm_text_area = create_area(alarm_area, 24, 0, 104, 28);
    g_ui.alarm_label = create_label(alarm_text_area,
                                    UI_CLOCK_FONT_NORMAL,
                                    LV_TEXT_ALIGN_CENTER);

    lv_obj_t *lock_area = create_area(parent, 204, 4, 92, 28);
    g_ui.lock_icon_box = create_area(lock_area, 0, 0, 24, 28);
    g_ui.lock_icon_drawn = false;
    g_ui.lock_icon_unlocked = false;
    create_lock_icon(g_ui.lock_icon_box);
    lv_obj_t *lock_text_area = create_area(lock_area, 24, 0, 68, 28);
    g_ui.lock_label = create_label(lock_text_area,
                                   UI_CLOCK_FONT_NORMAL,
                                   LV_TEXT_ALIGN_CENTER);

    /* Top-right of status bar; avoid create_label() CENTER align (was off-screen). */
    g_ui.alert_label = lv_label_create(parent);
    lv_obj_set_align(g_ui.alert_label, LV_ALIGN_TOP_LEFT);
    lv_obj_set_pos(g_ui.alert_label, 298, 2);
    lv_obj_set_size(g_ui.alert_label, 22, 30);
    lv_obj_clear_flag(g_ui.alert_label, LV_OBJ_FLAG_CLICKABLE);
    lv_label_set_long_mode(g_ui.alert_label, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_font(g_ui.alert_label, UI_CLOCK_FONT_NORMAL, 0);
    lv_obj_set_style_text_color(g_ui.alert_label, UI_COLOR_RED, 0);
    lv_obj_set_style_text_align(g_ui.alert_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(g_ui.alert_label, "!");
    lv_obj_add_flag(g_ui.alert_label, LV_OBJ_FLAG_HIDDEN);
    g_ui.alert_timer = NULL;

    g_ui.weekday_box = create_area(parent, 148, 168, 60, 32);
    g_ui.weekday_label = create_label(g_ui.weekday_box,
                                      UI_CLOCK_FONT_NORMAL,
                                      LV_TEXT_ALIGN_CENTER);
    g_ui.weekday_drawn = 0xFF;

    lv_obj_t *weather_area = create_area(parent, 244, 124, 72, 36);

    g_ui.weather_icon_box = create_area(weather_area, 0, 2, 34, 32);
    g_ui.weather_drawn = 0xFF;

    lv_obj_t *weather_text_area = create_area(weather_area, 34, 2, 38, 32);
    g_ui.weather_text_label = create_label(weather_text_area,
                                           UI_CLOCK_FONT_NORMAL,
                                           LV_TEXT_ALIGN_CENTER);

    lv_obj_t *solar_area = create_area(parent, 148, 204, 60, 32);
    g_ui.solar_term_label = create_label(solar_area,
                                         UI_CLOCK_FONT_NORMAL,
                                         LV_TEXT_ALIGN_CENTER);

    /* Event ticker: below status separator, above clock; stop before temp column. */
    g_ui.event_box = create_area(parent, 4, 36, 236, 30);
    lv_obj_set_style_border_width(g_ui.event_box, 2, 0);
    lv_obj_set_style_border_color(g_ui.event_box, UI_COLOR_WHITE, 0);
    lv_obj_set_style_border_opa(g_ui.event_box, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_ui.event_box, 0, 0);
    lv_obj_set_style_pad_left(g_ui.event_box, 4, 0);
    lv_obj_set_style_pad_right(g_ui.event_box, 4, 0);
    lv_obj_set_style_pad_top(g_ui.event_box, 1, 0);
    lv_obj_set_style_pad_bottom(g_ui.event_box, 1, 0);
    lv_obj_set_style_clip_corner(g_ui.event_box, true, 0);
    g_ui.event_icon_box = NULL;
    g_ui.event_ticker_label = create_label(g_ui.event_box, UI_CLOCK_FONT_NORMAL, LV_TEXT_ALIGN_LEFT);
    lv_obj_set_width(g_ui.event_ticker_label, 224);
    lv_obj_set_height(g_ui.event_ticker_label, lv_font_get_line_height(UI_CLOCK_FONT_NORMAL));
    lv_obj_align(g_ui.event_ticker_label, LV_ALIGN_LEFT_MID, 0, 0);
    lv_label_set_long_mode(g_ui.event_ticker_label, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_anim_duration(g_ui.event_ticker_label, 10000, 0);

    /* Width stops before format_area (x=200) so seconds are not covered. */
    lv_obj_t *time_area = create_area(parent, 4, 68, 192, 96);
    g_ui.time_box = time_area;

    lv_obj_t *temp_area = create_area(parent, 244, 40, 72, 36);
    create_thermo_icon(temp_area);
    lv_obj_t *temp_text_area = create_area(temp_area, 24, 0, 48, 36);
    g_ui.temperature_label = create_label(temp_text_area,
                                          UI_CLOCK_FONT_SMALL,
                                          LV_TEXT_ALIGN_CENTER);

    lv_obj_t *humidity_area = create_area(parent, 244, 82, 72, 36);
    create_humidity_icon(humidity_area);
    lv_obj_t *humidity_text_area = create_area(humidity_area, 24, 0, 48, 36);
    g_ui.humidity_label = create_label(humidity_text_area,
                                       UI_CLOCK_FONT_SMALL,
                                       LV_TEXT_ALIGN_CENTER);

    lv_obj_t *format_area = create_area(parent, 200, 128, 40, 36);
    g_ui.format_label = create_label(format_area,
                                     UI_CLOCK_FONT_SMALL,
                                     LV_TEXT_ALIGN_CENTER);

    lv_obj_t *date_area = create_area(parent, 4, 168, 140, 32);
    g_ui.date_label = create_label(date_area,
                                   UI_CLOCK_FONT_NORMAL,
                                   LV_TEXT_ALIGN_CENTER);

    lv_obj_t *lunar_area = create_area(parent, 4, 204, 140, 32);
    g_ui.lunar_date_label = create_label(lunar_area,
                                         UI_CLOCK_FONT_NORMAL,
                                         LV_TEXT_ALIGN_CENTER);

    g_ui.lock_btn = create_area(parent, 284, 168, 32, 32);
    lv_obj_set_style_border_width(g_ui.lock_btn, 1, 0);
    lv_obj_set_style_border_color(g_ui.lock_btn, UI_COLOR_WHITE, 0);
    lv_obj_set_style_border_opa(g_ui.lock_btn, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_ui.lock_btn, 6, 0);
    lv_obj_add_flag(g_ui.lock_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(g_ui.lock_btn, ui_clock_lock_btn_clicked, LV_EVENT_CLICKED, NULL);
    create_lock_icon(g_ui.lock_btn);

    g_ui.menu_box = create_area(parent, 284, 204, 32, 32);
    lv_obj_set_style_border_width(g_ui.menu_box, 1, 0);
    lv_obj_set_style_border_color(g_ui.menu_box, UI_COLOR_WHITE, 0);
    lv_obj_set_style_border_opa(g_ui.menu_box, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_ui.menu_box, 6, 0);
    lv_obj_add_flag(g_ui.menu_box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(g_ui.menu_box, ui_clock_menu_clicked, LV_EVENT_CLICKED, NULL);
    create_menu_icon(g_ui.menu_box);

    lv_obj_update_layout(parent);
    ui_clock_refresh_no_lock();

    g_ui.timer = lv_timer_create(ui_clock_timer_cb, 1000, NULL);
}

static void update_lunar_from_date(void)
{
    unsigned year = 0;
    unsigned month = 0;
    unsigned day = 0;

    if (sscanf(g_data.date_text, "%u-%u-%u", &year, &month, &day) != 3) {
        return;
    }

    ui_lunar_calendar_from_solar((uint16_t)year,
                                 (uint8_t)month,
                                 (uint8_t)day,
                                 g_data.lunar_date_text,
                                 sizeof(g_data.lunar_date_text),
                                 g_data.solar_term,
                                 sizeof(g_data.solar_term));
}
static void ui_clock_apply_data(const ui_clock_data_t *data)
{
    if (data == NULL) {
        return;
    }

    g_data.wifi_connected = data->wifi_connected;
    g_data.wifi_strength = data->wifi_strength;

    g_data.bluetooth_connected = data->bluetooth_connected;

    g_data.weather = data->weather;

    g_data.alarm_enabled = data->alarm_enabled;
    g_data.alarm_hour = data->alarm_hour;
    g_data.alarm_minute = data->alarm_minute;

    g_data.unread_count = data->unread_count;
    g_data.smoke_value = data->smoke_value;

    g_data.unlocked = data->unlocked;

    g_data.temperature = data->temperature;
    g_data.humidity = data->humidity;

    g_data.use_24h = data->use_24h;

    g_data.sync_from_system_time = data->sync_from_system_time;

    copy_text(g_data.weekday,
              sizeof(g_data.weekday),
              data->weekday);

    copy_text(g_data.weather_text,
              sizeof(g_data.weather_text),
              data->weather_text);

    copy_text(g_data.solar_term,
              sizeof(g_data.solar_term),
              data->solar_term);

    copy_text(g_data.date_text,
              sizeof(g_data.date_text),
              data->date_text);

    copy_text(g_data.lunar_date_text,
              sizeof(g_data.lunar_date_text),
              data->lunar_date_text);

    if (g_data.sync_from_system_time) {
        /* Keep wall-clock ownership in refresh_time_from_system().
         * Callers that only update smoke/temp/etc. must not freeze the
         * fallback tick by rewriting hour/minute/second snapshots. */
        refresh_time_from_system();
    } else {
        g_data.hour = data->hour;
        g_data.minute = data->minute;
        g_data.second = data->second;
        reset_manual_time_tick();
        update_lunar_from_date();
    }
}

void ui_clock_set_data_silent(const ui_clock_data_t *data)
{
    ui_clock_apply_data(data);
}

void ui_clock_set_data(const ui_clock_data_t *data)
{
    if (data == NULL) {
        return;
    }

    ui_clock_apply_data(data);

    if (g_clock_screen_active && lvgl_port_lock(100)) {
        ui_clock_refresh_no_lock();
        lvgl_port_unlock();
    }
}

void ui_clock_get_data(ui_clock_data_t *data)
{
    if (data == NULL) {
        return;
    }

    refresh_time_from_system();
    memcpy(data, &g_data, sizeof(ui_clock_data_t));
}

void ui_clock_set_time(uint8_t hour, uint8_t minute, uint8_t second)
{
    g_data.sync_from_system_time = false;

    g_data.hour = hour;
    g_data.minute = minute;
    g_data.second = second;
    reset_manual_time_tick();

    if (g_clock_screen_active && lvgl_port_lock(100)) {
        ui_clock_refresh_no_lock();
        lvgl_port_unlock();
    }
}

void ui_clock_update(void)
{
    if (g_clock_screen_active && lvgl_port_lock(100)) {
        ui_clock_refresh_no_lock();
        lvgl_port_unlock();
    }
}

bool ui_clock_is_active(void)
{
    return g_clock_screen_active;
}

void ui_clock_leave_for_page(void)
{
    if (g_ui.timer != NULL) {
        lv_timer_delete(g_ui.timer);
        g_ui.timer = NULL;
    }
    g_clock_screen_active = false;
    g_ui.root = NULL;
}






