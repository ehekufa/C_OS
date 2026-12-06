#include "bootsplash.hpp"
#include "cos_gfx.hpp"
#include "theme.hpp"
#include "network.h"
#include "vbe.h"
#include "pit.h"
#include "keyboard.h"
#include "mouse.h"

namespace cos_bootsplash {
namespace {

static void draw_mark(int cx, int cy, int size) {
    const int radius = size / 2;
    const uint32_t field = 0x171324U;
    cos_gfx::draw_circle(cx, cy, radius, 0x8C55C7U);
    cos_gfx::draw_circle(cx, cy, radius - 9, field);
    /* Break the ring and place two satellites: the C_OS orbit mark. */
    cos_gfx::fill_rect({cx + radius / 2, cy - radius - 2, radius + 4, size + 4}, field);
    cos_gfx::draw_circle(cx + radius / 2, cy - 2, size / 9, 0x64D5F2U);
    cos_gfx::draw_circle(cx - radius / 3, cy + radius / 3, size / 14, 0xFFF7FFU);
    cos_gfx::draw_circle(cx + radius / 3, cy - radius / 2, size / 16, 0xFF91D7U);
}

} // namespace

void run(int scr_w, int scr_h) {
    const vbe_mode_t* mode = vbe_get_mode();
    if (!mode || !mode->fb_ptr ||
        !cos_gfx::init(mode->fb_ptr, scr_w, scr_h, mode->pitch,
                       mode->bpp, mode->is_bgr)) return;

    cos_gfx::clear(0x171324U);
    cos_gfx::draw_circle(scr_w / 2, scr_h / 2 - 50, scr_h * 2 / 5, 0x623B91U, 82);
    draw_mark(scr_w / 2, scr_h / 2 - 116, 78);
    const char* title = "C_OS";
    int title_size = 34;
    cos_gfx::draw_text(scr_w / 2 - cos_gfx::text_width(title, title_size,
                                                       cos_gfx::FONT_MEDIUM) / 2,
                       scr_h / 2 - 40, title, title_size, 0xFFF7FFU,
                       cos_gfx::FONT_MEDIUM);
    const char* subtitle = g_theme.russian_ui ? "Запуск C_OS" : "Starting C_OS";
    cos_gfx::draw_text(scr_w / 2 - cos_gfx::text_width(subtitle, 15) / 2,
                       scr_h / 2 + 8, subtitle, 15, 0xCBB9DCU);

    int bar_w = 260;
    int bar_x = (scr_w - bar_w) / 2;
    int bar_y = scr_h / 2 + 72;
    cos_gfx::fill_round_rect({bar_x, bar_y, bar_w, 6}, 3, 0x352A47U);
    const char* stages_ru[4] = {
        "Инициализация дисплея…", "Загрузка шрифтов и ресурсов…",
        "Подготовка сетевого стека…", "Запуск рабочего стола…"
    };
    const char* stages_en[4] = {
        "Initializing the display…", "Loading fonts and resources…",
        "Preparing the network stack…", "Starting the desktop…"
    };
    uint32_t start = pit_get_ticks();
    const uint32_t duration = 900;
    while ((uint32_t)(pit_get_ticks() - start) < duration) {
        uint32_t elapsed = pit_get_ticks() - start;
        int percent = (int)(elapsed * 100U / duration);
        if (percent > 100) percent = 100;
        cos_gfx::fill_round_rect({bar_x, bar_y, bar_w, 6}, 3, 0x352A47U);
        int fill = bar_w * percent / 100;
        if (fill > 0) cos_gfx::fill_round_rect({bar_x, bar_y, fill, 6}, 3, 0xA86AE0U);
        const char* stage = g_theme.russian_ui ? stages_ru[(percent * 4) / 101]
                                               : stages_en[(percent * 4) / 101];
        int stage_w = cos_gfx::text_width(stage, 12);
        cos_gfx::fill_rect({scr_w / 2 - 260, bar_y + 20, 520, 24}, 0x171324U);
        cos_gfx::draw_text(scr_w / 2 - stage_w / 2, bar_y + 24, stage, 12, 0xB8A8C9U);

        network_poll();
        key_event_t key;
        if (keyboard_poll(&key) && key.pressed) break;
        mouse_state_t mouse;
        mouse_get_state(&mouse);
        if (mouse.buttons) break;
        __asm__ volatile("hlt");
    }
}

} // namespace cos_bootsplash
