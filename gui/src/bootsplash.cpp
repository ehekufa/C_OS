#include "bootsplash.hpp"
#include "cos_lvgl.hpp"
#include "theme.hpp"
#include "network.h"
#include "vbe.h"
#include "pit.h"
#include "keyboard.h"
#include "mouse.h"

namespace cos_bootsplash {

static lv_color_t color(uint32_t rgb) {
    return lv_color_hex(rgb & 0xFFFFFFU);
}

static void add_windows_mark(lv_obj_t* parent, int x, int y, int size) {
    lv_obj_t* mark = lv_obj_create(parent);
    lv_obj_set_pos(mark, x, y);
    lv_obj_set_size(mark, size, size);
    lv_obj_set_style_bg_opa(mark, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(mark, 0, 0);
    lv_obj_set_style_pad_all(mark, 0, 0);
    lv_obj_remove_flag(mark, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(mark, LV_OBJ_FLAG_SCROLLABLE);

    int gap = size / 10;
    int pane = (size - gap) / 2;
    for (int i = 0; i < 4; i++) {
        lv_obj_t* square = lv_obj_create(mark);
        lv_obj_set_pos(square, (i & 1) ? pane + gap : 0,
                       (i & 2) ? pane + gap : 0);
        lv_obj_set_size(square, pane, pane);
        lv_obj_set_style_bg_color(square, color(0x55A8FF), 0);
        lv_obj_set_style_bg_opa(square, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(square, 0, 0);
        lv_obj_set_style_radius(square, 2, 0);
        lv_obj_remove_flag(square, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_remove_flag(square, LV_OBJ_FLAG_SCROLLABLE);
    }
}

void run(int scr_w, int scr_h) {
    /* LVGL has already been initialized by the setup UI; this is idempotent. */
    cos_lvgl::init_hal(scr_w, scr_h);
    const cos_lvgl::Fonts& f = cos_lvgl::fonts();

    lv_obj_t* splash_scr = lv_obj_create(nullptr);
    lv_obj_remove_flag(splash_scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(splash_scr, color(0x09172B), 0);
    lv_obj_set_style_bg_opa(splash_scr, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(splash_scr, 0, 0);

    lv_obj_t* glow = lv_obj_create(splash_scr);
    lv_obj_set_size(glow, scr_h * 3 / 4, scr_h * 3 / 4);
    lv_obj_align(glow, LV_ALIGN_CENTER, 0, -scr_h / 12);
    lv_obj_set_style_radius(glow, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(glow, color(0x17345A), 0);
    lv_obj_set_style_bg_opa(glow, LV_OPA_30, 0);
    lv_obj_set_style_border_width(glow, 0, 0);
    lv_obj_remove_flag(glow, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(glow, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* mark_host = lv_obj_create(splash_scr);
    lv_obj_set_size(mark_host, 82, 82);
    lv_obj_align(mark_host, LV_ALIGN_CENTER, 0, -122);
    lv_obj_set_style_bg_opa(mark_host, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(mark_host, 0, 0);
    lv_obj_set_style_pad_all(mark_host, 0, 0);
    lv_obj_remove_flag(mark_host, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(mark_host, LV_OBJ_FLAG_SCROLLABLE);
    add_windows_mark(mark_host, 14, 14, 54);

    lv_obj_t* title = lv_label_create(splash_scr);
    lv_label_set_text(title, "C_OS");
    lv_obj_set_style_text_font(title, f.med_34, 0);
    lv_obj_set_style_text_color(title, color(0xFFFFFF), 0);
    lv_obj_align(title, LV_ALIGN_CENTER, 0, -26);

    lv_obj_t* subtitle = lv_label_create(splash_scr);
    lv_label_set_text(subtitle, g_theme.russian_ui ? "Запуск C_OS" : "Starting C_OS");
    lv_obj_set_style_text_font(subtitle, f.reg_15, 0);
    lv_obj_set_style_text_color(subtitle, color(0xB8CDE6), 0);
    lv_obj_align(subtitle, LV_ALIGN_CENTER, 0, 28);

    lv_obj_t* bar = lv_bar_create(splash_scr);
    lv_obj_set_size(bar, 260, 5);
    lv_obj_align(bar, LV_ALIGN_CENTER, 0, 76);
    lv_bar_set_range(bar, 0, 100);
    lv_bar_set_value(bar, 0, LV_ANIM_OFF);
    lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(bar, color(0x263E5B), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(bar, color(0x55A8FF), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_INDICATOR);

    lv_obj_t* stage = lv_label_create(splash_scr);
    lv_label_set_text(stage, g_theme.russian_ui
        ? "Подготавливаем графическую оболочку…"
        : "Preparing the graphical shell…");
    lv_obj_set_style_text_font(stage, f.reg_12, 0);
    lv_obj_set_style_text_color(stage, color(0x8299B5), 0);
    lv_obj_align(stage, LV_ALIGN_CENTER, 0, 102);

    lv_screen_load_anim(splash_scr, LV_SCREEN_LOAD_ANIM_NONE, 0, 0, true);

    const char* stages_ru[4] = {
        "Инициализация видеодисплея…",
        "Загрузка шрифтов и ресурсов…",
        "Подготовка сетевого стека…",
        "Запуск рабочего стола…"
    };
    const char* stages_en[4] = {
        "Initializing the display…",
        "Loading fonts and resources…",
        "Preparing the network stack…",
        "Starting the desktop…"
    };

    const uint32_t duration_ms = 900;
    const uint32_t start = pit_get_ticks();
    while (true) {
        const uint32_t elapsed = pit_get_ticks() - start;
        if (elapsed >= duration_ms) break;

        key_event_t kev;
        if (keyboard_poll(&kev) && kev.pressed) break;
        mouse_state_t ms;
        mouse_get_state(&ms);
        if (ms.buttons != 0) break;

        int pct = (int)((elapsed * 100U) / duration_ms);
        if (pct > 100) pct = 100;
        lv_bar_set_value(bar, pct, LV_ANIM_OFF);
        lv_label_set_text(stage, g_theme.russian_ui
            ? stages_ru[(pct * 4) / 101]
            : stages_en[(pct * 4) / 101]);

        network_poll();
        lv_timer_handler();
        __asm__ volatile("hlt");
    }
}

} // namespace cos_bootsplash
