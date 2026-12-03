#include "icons.hpp"
#include "vector2d.hpp"
#include "font.hpp"
#include "math_util.hpp"

namespace cos_icons {

void draw_window_button(Canvas& cv, int cx, int cy, WinBtnType type, uint32_t bg_col, uint32_t fg_col) {
    /* Smooth 22px diameter circular Libadwaita vector button */
    cv.fill_circle(cx, cy, 11, bg_col, 255);

    int c16x = cx * 16 + 8;
    int c16y = cy * 16 + 8;

    if (type == WINBTN_MINIMIZE) {
        cv.draw_capsule_16(c16x - 64, c16y + 24, c16x + 64, c16y + 24, 11, fg_col, 240);
    } else if (type == WINBTN_MAXIMIZE) {
        cv.stroke_round_rect_w(cx - 4, cy - 4, 9, 9, 2, 20, fg_col, 235);
    } else {
        /* Crisp anti-aliased vector 'X' with round caps */
        cv.draw_capsule_16(c16x - 54, c16y - 54, c16x + 54, c16y + 54, 11, fg_col, 245);
        cv.draw_capsule_16(c16x + 54, c16y - 54, c16x - 54, c16y + 54, 11, fg_col, 245);
    }
}

void draw_app_icon(Canvas& cv, int x, int y, int size, AppIconId id) {
    int cx = x + size / 2;
    int cy = y + size / 2;
    int r  = size / 2 - 2;

    switch (id) {
        case ICON_MATERIAL_YOU: {
            /* Flagship Android Material You Adaptive Icon (Violet #6750A4 + Lavender #EADDFF Android emblem) */
            cv.fill_circle(cx, cy, r, 0xFF6750A4U);
            cv.fill_circle(cx, cy - 1, r - 2, 0xFF7C62BD);
            cv.stroke_circle(cx, cy, r, 1, 0xFFEADDFFU, 120);

            /* Android robot head silhouette inside adaptive circle */
            int ar = cos_math::max_i(7, (r * 58) / 100);
            int base_y = cy + ar / 2 + 2;
            cv.draw_capsule_16((cx - ar / 2) * 16, (base_y - ar + 2) * 16,
                               (cx - (ar * 4) / 5) * 16, (base_y - ar - 4) * 16, 16, 0xFFEADDFFU);
            cv.draw_capsule_16((cx + ar / 2) * 16, (base_y - ar + 2) * 16,
                               (cx + (ar * 4) / 5) * 16, (base_y - ar - 4) * 16, 16, 0xFFEADDFFU);
            cv.set_clip(cx - ar - 2, base_y - ar - 4, (ar + 2) * 2, ar + 4);
            cv.fill_circle(cx, base_y, ar, 0xFFEADDFFU);
            cv.reset_clip();
            cv.fill_round_rect(cx - ar, base_y - 3, ar * 2, 4, 2, 0xFFEADDFFU);
            cv.fill_circle(cx - ar / 2 + 1, base_y - ar / 2, 2, 0xFF381E72U);
            cv.fill_circle(cx + ar / 2 - 1, base_y - ar / 2, 2, 0xFF381E72U);
            break;
        }

        case ICON_BROWSER: {
            /* Smooth vector Firefox-style globe + curved flame crescent */
            cv.fill_circle(cx, cy, r, 0xFF4C28B8U);
            cv.fill_circle(cx - 1, cy - 1, r - 2, 0xFF3278F0U);

            VectorPath vp;
            int c16x = cx * 16, c16y = cy * 16, r16 = r * 16;
            vp.add_circle_16(c16x + 24, c16y + 20, r16 - 16, false);
            vp.add_circle_16(c16x - 36, c16y - 32, r16 - 68, true);
            vp.fill_to_canvas(cv, 0xFFFF6E30U, 245, false);

            cv.fill_circle(cx + 4, cy - 4, r / 3 + 1, 0xFFFFC24CU, 235);
            cv.stroke_circle(cx, cy, r, 1, 0xFFFFFFFFU, 45);
            break;
        }

        case ICON_FILES: {
            /* GNOME/Yaru vector Files cabinet with gradient & crisp tab */
            cv.draw_vector_panel(x + 3, y + 4, size - 6, size - 7, 8,
                                 0xFFA8A8B4U, 0xFF7E7E8AU, 0xFF686874U, 16);
            cv.fill_round_rect(x + 5, y + 2, size / 2 - 2, 8, 4, 0xFFB8B8C4U);
            cv.draw_vector_panel(x + 3, y + 9, size - 6, size - 12, 7,
                                 0xFFF4F4F8U, 0xFFD8D8E2U, 0xFFB4B4C0U, 16);
            cv.fill_round_rect(cx - 5, y + 16, 10, 3, 2, 0xFFE95420U);
            break;
        }

        case ICON_MUSIC: {
            /* Amberol / Rhythmbox golden-yellow vector speaker */
            cv.draw_vector_panel(x + 4, y + 3, size - 8, size - 6, 8,
                                 0xFFF9D02CU, 0xFFE5AD0AU, 0xFFC28E06U, 16);
            cv.fill_circle(cx, cy + 2, r - 5, 0xFF241F31U);
            cv.stroke_circle(cx, cy + 2, r - 7, 1, 0xFFF8E45CU, 220);
            cv.fill_circle(cx, cy + 2, 3, 0xFFF5C211U);
            cv.fill_circle(cx - r / 2 + 3, y + 7, 2, 0xFF3D3846U);
            cv.fill_circle(cx + r / 2 - 3, y + 7, 2, 0xFF3D3846U);
            break;
        }

        case ICON_EDITOR: {
            /* Vector Document sheet with blue header & smooth text lines */
            cv.draw_vector_panel(x + 5, y + 3, size - 10, size - 6, 6,
                                 0xFFFFFFFFU, 0xFFECECF2U, 0xFFC4C4D0U, 16);
            cv.fill_top_round_rect(x + 5, y + 3, size - 10, 9, 6, 0xFF3584E4U);
            for (int row = 0; row < 4; row++) {
                int lw = (row == 3) ? (size - 22) : (size - 16);
                cv.fill_round_rect(x + 8, y + 16 + row * 4, lw, 2, 1, 0xFF848492U);
            }
            break;
        }

        case ICON_APPCENTER: {
            /* Ubuntu App Center orange bag + vector handle + Ubuntu Bold 'A' */
            VectorPath handle;
            handle.add_arc_stroke_16(cx * 16 + 8, (y + 9) * 16, 5 * 16, 512, 1024, 14);
            handle.fill_to_canvas(cv, 0xFFEEEEF4U, 245);

            cv.draw_vector_panel(x + 4, y + 8, size - 8, size - 11, 7,
                                 0xFFF46834U, 0xFFD94614U, 0xFFB8380CU, 16);
            cos_font::draw_text_centered(cv, cx, cy - 5, "A", 0xFFFFFFFFU, true, 16);
            break;
        }

        case ICON_HELP: {
            /* Vector Sky-Blue Help orb with TrueType '?' */
            cv.fill_circle(cx, cy, r, 0xFF2B78DCU);
            cv.fill_circle(cx, cy - 1, r - 1, 0xFF4290F0U);
            cv.stroke_circle(cx, cy, r, 1, 0xFF78B4FFU, 150);
            cos_font::draw_text_centered(cv, cx, cy - 9, "?", 0xFFFFFFFFU, true, 18);
            break;
        }

        case ICON_SETTINGS: {
            /* GNOME Settings squircle + smooth vector gear */
            cv.draw_vector_panel(x + 3, y + 3, size - 6, size - 6, 9,
                                 0xFF5A5A64U, 0xFF3E3E46U, 0xFF72727EU, 16);
            for (int k = 0; k < 8; k++) {
                int ang = k * 128;
                int tx16 = (cx * 16 + 8) + (cos_math::cos1024(ang) * (r - 5) * 16) / 256;
                int ty16 = (cy * 16 + 8) + (cos_math::sin1024(ang) * (r - 5) * 16) / 256;
                cv.draw_capsule_16(cx * 16 + 8, cy * 16 + 8, tx16, ty16, 36, 0xFFF4F4F8U);
            }
            cv.fill_circle(cx, cy, r - 7, 0xFFF4F4F8U);
            cv.fill_circle(cx, cy, 4, 0xFF42424AU);
            break;
        }

        case ICON_TERMINAL: {
            /* GNOME Terminal dark vector squircle + crisp Ubuntu Mono >_ */
            cv.draw_vector_panel(x + 3, y + 4, size - 6, size - 8, 8,
                                 0xFF322B3EU, 0xFF1D1826U, 0xFF5E586AU, 16);
            cos_font::draw_text(cv, x + 8, cy - 9, ">_", 0xFFFFFFFFU, true, true, 15);
            break;
        }

        case ICON_SYSMON: {
            /* GNOME Resources emerald monitor + anti-aliased vector pulse */
            cv.draw_vector_panel(x + 3, y + 4, size - 6, size - 8, 8,
                                 0xFF1E382FU, 0xFF142620U, 0xFF2EC27EU, 18);
            int y_mid = cy * 16 + 16;
            cv.draw_capsule_16((x + 7) * 16, y_mid, (x + 13) * 16, y_mid, 14, 0xFF2EC27EU);
            cv.draw_capsule_16((x + 13) * 16, y_mid, (x + 17) * 16, (y + 10) * 16, 14, 0xFF57E389U);
            cv.draw_capsule_16((x + 17) * 16, (y + 10) * 16, (x + 22) * 16, (cy + 7) * 16, 14, 0xFF57E389U);
            cv.draw_capsule_16((x + 22) * 16, (cy + 7) * 16, (x + 26) * 16, cy * 16, 14, 0xFF2EC27EU);
            cv.draw_capsule_16((x + 26) * 16, cy * 16, (x + size - 7) * 16, cy * 16, 14, 0xFF2EC27EU);
            break;
        }

        case ICON_DISK: {
            cv.draw_vector_panel(x + 5, y + 5, size - 10, size - 10, 6,
                                 0xFFB8B8C2U, 0xFF8C8C98U, 0xFF6E6E7AU, 16);
            cv.fill_round_rect(x + 6, cy + 4, size - 12, size / 2 - 9, 4, 0xFF4E4E58U);
            cv.fill_circle(cx, cy - 3, 5, 0xFF6E6E78U);
            cv.fill_circle(cx, cy - 3, 2, 0xFFEEEEF4U);
            cv.fill_circle(x + size - 10, cy + 7, 2, 0xFF57E389U);
            break;
        }

        case ICON_TRASH: {
            cv.draw_vector_panel(x + 7, y + 7, size - 14, size - 11, 5,
                                 0xFFA8A8B0U, 0xFF82828CU, 0xFF686872U, 16);
            cv.draw_vector_panel(x + 5, y + 4, size - 10, 5, 2,
                                 0xFFD0D0D8U, 0xFFB0B0BAU, 0xFF787882U, 12);
            for (int k = -1; k <= 1; k++) {
                int gx = cx + k * 5;
                cv.draw_capsule_16(gx * 16 + 8, (y + 12) * 16, gx * 16 + 8, (y + size - 8) * 16, 11, 0xFF585862U);
            }
            break;
        }

        case ICON_SHOW_APPS: {
            /* Crisp Vector Ubuntu Circle-of-Friends emblem */
            cv.stroke_circle(cx, cy, 9, 2, 0xFFFFFFFFU, 240);
            for (int k = 0; k < 3; k++) {
                int ang = k * 341 + 85;
                int dx = cx + (cos_math::cos1024(ang) * 11) / 256;
                int dy = cy + (cos_math::sin1024(ang) * 11) / 256;
                cv.fill_circle(dx, dy, 4, 0xFF18111DU);
                cv.fill_circle(dx, dy, 2, 0xFFFFFFFFU);
            }
            break;
        }
    }
}

void draw_folder_icon(Canvas& cv, int x, int y, int w, int h, bool home_badge) {
    /* Yaru two-tone vector folder with smooth SDF shadows & bevels */
    cv.fill_round_rect(x + 2, y + 3, w / 2 - 1, 10, 4, 0xFFE95420U);
    cv.draw_vector_panel(x + 2, y + 7, w - 4, h - 10, 7,
                         0xFFE25624U, 0xFFB83E14U, 0xFFA23410U, 14);
    cv.draw_vector_panel(x + 1, y + 11, w - 2, h - 13, 7,
                         0xFFA2A1AAU, 0xFF7E7D86U, 0xFFB8B7C0U, 14);

    if (home_badge) {
        int hx16 = (x + w / 2) * 16;
        int hy16 = (y + h / 2 + 4) * 16;
        cv.draw_capsule_16(hx16 - 112, hy16, hx16, hy16 - 96, 14, 0xFFEAEAF0U);
        cv.draw_capsule_16(hx16, hy16 - 96, hx16 + 112, hy16, 14, 0xFFEAEAF0U);
        cv.fill_round_rect(x + w / 2 - 5, y + h / 2 + 4, 10, 7, 2, 0xFFEAEAF0U);
        cv.fill_rect(x + w / 2 - 2, y + h / 2 + 7, 4, 4, 0xFF84838CU);
    }
}

void draw_file_icon(Canvas& cv, int x, int y, int w, int h) {
    cv.draw_vector_panel(x + 6, y + 2, w - 12, h - 4, 6,
                         0xFFFFFFFFU, 0xFFEAEAF2U, 0xFFB8B8C6U, 16);
    for (int i = 0; i < 4; i++) {
        cv.fill_round_rect(x + 11, y + 11 + i * 6, w - 22 - (i == 3 ? 6 : 0), 2, 1, 0xFF9292A0U);
    }
}

/* Pre-rasterized 24x24 anti-aliased vector GNOME pointer cursor */
static uint32_t cursor_rgba[24 * 24]; /* (alpha << 24) | RGB */
static bool     cursor_built = false;

static void build_vector_cursor() {
    uint32_t tmp_white[24 * 24];
    uint32_t tmp_black[24 * 24];
    for (int i = 0; i < 24 * 24; i++) { tmp_white[i] = 0; tmp_black[i] = 0; }

    /* Outer white vector contour (in 1/16th pixel units) */
    VectorPath outer_p;
    outer_p.move_to_16(16,  12);
    outer_p.line_to_16(16,  276);
    outer_p.line_to_16(78,  218);
    outer_p.line_to_16(116, 308);
    outer_p.line_to_16(158, 290);
    outer_p.line_to_16(120, 202);
    outer_p.line_to_16(204, 202);
    outer_p.close_contour();

    /* Inner dark charcoal vector arrow */
    VectorPath inner_p;
    inner_p.move_to_16(32,  44);
    inner_p.line_to_16(32,  240);
    inner_p.line_to_16(82,  194);
    inner_p.line_to_16(122, 286);
    inner_p.line_to_16(140, 278);
    inner_p.line_to_16(100, 186);
    inner_p.line_to_16(172, 186);
    inner_p.close_contour();

    uint8_t a_out[24 * 24];
    uint8_t a_in[24 * 24];
    outer_p.rasterize_alpha(a_out, 0, 0, 24, 24, false);
    inner_p.rasterize_alpha(a_in,  0, 0, 24, 24, false);

    for (int y = 0; y < 24; y++) {
        for (int x = 0; x < 24; x++) {
            int idx = y * 24 + x;
            /* Soft drop shadow offset by (+1, +2) */
            uint8_t sh = 0;
            if (x >= 1 && y >= 2) sh = (uint8_t)(a_out[(y - 2) * 24 + (x - 1)] >> 2);

            uint8_t wo = a_out[idx];
            uint8_t bi = a_in[idx];

            /* Composite shadow -> white border -> dark body */
            uint32_t r = 0, g = 0, b = 0, a = sh;
            if (wo > 0) {
                uint32_t inv = 255U - wo;
                r = 255U * wo + (r * inv) / 255U;
                g = 255U * wo + (g * inv) / 255U;
                b = 255U * wo + (b * inv) / 255U;
                a = wo + ((a * inv) / 255U);
                if (r > 255) r = 255;
                if (g > 255) g = 255;
                if (b > 255) b = 255;
                if (a > 255) a = 255;
            }
            if (bi > 0) {
                uint32_t inv = 255U - bi;
                r = (20U * bi + r * inv) / 255U;
                g = (20U * bi + g * inv) / 255U;
                b = (26U * bi + b * inv) / 255U;
                if (bi > a) a = bi;
            }
            cursor_rgba[idx] = (a << 24) | (r << 16) | (g << 8) | b;
        }
    }
    (void)tmp_white;
    (void)tmp_black;
    cursor_built = true;
}

void draw_cursor(Canvas& cv, int x, int y) {
    if (!cursor_built) build_vector_cursor();
    for (int r = 0; r < 24; r++) {
        for (int c = 0; c < 24; c++) {
            uint32_t px = cursor_rgba[r * 24 + c];
            uint8_t a = (uint8_t)(px >> 24);
            if (a) cv.blend_pixel(x + c, y + r, px & 0x00FFFFFFU, a);
        }
    }
}

void draw_settings_sidebar_glyph(Canvas& cv, int cx, int cy, int cat_idx, uint32_t col) {
    int x16 = cx * 16 + 8;
    int y16 = cy * 16 + 8;

    switch (cat_idx) {
        case 0: { /* Sound */
            cv.fill_round_rect(cx - 5, cy - 2, 4, 5, 1, col);
            VectorPath cone;
            cone.move_to_16(x16 - 48, y16 - 32);
            cone.line_to_16(x16 + 16, y16 - 84);
            cone.line_to_16(x16 + 16, y16 + 84);
            cone.line_to_16(x16 - 48, y16 + 32);
            cone.close_contour();
            cone.add_arc_stroke_16(x16 + 16, y16, 68, -140, 140, 11);
            cone.fill_to_canvas(cv, col, 235);
            break;
        }
        case 1: { /* Power */
            VectorPath vp;
            vp.add_arc_stroke_16(x16, y16 + 12, 82, -160, 672, 12);
            vp.fill_to_canvas(cv, col, 240);
            cv.draw_capsule_16(x16, y16 - 92, x16, y16 - 8, 12, col);
            break;
        }
        case 2: /* Multitasking */
            cv.stroke_round_rect_w(cx - 6, cy - 4, 8, 7, 2, 18, col);
            cv.stroke_round_rect_w(cx - 2, cy - 2, 8, 7, 2, 18, col);
            break;
        case 3: /* Appearance */
            cv.stroke_round_rect_w(cx - 6, cy - 5, 12, 9, 3, 18, col);
            cv.fill_circle(cx - 2, cy - 1, 2, col);
            cv.draw_capsule_16(x16 - 48, y16 + 84, x16 + 48, y16 + 84, 10, col);
            break;
        case 4: /* Ubuntu Desktop */
            cv.stroke_round_rect_w(cx - 6, cy - 5, 12, 10, 3, 18, col);
            cv.fill_round_rect(cx - 4, cy - 3, 2, 6, 1, col);
            break;
        case 5: /* Apps */
            for (int r = -1; r <= 1; r++)
                for (int c = -1; c <= 1; c++)
                    cv.fill_circle(cx + c * 4, cy + r * 4, 1, col);
            break;
        case 6: /* Notifications */
            cv.stroke_circle(cx, cy - 1, 4, 1, col);
            cv.draw_capsule_16(x16 - 76, y16 + 52, x16 + 76, y16 + 52, 10, col);
            break;
        case 7: /* Search */
            cv.stroke_circle(cx - 1, cy - 1, 4, 1, col);
            cv.draw_capsule_16(x16 + 28, y16 + 28, x16 + 82, y16 + 82, 12, col);
            break;
        case 8: /* Mouse & Touchpad */
            cv.stroke_round_rect_w(cx - 4, cy - 6, 9, 12, 4, 18, col);
            cv.draw_capsule_16(x16, y16 - 60, x16, y16 - 20, 10, col);
            break;
        case 9: /* Keyboard */
            cv.stroke_round_rect_w(cx - 6, cy - 4, 13, 9, 2, 18, col);
            cv.draw_capsule_16(x16 - 44, y16 + 24, x16 + 44, y16 + 24, 10, col);
            break;
        case 10: /* Color Management */
            cv.stroke_circle(cx, cy, 5, 1, col);
            cv.fill_circle(cx - 2, cy - 1, 1, col);
            cv.fill_circle(cx + 2, cy - 1, 1, col);
            cv.fill_circle(cx, cy + 2, 1, col);
            break;
        case 11: /* Accessibility */
            cv.fill_circle(cx, cy - 5, 2, col);
            cv.draw_capsule_16(x16 - 76, y16 - 28, x16 + 76, y16 - 28, 10, col);
            cv.draw_capsule_16(x16, y16 - 28, x16, y16 + 28, 11, col);
            cv.draw_capsule_16(x16, y16 + 28, x16 - 46, y16 + 92, 10, col);
            cv.draw_capsule_16(x16, y16 + 28, x16 + 46, y16 + 92, 10, col);
            break;
        default: /* About C_OS */
            cv.stroke_circle(cx, cy, 5, 1, col);
            cv.draw_capsule_16(x16, y16 - 12, x16, y16 + 48, 11, col);
            cv.fill_circle(cx, cy - 3, 1, col);
            break;
    }
}

void draw_topbar_icons(Canvas& cv, int right_x, int cy, bool muted, uint32_t col) {
    int y16 = cy * 16 + 8;

    /* [1] Wi-Fi smooth Android signal fan */
    int nx = right_x - 102;
    int nx16 = nx * 16 + 8;
    cv.fill_circle(nx, cy + 4, 1, col);
    VectorPath wifi;
    wifi.add_arc_stroke_16(nx16, (cy + 4) * 16, 4 * 16, 650, 886, 10);
    wifi.add_arc_stroke_16(nx16, (cy + 4) * 16, 7 * 16 + 8, 650, 886, 10);
    wifi.fill_to_canvas(cv, col, 240);

    /* [2] Android Cellular Signal Triangle */
    int cx_sig = right_x - 78;
    VectorPath sig;
    sig.move_to_16((cx_sig - 5) * 16, (cy + 5) * 16);
    sig.line_to_16((cx_sig + 5) * 16, (cy - 5) * 16);
    sig.line_to_16((cx_sig + 5) * 16, (cy + 5) * 16);
    sig.close_contour();
    sig.fill_to_canvas(cv, col, 235);

    /* [3] Sound / Volume vector glyph */
    int sx = right_x - 56;
    int sx16 = sx * 16 + 8;
    cv.fill_round_rect(sx - 4, cy - 2, 3, 5, 1, col);
    VectorPath spk;
    spk.move_to_16(sx16 - 24, y16 - 32);
    spk.line_to_16(sx16 + 24, y16 - 72);
    spk.line_to_16(sx16 + 24, y16 + 72);
    spk.line_to_16(sx16 - 24, y16 + 32);
    spk.close_contour();
    if (!muted) {
        spk.add_arc_stroke_16(sx16 + 24, y16, 52, -140, 140, 10);
    }
    spk.fill_to_canvas(cv, col, 240);
    if (muted) {
        cv.draw_capsule_16(sx16 + 48, y16 - 32, sx16 + 104, y16 + 32, 10, 0xFFFF6B6BU);
        cv.draw_capsule_16(sx16 + 104, y16 - 32, sx16 + 48, y16 + 32, 10, 0xFFFF6B6BU);
    }

    /* [4] Android Horizontal Battery Capsule (98%) */
    int bx = right_x - 34;
    cv.stroke_round_rect_w(bx, cy - 5, 20, 10, 3, 18, col, 235);
    cv.fill_round_rect(bx + 2, cy - 3, 15, 6, 2, 0xFF81C995U); /* Crisp Android green/white charge */
    cv.fill_round_rect(bx + 20, cy - 2, 2, 4, 1, col, 220);
}

void draw_android_nav_glyph(Canvas& cv, int cx, int cy, int nav_type, uint32_t col) {
    int c16x = cx * 16 + 8;
    int c16y = cy * 16 + 8;
    if (nav_type == 0) {
        /* Android Back Triangle / Chevron (◁) */
        VectorPath tri;
        tri.move_to_16(c16x - 84, c16y);
        tri.line_to_16(c16x + 68, c16y - 88);
        tri.line_to_16(c16x + 68, c16y + 88);
        tri.close_contour();
        tri.fill_to_canvas(cv, col, 235);
    } else if (nav_type == 1) {
        /* Android Home Circle (○) */
        cv.stroke_circle(cx, cy, 6, 2, col, 240);
        cv.fill_circle(cx, cy, 3, col, 180);
    } else {
        /* Android Recents Rounded Square (▢) */
        cv.stroke_round_rect_w(cx - 6, cy - 6, 12, 12, 3, 24, col, 235);
    }
}

} // namespace cos_icons
