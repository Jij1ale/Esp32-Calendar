#include "ui_lunar_calendar.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

#define LUNAR_BASE_YEAR 1900
#define LUNAR_MAX_YEAR  2100

static const uint32_t k_lunar_info[] = {
    0x04bd8,0x04ae0,0x0a570,0x054d5,0x0d260,0x0d950,0x16554,0x056a0,0x09ad0,0x055d2,
    0x04ae0,0x0a5b6,0x0a4d0,0x0d250,0x1d255,0x0b540,0x0d6a0,0x0ada2,0x095b0,0x14977,
    0x04970,0x0a4b0,0x0b4b5,0x06a50,0x06d40,0x1ab54,0x02b60,0x09570,0x052f2,0x04970,
    0x06566,0x0d4a0,0x0ea50,0x06e95,0x05ad0,0x02b60,0x186e3,0x092e0,0x1c8d7,0x0c950,
    0x0d4a0,0x1d8a6,0x0b550,0x056a0,0x1a5b4,0x025d0,0x092d0,0x0d2b2,0x0a950,0x0b557,
    0x06ca0,0x0b550,0x15355,0x04da0,0x0a5b0,0x14573,0x052b0,0x0a9a8,0x0e950,0x06aa0,
    0x0aea6,0x0ab50,0x04b60,0x0aae4,0x0a570,0x05260,0x0f263,0x0d950,0x05b57,0x056a0,
    0x096d0,0x04dd5,0x04ad0,0x0a4d0,0x0d4d4,0x0d250,0x0d558,0x0b540,0x0b6a0,0x195a6,
    0x095b0,0x049b0,0x0a974,0x0a4b0,0x0b27a,0x06a50,0x06d40,0x0af46,0x0ab60,0x09570,
    0x04af5,0x04970,0x064b0,0x074a3,0x0ea50,0x06b58,0x05ac0,0x0ab60,0x096d5,0x092e0,
    0x0c960,0x0d954,0x0d4a0,0x0da50,0x07552,0x056a0,0x0abb7,0x025d0,0x092d0,0x0cab5,
    0x0a950,0x0b4a0,0x0baa4,0x0ad50,0x055d9,0x04ba0,0x0a5b0,0x15176,0x052b0,0x0a930,
    0x07954,0x06aa0,0x0ad50,0x05b52,0x04b60,0x0a6e6,0x0a4e0,0x0d260,0x0ea65,0x0d530,
    0x05aa0,0x076a3,0x096d0,0x04afb,0x04ad0,0x0a4d0,0x1d0b6,0x0d250,0x0d520,0x0dd45,
    0x0b5a0,0x056d0,0x055b2,0x049b0,0x0a577,0x0a4b0,0x0aa50,0x1b255,0x06d20,0x0ada0,
    0x14b63,0x09370,0x049f8,0x04970,0x064b0,0x168a6,0x0ea50,0x06b20,0x1a6c4,0x0aae0,
    0x0a2e0,0x0d2e3,0x0c960,0x0d557,0x0d4a0,0x0da50,0x05d55,0x056a0,0x0a6d0,0x055d4,
    0x052d0,0x0a9b8,0x0a950,0x0b4a0,0x0b6a6,0x0ad50,0x055a0,0x0aba4,0x0a5b0,0x052b0,
    0x0b273,0x06930,0x07337,0x06aa0,0x0ad50,0x14b55,0x04b60,0x0a570,0x054e4,0x0d160,
    0x0e968,0x0d520,0x0daa0,0x16aa6,0x056d0,0x04ae0,0x0a9d4,0x0a2d0,0x0d150,0x0f252,
    0x0d520
};

static const uint32_t k_solar_term_minutes[24] = {
    0, 21208, 42467, 63836, 85337, 107014,
    128867, 150921, 173149, 195551, 218072, 240693,
    263343, 285989, 308563, 331033, 353350, 375494,
    397447, 419210, 440795, 462224, 483532, 504758
};

static const char *k_solar_terms[24] = {
    "\xE5\xB0\x8F\xE5\xAF\x92", "\xE5\xA4\xA7\xE5\xAF\x92", "\xE7\xAB\x8B\xE6\x98\xA5", "\xE9\x9B\xA8\xE6\xB0\xB4", "\xE6\x83\x8A\xE8\x9B\xB0", "\xE6\x98\xA5\xE5\x88\x86",
    "\xE6\xB8\x85\xE6\x98\x8E", "\xE8\xB0\xB7\xE9\x9B\xA8", "\xE7\xAB\x8B\xE5\xA4\x8F", "\xE5\xB0\x8F\xE6\xBB\xA1", "\xE8\x8A\x92\xE7\xA7\x8D", "\xE5\xA4\x8F\xE8\x87\xB3",
    "\xE5\xB0\x8F\xE6\x9A\x91", "\xE5\xA4\xA7\xE6\x9A\x91", "\xE7\xAB\x8B\xE7\xA7\x8B", "\xE5\xA4\x84\xE6\x9A\x91", "\xE7\x99\xBD\xE9\x9C\xB2", "\xE7\xA7\x8B\xE5\x88\x86",
    "\xE5\xAF\x92\xE9\x9C\xB2", "\xE9\x9C\x9C\xE9\x99\x8D", "\xE7\xAB\x8B\xE5\x86\xAC", "\xE5\xB0\x8F\xE9\x9B\xAA", "\xE5\xA4\xA7\xE9\x9B\xAA", "\xE5\x86\xAC\xE8\x87\xB3"
};

static const char *k_lunar_months[12] = {
    "\xE6\xAD\xA3\xE6\x9C\x88", "\xE4\xBA\x8C\xE6\x9C\x88", "\xE4\xB8\x89\xE6\x9C\x88", "\xE5\x9B\x9B\xE6\x9C\x88", "\xE4\xBA\x94\xE6\x9C\x88", "\xE5\x85\xAD\xE6\x9C\x88",
    "\xE4\xB8\x83\xE6\x9C\x88", "\xE5\x85\xAB\xE6\x9C\x88", "\xE4\xB9\x9D\xE6\x9C\x88", "\xE5\x8D\x81\xE6\x9C\x88", "\xE5\x86\xAC\xE6\x9C\x88", "\xE8\x85\x8A\xE6\x9C\x88"
};

static const char *k_lunar_days[30] = {
    "\xE5\x88\x9D\xE4\xB8\x80", "\xE5\x88\x9D\xE4\xBA\x8C", "\xE5\x88\x9D\xE4\xB8\x89", "\xE5\x88\x9D\xE5\x9B\x9B", "\xE5\x88\x9D\xE4\xBA\x94", "\xE5\x88\x9D\xE5\x85\xAD", "\xE5\x88\x9D\xE4\xB8\x83", "\xE5\x88\x9D\xE5\x85\xAB", "\xE5\x88\x9D\xE4\xB9\x9D", "\xE5\x88\x9D\xE5\x8D\x81",
    "\xE5\x8D\x81\xE4\xB8\x80", "\xE5\x8D\x81\xE4\xBA\x8C", "\xE5\x8D\x81\xE4\xB8\x89", "\xE5\x8D\x81\xE5\x9B\x9B", "\xE5\x8D\x81\xE4\xBA\x94", "\xE5\x8D\x81\xE5\x85\xAD", "\xE5\x8D\x81\xE4\xB8\x83", "\xE5\x8D\x81\xE5\x85\xAB", "\xE5\x8D\x81\xE4\xB9\x9D", "\xE4\xBA\x8C\xE5\x8D\x81",
    "\xE5\xBB\xBF\xE4\xB8\x80", "\xE5\xBB\xBF\xE4\xBA\x8C", "\xE5\xBB\xBF\xE4\xB8\x89", "\xE5\xBB\xBF\xE5\x9B\x9B", "\xE5\xBB\xBF\xE4\xBA\x94", "\xE5\xBB\xBF\xE5\x85\xAD", "\xE5\xBB\xBF\xE4\xB8\x83", "\xE5\xBB\xBF\xE5\x85\xAB", "\xE5\xBB\xBF\xE4\xB9\x9D", "\xE4\xB8\x89\xE5\x8D\x81"
};

static bool solar_is_leap(uint16_t year)
{
    return (year % 4U == 0U && year % 100U != 0U) || (year % 400U == 0U);
}

static uint8_t solar_month_days(uint16_t year, uint8_t month)
{
    static const uint8_t days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (month < 1 || month > 12) {
        return 0;
    }
    if (month == 2 && solar_is_leap(year)) {
        return 29;
    }
    return days[month - 1];
}

static int32_t days_before_solar_date(uint16_t year, uint8_t month, uint8_t day)
{
    int32_t days = 0;
    for (uint16_t y = 1900; y < year; ++y) {
        days += solar_is_leap(y) ? 366 : 365;
    }
    for (uint8_t m = 1; m < month; ++m) {
        days += solar_month_days(year, m);
    }
    days += (int32_t)day - 1;
    return days;
}

static uint8_t leap_month(uint16_t lunar_year)
{
    if (lunar_year < LUNAR_BASE_YEAR || lunar_year > LUNAR_MAX_YEAR) {
        return 0;
    }
    return (uint8_t)(k_lunar_info[lunar_year - LUNAR_BASE_YEAR] & 0x0FU);
}

static uint8_t leap_days(uint16_t lunar_year)
{
    uint8_t lm = leap_month(lunar_year);
    if (lm == 0) {
        return 0;
    }
    return (k_lunar_info[lunar_year - LUNAR_BASE_YEAR] & 0x10000U) ? 30 : 29;
}

static uint8_t lunar_month_days(uint16_t lunar_year, uint8_t month)
{
    if (month < 1 || month > 12 || lunar_year < LUNAR_BASE_YEAR || lunar_year > LUNAR_MAX_YEAR) {
        return 0;
    }
    return (k_lunar_info[lunar_year - LUNAR_BASE_YEAR] & (0x10000U >> month)) ? 30 : 29;
}

static uint16_t lunar_year_days(uint16_t lunar_year)
{
    uint16_t days = 348;
    uint32_t info = k_lunar_info[lunar_year - LUNAR_BASE_YEAR];
    for (uint32_t bit = 0x8000U; bit > 0x8U; bit >>= 1) {
        if (info & bit) {
            ++days;
        }
    }
    return days + leap_days(lunar_year);
}

static int32_t solar_term_day(uint16_t year, uint8_t term_index)
{
    double minutes = 125.0 + (double)k_solar_term_minutes[term_index] +
                     525948.766245 * (double)(year - 1900U);
    int32_t days = 5 + (int32_t)floor(minutes / 1440.0);
    uint16_t y = 1900;
    while (true) {
        int32_t yd = solar_is_leap(y) ? 366 : 365;
        if (days < yd) {
            break;
        }
        days -= yd;
        ++y;
    }
    for (uint8_t m = 1; m <= 12; ++m) {
        uint8_t md = solar_month_days(y, m);
        if (days < md) {
            return days + 1;
        }
        days -= md;
    }
    return 0;
}

static void copy_or_empty(char *dst, size_t dst_size, const char *src)
{
    if (dst == NULL || dst_size == 0) {
        return;
    }
    snprintf(dst, dst_size, "%s", src == NULL ? "" : src);
}

bool ui_lunar_calendar_from_solar(uint16_t year,
                                  uint8_t month,
                                  uint8_t day,
                                  char *lunar_text,
                                  size_t lunar_size,
                                  char *solar_term_text,
                                  size_t solar_term_size)
{
    if (year < 1900 || year > 2100 || month < 1 || month > 12 ||
        day < 1 || day > solar_month_days(year, month)) {
        copy_or_empty(lunar_text, lunar_size, "");
        copy_or_empty(solar_term_text, solar_term_size, "");
        return false;
    }

    int32_t offset = days_before_solar_date(year, month, day) -
                     days_before_solar_date(1900, 1, 31);
    if (offset < 0) {
        copy_or_empty(lunar_text, lunar_size, "");
        copy_or_empty(solar_term_text, solar_term_size, "");
        return false;
    }

    uint16_t lunar_year = 1900;
    while (lunar_year <= 2100) {
        uint16_t yd = lunar_year_days(lunar_year);
        if (offset < yd) {
            break;
        }
        offset -= yd;
        ++lunar_year;
    }

    uint8_t lunar_month = 1;
    bool is_leap = false;
    uint8_t lm = leap_month(lunar_year);
    while (lunar_month <= 12) {
        uint8_t md = is_leap ? leap_days(lunar_year) : lunar_month_days(lunar_year, lunar_month);
        if (offset < md) {
            break;
        }
        offset -= md;
        if (lm == lunar_month && !is_leap) {
            is_leap = true;
        } else {
            is_leap = false;
            ++lunar_month;
        }
    }

    uint8_t lunar_day = (uint8_t)offset + 1;
    if (lunar_text != NULL && lunar_size > 0) {
        snprintf(lunar_text,
                 lunar_size,
                 "%s%s%s",
                 is_leap ? "\xE9\x97\xB0" : "",
                 k_lunar_months[lunar_month - 1],
                 k_lunar_days[lunar_day - 1]);
    }

    const char *term_text = "";
    for (uint8_t term_index = 0; term_index < 24; ++term_index) {
        uint8_t term_month = (uint8_t)(term_index / 2U + 1U);
        int32_t term_day = solar_term_day(year, term_index);
        if (term_month == month && term_day == day) {
            term_text = k_solar_terms[term_index];
            break;
        }
        if (term_month > month) {
            break;
        }
    }
    copy_or_empty(solar_term_text, solar_term_size, term_text);

    return true;
}