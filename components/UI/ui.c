#include "ui.h"

#include "lvgl.h"
#include "esp_lvgl_port.h"

#include "ui_clock.h"

void ui_init(void)
{
    if (lvgl_port_lock(1000)) {
        lv_obj_t *scr = lv_screen_active();

        lv_obj_set_style_bg_color(scr, lv_color_hex(0x000000), 0);
        lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

        ui_clock_create(scr);

        lvgl_port_unlock();
    }
}