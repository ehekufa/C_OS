#include "bootsplash.hpp"
#include "cos_raylib_port.h"
#include "cos_gfx.hpp"
#include "cos_raylib_ui.hpp"
#include "theme.hpp"
#include "vbe.h"
#include "pit.h"
#include "keyboard.h"
#include "mouse.h"

namespace cos_bootsplash {
namespace {

static Color ui_color(uint32_t rgb, unsigned char alpha = 255) {
    Color out = {
        (unsigned char)(rgb >> 16),
        (unsigned char)(rgb >> 8),
        (unsigned char)rgb,
        alpha
    };
    return out;
}

static void draw_mark(int cx, int cy, int size) {
    const int radius = size / 2;
    const Color field = ui_color(0x171324U);
    DrawCircle(cx, cy, (float)radius, ui_color(0x8C55C7U));
    DrawCircle(cx, cy, (float)(radius - 9), field);
    /* Break the ring and place two satellites: the C_OS orbit mark. */
    DrawRectangle(cx + radius / 2, cy - radius - 2, radius + 4, size + 4, field);
    DrawCircle(cx + radius / 2, cy - 2, (float)(size / 9), ui_color(0x64D5F2U));
    DrawCircle(cx - radius / 3, cy + radius / 3, (float)(size / 14), ui_color(0xFFF7FFU));
    DrawCircle(cx + radius / 3, cy - radius / 2, (float)(size / 16), ui_color(0xFF91D7U));
}

static void draw_progress_bar(int x, int y, int width, int fill) {
    DrawRectangleRounded({(float)x, (float)y, (float)width, 6.0f}, 1.0f, 8,
                         ui_color(0x352A47U));
    if (fill > 0)
        DrawRectangleRounded({(float)x, (float)y, (float)fill, 6.0f}, 1.0f, 8,
                             ui_color(0xA86AE0U));
}

} // namespace

bool run(int scr_w, int scr_h) {
    const vbe_mode_t* mode = vbe_get_mode();
    if (!mode || !mode->fb_ptr) return false;
    InitWindow(scr_w, scr_h, "C_OS 1.0");
    if (!IsWindowReady()) return false;

    BeginDrawing();
    ClearBackground(ui_color(0x171324U));
    DrawCircle(scr_w / 2, scr_h / 2 - 50, (float)(scr_h * 2 / 5),
               ui_color(0x623B91U, 82));
    draw_mark(scr_w / 2, scr_h / 2 - 116, 78);
    const char* title = "C_OS 1.0";
    const int title_size = 34;
    const int title_width = cos_raylib_ui::text_width(title, title_size);
    cos_raylib_ui::draw_text(scr_w / 2 - title_width / 2,
                             scr_h / 2 - 40, title, title_size, 0xFFF7FFU);
    const char* subtitle = g_theme.russian_ui ? "Запуск C_OS 1.0" : "Starting C_OS 1.0";
    const int subtitle_size = 15;
    const int subtitle_width = cos_raylib_ui::text_width(subtitle, subtitle_size);
    cos_raylib_ui::draw_text(scr_w / 2 - subtitle_width / 2,
                             scr_h / 2 + 8, subtitle, subtitle_size, 0xCBB9DCU);
    const char* setup_hint = g_theme.russian_ui
        ? "F2 — настройка и установка" : "F2 — setup and install";
    const int setup_hint_width = cos_raylib_ui::text_width(setup_hint, 10);
    cos_raylib_ui::draw_text(scr_w - setup_hint_width - 24, scr_h - 30,
                             setup_hint, 10, 0x8F7FA4U);
    EndDrawing();

    const int bar_w = 260;
    const int bar_x = (scr_w - bar_w) / 2;
    const int bar_y = scr_h / 2 + 72;
    const char* stages_ru[4] = {
        "Инициализация дисплея…", "Загрузка шрифтов и ресурсов…",
        "Подготовка рабочего пространства…", "Запуск рабочего стола…"
    };
    const char* stages_en[4] = {
        "Initializing the display…", "Loading fonts and resources…",
        "Preparing the workspace…", "Starting the desktop…"
    };
    const uint32_t start = pit_get_ticks();
    const uint32_t duration = 800;
    bool setup_requested = false;
    while ((uint32_t)(pit_get_ticks() - start) < duration) {
        const uint32_t elapsed = pit_get_ticks() - start;
        int percent = (int)(elapsed * 100U / duration);
        if (percent > 100) percent = 100;
        const int fill = bar_w * percent / 100;
        const char* stage = g_theme.russian_ui ? stages_ru[(percent * 4) / 101]
                                               : stages_en[(percent * 4) / 101];
        const int stage_size = 12;
        const int stage_w = cos_raylib_ui::text_width(stage, stage_size);

        BeginDrawing();
        draw_progress_bar(bar_x, bar_y, bar_w, fill);
        DrawRectangle(scr_w / 2 - 260, bar_y + 20, 520, 24, ui_color(0x171324U));
        cos_raylib_ui::draw_text(scr_w / 2 - stage_w / 2, bar_y + 24, stage,
                                 stage_size, 0xB8A8C9U);
        EndDrawing();

        bool stop_animation = false;
        key_event_t key;
        while (keyboard_poll(&key)) {
            if (!key.pressed) continue;
            if (key.key == KEY_F2) setup_requested = true;
            stop_animation = true;
            break;
        }
        if (stop_animation) break;
        mouse_state_t mouse;
        mouse_get_state(&mouse);
        if (mouse.buttons) break;
        __asm__ volatile("hlt");
    }
    return setup_requested;
}

} // namespace cos_bootsplash
