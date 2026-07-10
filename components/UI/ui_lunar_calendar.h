#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

bool ui_lunar_calendar_from_solar(uint16_t year,
                                  uint8_t month,
                                  uint8_t day,
                                  char *lunar_text,
                                  size_t lunar_size,
                                  char *solar_term_text,
                                  size_t solar_term_size);

#ifdef __cplusplus
}
#endif