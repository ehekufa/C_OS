#include "bootsplash.hpp"
#include "cos_lvgl.hpp"
#include "vbe.h"
#include "pit.h"
#include "keyboard.h"
#include "mouse.h"

namespace cos_bootsplash {

void run(int scr_w, int scr_h) {
    /* Initialize LVGL v9.6.0 + TinyTTF + PlutoVG vector assets once */
    cos_lvgl::init_hal(scr_w, scr_h);
    const cos_lvgl::Fonts& f = cos_lvgl::fonts();

    lv_obj_t* splash_scr = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(splash_scr, lv_color_hex(0x141218), 0);
    lv_obj_set_style_bg_opa(splash_scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(splash_scr, LV_OBJ_FLAG_SCROLLABLE);

    /* Center container */
    lv_obj_t* col = lv_obj_create(splash_scr);
    lv_obj_set_size(col, 480, 320);
    lv_obj_center(col);
    lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(col, 0, 0);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(col, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(col, 14, 0);
    lv_obj_remove_flag(col, LV_OBJ_FLAG_SCROLLABLE);

    /* Official Android SVG vector mascot rendered by PlutoVG */
    lv_obj_t* logo = lv_image_create(col);
    lv_image_set_src(logo, cos_svg::android_splash_96());

    lv_obj_t* title = lv_label_create(col);
    lv_label_set_text(title, "C_OS");
    lv_obj_set_style_text_font(title, f.med_34, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xF3EDF7), 0);

    lv_obj_t* sub = lv_label_create(col);
    lv_label_set_text(sub, "Material You  •  LVGL v9.6 + PlutoVG  •  Bare-Metal x86");
    lv_obj_set_style_text_font(sub, f.reg_14, 0);
    lv_obj_set_style_text_color(sub, lv_color_hex(0xCAC4D0), 0);

    /* Smooth LVGL Material 3 Linear Progress Bar */
    lv_obj_t* bar = lv_bar_create(col);
    lv_obj_set_size(bar, 240, 6);
    lv_bar_set_range(bar, 0, 100);
    lv_bar_set_value(bar, 0, LV_ANIM_OFF);
    lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(bar, lv_color_hex(0x36343B), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(bar, lv_color_hex(0xD0BCFF), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_INDICATOR);

    lv_obj_t* stage = lv_label_create(col);
    lv_label_set_text(stage, "Starting LVGL 9.6 display server...");
    lv_obj_set_style_text_font(stage, f.reg_12, 0);
    lv_obj_set_style_text_color(stage, lv_color_hex(0x938F99), 0);

    lv_screen_load(splash_scr);

    static const char* stages[4] = {
        "Initializing BGA Full HD 1920x1080x32 framebuffer...",
        "Loading Ubuntu TrueType fonts via LVGL TinyTTF...",
        "Rasterizing W3C SVG icons via PlutoVG 1.3.3...",
        "Starting Material You Desktop & Mozilla Firefox..."
    };

    const uint32_t duration_ms = 720;
    uint32_t start = pit_get_ticks();

    while (true) {
        uint32_t elapsed = pit_get_ticks() - start;
        if (elapsed >= duration_ms) break;

        /* Skip immediately on any key press or click */
        key_event_t kev;
        if (keyboard_poll(&kev) && kev.pressed) break;
        mouse_state_t ms;
        mouse_get_state(&ms);
        if (ms.buttons != 0) break;

        int pct = (int)((elapsed * 100U) / duration_ms);
        if (pct > 100) pct = 100;
        lv_bar_set_value(bar, pct, LV_ANIM_OFF);
        lv_label_set_text(stage, stages[(pct * 4) / 101]);

        lv_timer_handler();
        pit_sleep_ms(16);
    }
}

} // namespace cos_bootsplash
