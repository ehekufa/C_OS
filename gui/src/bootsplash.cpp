#include "bootsplash.hpp"
#include "canvas.hpp"
#include "vector2d.hpp"
#include "font.hpp"
#include "math_util.hpp"
#include "pmm.h"
#include "pit.h"
#include "vbe.h"
#include "keyboard.h"
#include "cpu.h"
#include "io.h"
#include "string.h"

namespace cos_bootsplash {

static void draw_android_logo(Canvas& cv, int cx, int cy, int scale_pct) {
    /* Material You Android head silhouette: semi-circular dome + 2 angled antennae + 2 eyes */
    int r = (46 * scale_pct) / 100;
    if (r < 12) r = 12;

    uint32_t body_col = 0xFFD0BCFFU; /* --md-primary (Dark) */
    uint32_t eye_col  = 0xFF141218U; /* --md-surface (Dark) */
    uint32_t glow_col = 0xFF6750A4U;

    /* Ambient Material You halo */
    cv.fill_circle(cx, cy - 6, r + 36, glow_col, 26);
    cv.fill_circle(cx, cy - 6, r + 18, glow_col, 42);

    /* Left & right angled Android antennae (16x subpixel smooth capsules) */
    int ax_in  = (r * 46) / 100;
    int ay_in  = cy - (r * 68) / 100;
    int ax_out = (r * 78) / 100;
    int ay_out = cy - (r * 116) / 100;
    cv.draw_capsule_16((cx - ax_in) * 16, ay_in * 16, (cx - ax_out) * 16, ay_out * 16, 42, body_col);
    cv.draw_capsule_16((cx + ax_in) * 16, ay_in * 16, (cx + ax_out) * 16, ay_out * 16, 42, body_col);

    /* Semi-circular Android head dome clipped cleanly at baseline cy + 10 */
    int dome_bottom = cy + 12;
    cv.set_clip(cx - r - 4, cy - r - 20, (r + 4) * 2, r + 20);
    cv.fill_circle(cx, dome_bottom, r, body_col);
    cv.reset_clip();

    /* Gently rounded base strip of the dome */
    cv.fill_round_rect(cx - r, dome_bottom - 8, r * 2, 10, 4, body_col);

    /* Two expressive circular eyes */
    int ex = (r * 42) / 100;
    int ey = dome_bottom - (r * 44) / 100;
    int er = cos_math::max_i(3, r / 10);
    cv.fill_circle(cx - ex, ey, er, eye_col);
    cv.fill_circle(cx + ex, ey, er, eye_col);
}

void run(int scr_w, int scr_h) {
    cos_font::init();

    uint32_t* buf = (uint32_t*)kmalloc((size_t)(scr_w * scr_h) * sizeof(uint32_t));
    if (!buf) return;

    Canvas cv(buf, scr_w, scr_h);

    static const char* stages[4] = {
        "Инициализация ядра x86 (GDT / IDT / PMM)...",
        "Подключение VFS, PS/2 клавиатуры и мыши...",
        "Загрузка векторного движка шрифтов TrueType...",
        "Запуск графической оболочки Material You..."
    };

    /* Fast, crisp ~1.05s boot animation (34 frames * ~30ms = ~1.02s), skippable on key press */
    const int TOTAL_FRAMES = 34;
    for (int f = 0; f <= TOTAL_FRAMES; f++) {
        key_event_t kev;
        if (keyboard_poll(&kev) && kev.pressed) {
            break; /* Instant skip if user presses any key */
        }

        uint32_t t_start = pit_get_ticks();

        /* Material Design 3 Dark Surface (#141218) */
        cv.clear(0xFF141218U);

        /* Subtle Material You decorative tonal pill accents in corners */
        cv.fill_circle(scr_w / 2, scr_h / 2 - 44, 150, 0xFF2B2240U, 55);

        int pct = (f * 100) / TOTAL_FRAMES;
        /* Smooth cubic ease-out scale from 88% -> 100% in first 10 frames */
        int scale = (f < 10) ? (88 + (f * 12) / 10) : 100;

        int cx = scr_w / 2;
        int cy = scr_h / 2 - 42;

        draw_android_logo(cv, cx, cy, scale);

        /* OS Title & Material You Subtitle */
        cos_font::draw_text_centered(cv, cx, cy + 32, "C_OS", 0xFFE6E0E9U, true, 28);
        cos_font::draw_text_centered(cv, cx, cy + 68, "Android Desktop  •  Material You", 0xFFCAC4D0U, false, 14);

        /* Material 3 Linear Progress Bar (280 x 6, pill radius 3) */
        int bar_w = 280;
        int bar_h = 6;
        int bx    = cx - bar_w / 2;
        int by    = cy + 108;

        cv.fill_round_rect(bx, by, bar_w, bar_h, 3, 0xFF36343BU);
        int fill_w = (bar_w * pct) / 100;
        if (fill_w >= 6) {
            cv.fill_round_rect(bx, by, fill_w, bar_h, 3, 0xFFD0BCFFU);
        }

        /* Stage caption + percentage */
        int st_idx = (pct < 28) ? 0 : (pct < 58) ? 1 : (pct < 85) ? 2 : 3;
        cos_font::draw_text_centered(cv, cx, by + 18, stages[st_idx], 0xFF938F99U, false, 13);

        /* Bottom Powered-by Android / Bare-Metal badge */
        cv.draw_vector_panel(cx - 118, scr_h - 54, 236, 28, 14,
                             0xFF211F26U, 0xFF211F26U, 0xFF49454FU, 16);
        cos_font::draw_text_centered(cv, cx, scr_h - 47, "Powered by C_OS Bare-Metal", 0xFFD0BCFFU, true, 12);

        vbe_blit_full(buf);

        /* Wait ~28 ms per frame (~35 FPS -> ~0.95s total, snappy and smooth!) */
        while ((pit_get_ticks() - t_start) < 28U) {
            cpu_hlt();
        }
    }

    kfree(buf);
}

} // namespace cos_bootsplash
