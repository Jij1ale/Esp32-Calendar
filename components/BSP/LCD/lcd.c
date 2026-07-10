#include "lcd.h"

#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "driver/i2c.h"

#include "esp_err.h"
#include "esp_log.h"
#include "esp_check.h"

#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_ili9341.h"
#include "esp_heap_caps.h"

#include "freertos/semphr.h"

static const char *TAG = "LCD";
static esp_lcd_panel_handle_t lcd_panel = NULL;
static esp_lcd_panel_io_handle_t io_handle = NULL;
static SemaphoreHandle_t lcd_trans_done_sem = NULL;

#define LCD_PIN_NUM_CS          4
#define LCD_PIN_NUM_RST         5
#define LCD_PIN_NUM_DC          6
#define LCD_PIN_NUM_MOSI        7
#define LCD_PIN_NUM_SCLK        15
#define LCD_PIN_NUM_LED         16
#define LCD_PIN_NUM_MISO        17
#define LCD_PIN_NUM_CTP_SCL     18
#define LCD_PIN_NUM_CTP_RST     8
#define LCD_PIN_NUM_CTP_SDA     19
#define LCD_PIN_NUM_CTP_INT     20
#define LCD_PIN_NUM_SD_CS       9

#define LCD_HOST                SPI2_HOST
#define LCD_H_RES               320
#define LCD_V_RES               240

#define LCD_PIXEL_CLOCK_HZ      (20 * 1000 * 1000)

static void lcd_backlight_on(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = 1ULL << LCD_PIN_NUM_LED,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    gpio_config(&io_conf);

    gpio_set_level(LCD_PIN_NUM_LED, 1);
}

static bool lcd_color_trans_done_cb(
    esp_lcd_panel_io_handle_t panel_io,
    esp_lcd_panel_io_event_data_t *edata,
    void *user_ctx
)
{
    BaseType_t need_yield = pdFALSE;
    SemaphoreHandle_t sem = (SemaphoreHandle_t)user_ctx;

    xSemaphoreGiveFromISR(sem, &need_yield);

    return need_yield == pdTRUE;
}

esp_err_t lcd_init(void)
{
    spi_bus_config_t buscfg = {
        .sclk_io_num = LCD_PIN_NUM_SCLK,
        .mosi_io_num = LCD_PIN_NUM_MOSI,
        .miso_io_num = LCD_PIN_NUM_MISO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = LCD_H_RES * 20 * sizeof(uint16_t),
    };

    ESP_RETURN_ON_ERROR(
        spi_bus_initialize(LCD_HOST, &buscfg, SPI_DMA_CH_AUTO),
        TAG,
        "SPI bus init failed"
    );

    ESP_LOGI(TAG, "SPI bus init done");

    lcd_trans_done_sem = xSemaphoreCreateBinary();
    if (lcd_trans_done_sem == NULL) {
        return ESP_ERR_NO_MEM;
    }

    

    esp_lcd_panel_io_spi_config_t io_config = {
        .dc_gpio_num = LCD_PIN_NUM_DC,
        .cs_gpio_num = LCD_PIN_NUM_CS,
        .pclk_hz = LCD_PIXEL_CLOCK_HZ,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
        .spi_mode = 0,
        .trans_queue_depth = 4,
        .on_color_trans_done = lcd_color_trans_done_cb,
        .user_ctx = lcd_trans_done_sem,
    };

    ESP_RETURN_ON_ERROR(
        esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_HOST, &io_config, &io_handle),
        TAG,
        "LCD panel IO create failed"
    );

    ESP_LOGI(TAG, "LCD panel IO create done");

    esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = LCD_PIN_NUM_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR,
        .bits_per_pixel = 16,
    };
    
    ESP_RETURN_ON_ERROR(
        esp_lcd_new_panel_ili9341(io_handle, &panel_config, &lcd_panel),
        TAG,
        "ILI9341 panel create failed"
    );
    
    ESP_LOGI(TAG, "ILI9341 panel create done");

    ESP_RETURN_ON_ERROR(
        esp_lcd_panel_reset(lcd_panel),
        TAG,
        "LCD reset failed"
    );
    
    ESP_RETURN_ON_ERROR(
        esp_lcd_panel_init(lcd_panel),
        TAG,
        "LCD init failed"
    );
    
    esp_lcd_panel_swap_xy(lcd_panel, true);
    esp_lcd_panel_invert_color(lcd_panel, true);
    esp_lcd_panel_mirror(lcd_panel, true, true);
    
    ESP_RETURN_ON_ERROR(
        esp_lcd_panel_disp_on_off(lcd_panel, true),
        TAG,
        "LCD display on failed"
    );

    ESP_RETURN_ON_ERROR(
        lcd_fill(LCD_COLOR_BLACK),
        TAG,
        "LCD clear failed"
    );

    lcd_backlight_on();

    ESP_LOGI(TAG, "LCD backlight on");
    
    ESP_LOGI(TAG, "LCD init done");

    return ESP_OK;
}

static uint16_t lcd_color_swap(uint16_t color)
{
    return (color >> 8) | (color << 8);
}

static esp_err_t lcd_draw_bitmap_wait(
    int x_start,
    int y_start,
    int x_end,
    int y_end,
    const void *color_data
)
{
    if (lcd_trans_done_sem == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    xSemaphoreTake(lcd_trans_done_sem, 0);

    esp_err_t ret = esp_lcd_panel_draw_bitmap(
        lcd_panel,
        x_start,
        y_start,
        x_end,
        y_end,
        color_data
    );

    if (ret != ESP_OK) {
        return ret;
    }

    if (xSemaphoreTake(lcd_trans_done_sem, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    return ESP_OK;
}

esp_err_t lcd_fill(uint16_t color)
{
    if (lcd_panel == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    int lines = 20;

    uint16_t *buf = heap_caps_malloc(
        LCD_H_RES * lines * sizeof(uint16_t),
        MALLOC_CAP_DMA
    );

    if (buf == NULL) {
        return ESP_ERR_NO_MEM;
    }

    for (int i = 0; i < LCD_H_RES * lines; i++) {
        buf[i] = lcd_color_swap(color);
    }

    for (int y = 0; y < LCD_V_RES; y += lines) {
        int y_end = y + lines;

        if (y_end > LCD_V_RES) {
            y_end = LCD_V_RES;
        }

        ESP_RETURN_ON_ERROR(
            lcd_draw_bitmap_wait(0, y, LCD_H_RES, y_end, buf),
            TAG,
            "draw bitmap failed"
        );
    }

    free(buf);

    return ESP_OK;
}

esp_err_t lcd_fill_rect(int x, int y, int w, int h, uint16_t color)
{
    if (lcd_panel == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (x < 0 || y < 0 || w <= 0 || h <= 0) {
        return ESP_ERR_INVALID_ARG;
    }

    if (x + w > LCD_H_RES || y + h > LCD_V_RES) {
        return ESP_ERR_INVALID_ARG;
    }

    int lines = 20;

    uint16_t *buf = heap_caps_malloc(
        w * lines * sizeof(uint16_t),
        MALLOC_CAP_DMA
    );

    if (buf == NULL) {
        return ESP_ERR_NO_MEM;
    }

    for (int i = 0; i < w * lines; i++) {
        buf[i] = lcd_color_swap(color);
    }

    for (int yy = y; yy < y + h; yy += lines) {
        int draw_lines = lines;

        if (yy + draw_lines > y + h) {
            draw_lines = y + h - yy;
        }

        esp_err_t ret = lcd_draw_bitmap_wait(
            x,
            yy,
            x + w,
            yy + draw_lines,
            buf
        );

        if (ret != ESP_OK) {
            free(buf);
            return ret;
        }
    }

    free(buf);

    return ESP_OK;
}

static bool lcd_is_in_screen(int x, int y)
{
    return (x >= 0 && x < LCD_H_RES && y >= 0 && y < LCD_V_RES);
}

esp_err_t lcd_draw_pixel(int x, int y, uint16_t color)
{
    if (lcd_panel == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!lcd_is_in_screen(x, y)) {
        return ESP_OK;
    }

    uint16_t pixel = lcd_color_swap(color);

    return lcd_draw_bitmap_wait(
        x,
        y,
        x + 1,
        y + 1,
        &pixel
    );
}

esp_err_t lcd_draw_hline(int x, int y, int w, uint16_t color)
{
    if (y < 0 || y >= LCD_V_RES || w <= 0) {
        return ESP_OK;
    }

    if (x < 0) {
        w += x;
        x = 0;
    }

    if (x + w > LCD_H_RES) {
        w = LCD_H_RES - x;
    }

    if (w <= 0) {
        return ESP_OK;
    }

    return lcd_fill_rect(x, y, w, 1, color);
}

esp_err_t lcd_draw_vline(int x, int y, int h, uint16_t color)
{
    if (x < 0 || x >= LCD_H_RES || h <= 0) {
        return ESP_OK;
    }

    if (y < 0) {
        h += y;
        y = 0;
    }

    if (y + h > LCD_V_RES) {
        h = LCD_V_RES - y;
    }

    if (h <= 0) {
        return ESP_OK;
    }

    return lcd_fill_rect(x, y, 1, h, color);
}


esp_err_t lcd_draw_line(int x0, int y0, int x1, int y1, uint16_t color)
{
    if (x0 == x1) {
        int y = y0 < y1 ? y0 : y1;
        int h = abs(y1 - y0) + 1;
        return lcd_draw_vline(x0, y, h, color);
    }

    if (y0 == y1) {
        int x = x0 < x1 ? x0 : x1;
        int w = abs(x1 - x0) + 1;
        return lcd_draw_hline(x, y0, w, color);
    }

    int dx = abs(x1 - x0);
    int sx = x0 < x1 ? 1 : -1;

    int dy = -abs(y1 - y0);
    int sy = y0 < y1 ? 1 : -1;

    int err = dx + dy;

    while (1) {
        esp_err_t ret = lcd_draw_pixel(x0, y0, color);
        if (ret != ESP_OK) {
            return ret;
        }

        if (x0 == x1 && y0 == y1) {
            break;
        }

        int e2 = 2 * err;

        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }

        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }

    return ESP_OK;
}

esp_err_t lcd_draw_rect(int x, int y, int w, int h, uint16_t color)
{
    if (w <= 0 || h <= 0) {
        return ESP_OK;
    }

    esp_err_t ret;

    ret = lcd_draw_hline(x, y, w, color);
    if (ret != ESP_OK) return ret;

    ret = lcd_draw_hline(x, y + h - 1, w, color);
    if (ret != ESP_OK) return ret;

    ret = lcd_draw_vline(x, y, h, color);
    if (ret != ESP_OK) return ret;

    ret = lcd_draw_vline(x + w - 1, y, h, color);
    if (ret != ESP_OK) return ret;

    return ESP_OK;
}

esp_err_t lcd_draw_circle(int x0, int y0, int r, uint16_t color)
{
    if (r <= 0) {
        return ESP_OK;
    }

    int x = 0;
    int y = r;
    int d = 3 - 2 * r;

    while (x <= y) {
        lcd_draw_pixel(x0 + x, y0 + y, color);
        lcd_draw_pixel(x0 - x, y0 + y, color);
        lcd_draw_pixel(x0 + x, y0 - y, color);
        lcd_draw_pixel(x0 - x, y0 - y, color);

        lcd_draw_pixel(x0 + y, y0 + x, color);
        lcd_draw_pixel(x0 - y, y0 + x, color);
        lcd_draw_pixel(x0 + y, y0 - x, color);
        lcd_draw_pixel(x0 - y, y0 - x, color);

        if (d < 0) {
            d += 4 * x + 6;
        } else {
            d += 4 * (x - y) + 10;
            y--;
        }

        x++;
    }

    return ESP_OK;
}

esp_err_t lcd_fill_circle(int x0, int y0, int r, uint16_t color)
{
    if (r <= 0) {
        return ESP_OK;
    }

    int x = 0;
    int y = r;
    int d = 3 - 2 * r;

    while (x <= y) {
        lcd_draw_hline(x0 - x, y0 + y, 2 * x + 1, color);
        lcd_draw_hline(x0 - x, y0 - y, 2 * x + 1, color);

        lcd_draw_hline(x0 - y, y0 + x, 2 * y + 1, color);
        lcd_draw_hline(x0 - y, y0 - x, 2 * y + 1, color);

        if (d < 0) {
            d += 4 * x + 6;
        } else {
            d += 4 * (x - y) + 10;
            y--;
        }

        x++;
    }

    return ESP_OK;
}

esp_err_t lcd_draw_triangle(
    int x0, int y0,
    int x1, int y1,
    int x2, int y2,
    uint16_t color
)
{
    esp_err_t ret;

    ret = lcd_draw_line(x0, y0, x1, y1, color);
    if (ret != ESP_OK) return ret;

    ret = lcd_draw_line(x1, y1, x2, y2, color);
    if (ret != ESP_OK) return ret;

    ret = lcd_draw_line(x2, y2, x0, y0, color);
    if (ret != ESP_OK) return ret;

    return ESP_OK;
}

static const uint8_t font_digit[10][5] = {
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, // 0
    {0x00, 0x42, 0x7F, 0x40, 0x00}, // 1
    {0x42, 0x61, 0x51, 0x49, 0x46}, // 2
    {0x21, 0x41, 0x45, 0x4B, 0x31}, // 3
    {0x18, 0x14, 0x12, 0x7F, 0x10}, // 4
    {0x27, 0x45, 0x45, 0x45, 0x39}, // 5
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, // 6
    {0x01, 0x71, 0x09, 0x05, 0x03}, // 7
    {0x36, 0x49, 0x49, 0x49, 0x36}, // 8
    {0x06, 0x49, 0x49, 0x29, 0x1E}, // 9
};

static const uint8_t font_upper[26][5] = {
    {0x7E, 0x11, 0x11, 0x11, 0x7E}, // A
    {0x7F, 0x49, 0x49, 0x49, 0x36}, // B
    {0x3E, 0x41, 0x41, 0x41, 0x22}, // C
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, // D
    {0x7F, 0x49, 0x49, 0x49, 0x41}, // E
    {0x7F, 0x09, 0x09, 0x09, 0x01}, // F
    {0x3E, 0x41, 0x49, 0x49, 0x7A}, // G
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, // H
    {0x00, 0x41, 0x7F, 0x41, 0x00}, // I
    {0x20, 0x40, 0x41, 0x3F, 0x01}, // J
    {0x7F, 0x08, 0x14, 0x22, 0x41}, // K
    {0x7F, 0x40, 0x40, 0x40, 0x40}, // L
    {0x7F, 0x02, 0x0C, 0x02, 0x7F}, // M
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, // N
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, // O
    {0x7F, 0x09, 0x09, 0x09, 0x06}, // P
    {0x3E, 0x41, 0x51, 0x21, 0x5E}, // Q
    {0x7F, 0x09, 0x19, 0x29, 0x46}, // R
    {0x46, 0x49, 0x49, 0x49, 0x31}, // S
    {0x01, 0x01, 0x7F, 0x01, 0x01}, // T
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, // U
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, // V
    {0x3F, 0x40, 0x38, 0x40, 0x3F}, // W
    {0x63, 0x14, 0x08, 0x14, 0x63}, // X
    {0x07, 0x08, 0x70, 0x08, 0x07}, // Y
    {0x61, 0x51, 0x49, 0x45, 0x43}, // Z
};

static const uint8_t font_lower[26][5] = {
    {0x20, 0x54, 0x54, 0x54, 0x78}, // a
    {0x7F, 0x48, 0x44, 0x44, 0x38}, // b
    {0x38, 0x44, 0x44, 0x44, 0x20}, // c
    {0x38, 0x44, 0x44, 0x48, 0x7F}, // d
    {0x38, 0x54, 0x54, 0x54, 0x18}, // e
    {0x08, 0x7E, 0x09, 0x01, 0x02}, // f
    {0x0C, 0x52, 0x52, 0x52, 0x3E}, // g
    {0x7F, 0x08, 0x04, 0x04, 0x78}, // h
    {0x00, 0x44, 0x7D, 0x40, 0x00}, // i
    {0x20, 0x40, 0x44, 0x3D, 0x00}, // j
    {0x7F, 0x10, 0x28, 0x44, 0x00}, // k
    {0x00, 0x41, 0x7F, 0x40, 0x00}, // l
    {0x7C, 0x04, 0x18, 0x04, 0x78}, // m
    {0x7C, 0x08, 0x04, 0x04, 0x78}, // n
    {0x38, 0x44, 0x44, 0x44, 0x38}, // o
    {0x7C, 0x14, 0x14, 0x14, 0x08}, // p
    {0x08, 0x14, 0x14, 0x18, 0x7C}, // q
    {0x7C, 0x08, 0x04, 0x04, 0x08}, // r
    {0x48, 0x54, 0x54, 0x54, 0x20}, // s
    {0x04, 0x3F, 0x44, 0x40, 0x20}, // t
    {0x3C, 0x40, 0x40, 0x20, 0x7C}, // u
    {0x1C, 0x20, 0x40, 0x20, 0x1C}, // v
    {0x3C, 0x40, 0x30, 0x40, 0x3C}, // w
    {0x44, 0x28, 0x10, 0x28, 0x44}, // x
    {0x0C, 0x50, 0x50, 0x50, 0x3C}, // y
    {0x44, 0x64, 0x54, 0x4C, 0x44}, // z
};

static const uint8_t glyph_space[5]    = {0x00, 0x00, 0x00, 0x00, 0x00};
static const uint8_t glyph_colon[5]    = {0x00, 0x36, 0x36, 0x00, 0x00};
static const uint8_t glyph_dot[5]      = {0x00, 0x60, 0x60, 0x00, 0x00};
static const uint8_t glyph_minus[5]    = {0x08, 0x08, 0x08, 0x08, 0x08};
static const uint8_t glyph_slash[5]    = {0x20, 0x10, 0x08, 0x04, 0x02};
static const uint8_t glyph_percent[5]  = {0x23, 0x13, 0x08, 0x64, 0x62};
static const uint8_t glyph_question[5] = {0x02, 0x01, 0x51, 0x09, 0x06};

static const uint8_t *lcd_get_char_bitmap(char ch)
{
    if (ch >= 'a' && ch <= 'z') {
        return font_lower[ch - 'a'];
    }

    if (ch >= '0' && ch <= '9') {
        return font_digit[ch - '0'];
    }

    if (ch >= 'A' && ch <= 'Z') {
        return font_upper[ch - 'A'];
    }

    switch (ch) {
    case ' ':
        return glyph_space;
    case ':':
        return glyph_colon;
    case '.':
        return glyph_dot;
    case '-':
        return glyph_minus;
    case '/':
        return glyph_slash;
    case '%':
        return glyph_percent;
    default:
        return glyph_question;
    }
}

esp_err_t lcd_draw_char(int x, int y, char ch,
                        uint16_t color, uint16_t bg_color, int size)
{
    if (size <= 0) {
        size = 1;
    }

    if (lcd_panel == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    int char_w = 6 * size;
    int char_h = 8 * size;

    if (x >= LCD_H_RES || y >= LCD_V_RES) {
        return ESP_OK;
    }

    if (x + char_w <= 0 || y + char_h <= 0) {
        return ESP_OK;
    }

    // ?????????
    esp_err_t ret = lcd_fill_rect(x, y, char_w, char_h, bg_color);
    if (ret != ESP_OK) {
        return ret;
    }

    const uint8_t *bitmap = lcd_get_char_bitmap(ch);

    for (int col = 0; col < 5; col++) {
        uint8_t line = bitmap[col];

        for (int row = 0; row < 7; row++) {
            if (line & (1 << row)) {
                ret = lcd_fill_rect(
                    x + col * size,
                    y + row * size,
                    size,
                    size,
                    color
                );

                if (ret != ESP_OK) {
                    return ret;
                }
            }
        }
    }

    return ESP_OK;
}

esp_err_t lcd_draw_string(int x, int y, const char *str,
                          uint16_t color, uint16_t bg_color, int size)
{
    if (str == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (size <= 0) {
        size = 1;
    }

    int char_w = 6 * size;
    int char_h = 8 * size;

    int len = strlen(str);

    for (int i = 0; i < len; i++) {
        int draw_x = x + i * char_w;

        if (draw_x >= LCD_H_RES || y >= LCD_V_RES) {
            continue;
        }

        if (draw_x + char_w <= 0 || y + char_h <= 0) {
            continue;
        }

        esp_err_t ret = lcd_draw_char(
            draw_x,
            y,
            str[i],
            color,
            bg_color,
            size
        );

        if (ret != ESP_OK) {
            return ret;
        }
    }

    return ESP_OK;
}

#define CTP_I2C_PORT I2C_NUM_0

static void ctp_reset(void)
{
    gpio_config_t rst_cfg = {
        .pin_bit_mask = 1ULL << LCD_PIN_NUM_CTP_RST,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    gpio_config(&rst_cfg);

    gpio_set_level(LCD_PIN_NUM_CTP_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(20));

    gpio_set_level(LCD_PIN_NUM_CTP_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(100));
}

static void ctp_i2c_init(void)
{
    i2c_config_t conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = LCD_PIN_NUM_CTP_SDA,
        .scl_io_num = LCD_PIN_NUM_CTP_SCL,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = 100000,
    };

    ESP_ERROR_CHECK(i2c_param_config(CTP_I2C_PORT, &conf));
    ESP_ERROR_CHECK(i2c_driver_install(CTP_I2C_PORT, conf.mode, 0, 0, 0));
}


#define FT6336U_ADDR        0x38
#define FT6336U_TD_STATUS   0x02
/*
static esp_err_t ft6336u_read_reg(uint8_t reg, uint8_t *data)
{
    return i2c_master_write_read_device(
        CTP_I2C_PORT,
        FT6336U_ADDR,
        &reg,
        1,
        data,
        1,
        pdMS_TO_TICKS(100)
    );
}
*/
static esp_err_t ft6336u_read_regs(uint8_t reg, uint8_t *buf, size_t len)
{
    return i2c_master_write_read_device(
        CTP_I2C_PORT,
        FT6336U_ADDR,
        &reg,
        1,
        buf,
        len,
        pdMS_TO_TICKS(100)
    );
}

#define LCD_TOUCH_WIDTH     320
#define LCD_TOUCH_HEIGHT    240

static bool ctp_inited = false;

void lcd_ctp_init(void)
{
    if (ctp_inited) {
        return;
    }

    ctp_reset();
    ctp_i2c_init();

    ctp_inited = true;
}

bool lcd_ctp_get_xy(uint16_t *x, uint16_t *y)
{
    uint8_t touch_num = 0;

    esp_err_t ret = ft6336u_read_regs(FT6336U_TD_STATUS, &touch_num, 1);
    if (ret != ESP_OK) {
        return false;
    }

    touch_num &= 0x0F;
    if (touch_num == 0) {
        return false;
    }

    uint8_t buf[4] = {0};
    ret = ft6336u_read_regs(0x03, buf, 4);
    if (ret != ESP_OK) {
        return false;
    }

    uint16_t raw_x = ((buf[0] & 0x0F) << 8) | buf[1];
    uint16_t raw_y = ((buf[2] & 0x0F) << 8) | buf[3];

    uint16_t screen_x = 319 - raw_y;
    uint16_t screen_y = raw_x;

    if (screen_x >= LCD_TOUCH_WIDTH) {
        screen_x = LCD_TOUCH_WIDTH - 1;
    }

    if (screen_y >= LCD_TOUCH_HEIGHT) {
        screen_y = LCD_TOUCH_HEIGHT - 1;
    }

    *x = screen_x;
    *y = screen_y;

    return true;
}

esp_lcd_panel_handle_t lcd_get_panel_handle(void)
{
    return lcd_panel;
}

esp_lcd_panel_io_handle_t lcd_get_panel_io_handle(void)
{
    return io_handle;
}
