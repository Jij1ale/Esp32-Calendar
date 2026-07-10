#pragma once

#include <stdint.h>
#include "esp_err.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"

#define LCD_COLOR_BLACK     0x0000
#define LCD_COLOR_WHITE     0xFFFF
#define LCD_COLOR_RED       0xF800
#define LCD_COLOR_GREEN     0x07E0
#define LCD_COLOR_BLUE      0x001F
#define LCD_COLOR_YELLOW    0xFFE0
#define LCD_COLOR_CYAN      0x07FF
#define LCD_COLOR_MAGENTA   0xF81F
#define LCD_COLOR_GRAY      0x8410
#define LCD_COLOR_ORANGE    0xFD20

esp_err_t lcd_init(void);

esp_err_t lcd_fill(uint16_t color);
esp_err_t lcd_fill_rect(int x, int y, int w, int h, uint16_t color);

esp_err_t lcd_draw_pixel(int x, int y, uint16_t color);
esp_err_t lcd_draw_hline(int x, int y, int w, uint16_t color);
esp_err_t lcd_draw_vline(int x, int y, int h, uint16_t color);
esp_err_t lcd_draw_line(int x0, int y0, int x1, int y1, uint16_t color);

esp_err_t lcd_draw_rect(int x, int y, int w, int h, uint16_t color);

esp_err_t lcd_draw_circle(int x0, int y0, int r, uint16_t color);
esp_err_t lcd_fill_circle(int x0, int y0, int r, uint16_t color);

esp_err_t lcd_draw_triangle(
    int x0, int y0,
    int x1, int y1,
    int x2, int y2,
    uint16_t color
);

esp_err_t lcd_draw_char(int x, int y, char ch, uint16_t color, uint16_t bg_color, int size);
esp_err_t lcd_draw_string(int x, int y, const char *str, uint16_t color, uint16_t bg_color, int size);

void lcd_ctp_init(void);
bool lcd_ctp_get_xy(uint16_t *x, uint16_t *y);
esp_lcd_panel_handle_t lcd_get_panel_handle(void);
esp_lcd_panel_io_handle_t lcd_get_panel_io_handle(void);