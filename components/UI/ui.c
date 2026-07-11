#include "ui.h"

#include "lvgl.h"
#include "esp_lvgl_port.h"

#include "app_security.h"
#include "ui_clock.h"
#include "ui_menu.h"

static void ui_security_locked_async(void *user_data)
{
    (void)user_data;
    ui_navigate_to_clock();
}

static void ui_security_locked_cb(void)
{
    lv_async_call(ui_security_locked_async, NULL);
}

void ui_init(void)
{
    app_security_set_locked_callback(ui_security_locked_cb);

    if (lvgl_port_lock(1000)) {
        lv_obj_t *scr = lv_screen_active();

        lv_obj_set_style_bg_color(scr, lv_color_hex(0x000000), 0);
        lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

        ui_clock_create(scr);

        lvgl_port_unlock();
    }
}