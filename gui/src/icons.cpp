#include "icons.hpp"
#include "vector2d.hpp"
#include "font.hpp"
#include "math_util.hpp"

namespace cos_icons {

/* Official Mozilla Firefox Browser cubic-Bezier vector path (0..1000 normalized space) */
static const char* k_svg_firefox =
    "M949,335 C928,285,885,230,852,213 C879,266,895,320,901,360 L901,361 C846,224,753,169,677,49 "
    "C674,43,670,37,666,30 C664,27,662,24,661,20 C658,14,655,8,653,1 C653,1,653,0,652,0 L651,0 "
    "C543,63,499,174,487,244 C454,246,421,254,391,268 C385,271,383,278,385,284 C387,291,395,294,402,291 "
    "C428,279,456,271,485,269 L488,269 C515,267,543,271,570,278 L573,279 C582,282,591,285,599,289 "
    "C602,290,606,292,609,294 L614,296 C619,299,624,302,629,305 C664,326,693,357,714,392 "
    "C688,374,641,356,597,364 C771,451,724,751,483,740 C461,739,440,735,420,728 C412,725,405,722,397,718 "
    "C338,687,289,630,283,559 C283,559,306,476,443,476 C458,476,501,434,502,422 C501,418,417,385,384,353 "
    "C367,335,358,327,351,321 C347,317,343,314,338,311 C327,273,327,232,337,193 C287,215,248,251,220,283 "
    "L220,283 C201,259,202,178,203,162 C203,160,189,169,187,170 C170,182,154,196,140,211 "
    "C123,227,108,246,95,265 C63,309,41,359,30,412 C29,412,25,432,22,456 C21,460,20,464,20,468 "
    "C19,477,18,486,17,495 L17,497 L16,513 L16,516 C16,783,233,1000,501,1000 C740,1000,939,826,978,597 "
    "C979,591,980,585,980,579 C990,496,979,408,949,335 Z";

/* Official Android Robot cubic-Bezier vector path (0..1000 normalized space, even-odd eyes) */
static const char* k_svg_android =
    "M768,232 C740,280,712,329,684,377 C682,377,681,376,679,376 C603,347,534,342,495,343 "
    "C418,344,355,362,318,377 C314,371,245,251,233,232 C232,229,230,226,227,224 C214,209,190,203,170,215 "
    "C150,227,140,254,154,278 L235,418 C236,419,214,429,177,460 C121,507,19,616,0,791 L1000,791 "
    "C995,745,985,704,969,663 C938,584,892,526,855,489 C828,462,798,439,766,419 C793,372,821,325,848,278 "
    "C856,263,856,245,847,231 C840,218,827,210,812,209 C790,207,773,222,768,232 Z "
    "M767,584 C783,609,780,640,760,653 C740,666,711,657,694,632 C678,608,681,577,701,564 C720,550,750,559,767,584 Z "
    "M300,564 C320,577,323,608,307,632 C290,657,261,666,241,653 C221,640,218,609,234,584 C251,559,280,550,300,564 Z";

/* Ubuntu Yaru Official settings-app-symbolic.svg cubic-Bezier gear path (0..1000 normalized space) */
static const char* k_svg_yaru_gear =
    "M511,62 C356,58,204,137,121,281 C0,490,72,758,281,878 C491,999,759,928,879,719 "
    "C1000,510,928,242,718,121 C653,83,582,64,511,63 Z "
    "M500,125 C707,125,875,293,875,500 C875,707,707,875,500,875 C293,875,125,707,125,500 C125,293,293,125,500,125 Z "
    "M418,8 L418,104 C472,93,528,93,583,104 L583,8 Z "
    "M246,69 L121,176 L182,249 C217,206,260,170,309,144 Z "
    "M754,70 L692,144 C696,146,699,148,703,150 C747,176,786,210,818,250 L881,175 Z "
    "M28,334 L1,496 L96,513 C94,457,104,402,124,351 Z "
    "M971,334 L876,351 C897,402,907,457,905,513 L1001,496 Z "
    "M116,627 L32,676 L115,818 L199,770 C162,728,134,680,116,627 Z "
    "M885,627 C876,654,865,679,852,703 C838,727,822,750,803,770 L887,819 L968,676 Z "
    "M288,844 L254,936 L409,992 L442,901 C391,894,343,877,298,851 C295,849,291,847,288,844 Z "
    "M714,845 C666,874,614,894,559,901 L592,993 L746,935 Z "
    "M478,188 C378,195,283,250,229,343 C143,492,195,684,344,770 C493,857,685,805,771,656 "
    "C857,507,805,316,656,229 C600,197,538,184,478,188 Z "
    "M500,250 C638,250,750,362,750,500 C750,638,638,750,500,750 C362,750,250,638,250,500 C250,362,362,250,500,250 Z";

static VectorPath g_icon_vp;

void draw_firefox_logo(Canvas& cv, int x, int y, int size) {
    int cx16 = x * 16 + size * 8;
    int cy16 = y * 16 + size * 8 + (size * 16) / 24;
    int r16  = (size * 16 * 37) / 100;

    /* Deep Firefox Quantum violet-indigo-cyan globe core */
    cv.fill_circle_f16(cx16, cy16, r16, 0xFF592ACBU, 255);
    cv.fill_circle_f16(cx16 - (size * 16) / 18, cy16 - (size * 16) / 16, (r16 * 82) / 100, 0xFF7542E5U, 235);
    cv.fill_circle_f16(cx16 + (size * 16) / 16, cy16 - (size * 16) / 12, (r16 * 48) / 100, 0xFF0090EDU, 200);

    /* Official Firefox cubic-Bezier fox wrapping the globe with 3-stop golden-orange-magenta gradient */
    int pad = size / 16;
    g_icon_vp.clear();
    g_icon_vp.append_svg_norm1000(k_svg_firefox, x + pad, y + pad, size - pad * 2, size - pad * 2);
    g_icon_vp.fill_gradient_to_canvas(cv, 0xFFFFBD4FU, 0xFFFF6611U, 0xFFE31587U, 255, false);
}

void draw_android_svg(Canvas& cv, int x, int y, int size, uint32_t col) {
    g_icon_vp.clear();
    g_icon_vp.append_svg_norm1000(k_svg_android, x, y, size, size);
    g_icon_vp.fill_to_canvas(cv, col, 255, true);
}

void draw_window_button(Canvas& cv, int cx, int cy, WinBtnType type, uint32_t bg_col, uint32_t fg_col) {
    int c16x = cx * 16 + 8;
    int c16y = cy * 16 + 8;
    cv.fill_circle_f16(c16x, c16y, 12 * 16, bg_col, 255);

    if (type == WINBTN_MINIMIZE) {
        cv.draw_capsule_16(c16x - 72, c16y + 24, c16x + 72, c16y + 24, 12, fg_col, 245);
    } else if (type == WINBTN_MAXIMIZE) {
        cv.stroke_round_rect_w(cx - 5, cy - 5, 11, 11, 3, 22, fg_col, 240);
    } else {
        cv.draw_capsule_16(c16x - 62, c16y - 62, c16x + 62, c16y + 62, 12, fg_col, 245);
        cv.draw_capsule_16(c16x + 62, c16y - 62, c16x - 62, c16y + 62, 12, fg_col, 245);
    }
}

void draw_app_icon(Canvas& cv, int x, int y, int size, AppIconId id) {
    int cx16 = x * 16 + size * 8;
    int cy16 = y * 16 + size * 8;
    int r16  = (size * 8) - 24;
    int rad  = cos_math::max_i(8, (size * 26) / 100);
    int pad  = cos_math::max_i(2, size / 12);

    switch (id) {
        case ICON_MATERIAL_YOU: {
            /* Flagship Android Material You Adaptive Circle + Official Android SVG */
            cv.fill_circle_f16(cx16, cy16, r16, 0xFF6750A4U, 255);
            cv.fill_circle_f16(cx16, cy16 - 12, r16 - 24, 0xFF7B61FFU, 150);
            cv.stroke_circle_f16(cx16, cy16, r16, 16, 0xFFEADDFFU, 130);
            int asz = (size * 64) / 100;
            draw_android_svg(cv, x + (size - asz) / 2, y + (size - asz) / 2 - size / 24, asz, 0xFFF6EEFFU);
            break;
        }

        case ICON_BROWSER: {
            /* Official Mozilla Firefox Quantum Vector Icon */
            cv.fill_circle_f16(cx16, cy16, r16, 0xFF20123AU, 255);
            draw_firefox_logo(cv, x + pad, y + pad, size - pad * 2);
            break;
        }

        case ICON_FILES: {
            /* Smooth Yaru/Material Files folder squircle */
            cv.draw_vector_panel(x + pad, y + pad, size - pad * 2, size - pad * 2, rad,
                                 0xFF4285F4U, 0xFF1A73E8U, 0xFF7BAAF7U, 16);
            int fw = (size * 58) / 100;
            int fh = (size * 44) / 100;
            int fx = x + (size - fw) / 2;
            int fy = y + (size - fh) / 2 + 2;
            cv.fill_round_rect(fx, fy - 4, fw / 2 - 1, 8, 3, 0xFFFFE082U);
            cv.draw_vector_panel(fx, fy, fw, fh, 5, 0xFFFFF8E1U, 0xFFFFECB3U, 0, 0);
            break;
        }

        case ICON_MUSIC: {
            /* Material You Music Player adaptive icon with vector note/woofer */
            cv.draw_vector_panel(x + pad, y + pad, size - pad * 2, size - pad * 2, rad,
                                 0xFFFFB74DU, 0xFFF57C00U, 0xFFFFCC80U, 16);
            cv.fill_circle_f16(cx16, cy16 + 16, (r16 * 64) / 100, 0xFF26192EU, 255);
            cv.stroke_circle_f16(cx16, cy16 + 16, (r16 * 46) / 100, 18, 0xFFFFD54FU, 235);
            cv.fill_circle_f16(cx16, cy16 + 16, (r16 * 18) / 100, 0xFFFFCA28U, 255);
            break;
        }

        case ICON_EDITOR: {
            /* Material Document Editor vector card */
            cv.draw_vector_panel(x + pad + 1, y + pad, size - pad * 2 - 2, size - pad * 2, rad - 2,
                                 0xFFFFFFFFU, 0xFFECEFF4U, 0xFFB8C2D0U, 16);
            cv.fill_top_round_rect(x + pad + 1, y + pad, size - pad * 2 - 2, size / 4, rad - 2, 0xFF6750A4U);
            int lx = x + pad + size / 6;
            int lw = size - (pad + size / 6) * 2;
            for (int row = 0; row < 3; row++) {
                int yrow = y + size / 2 - 2 + row * (size / 7);
                cv.fill_round_rect(lx, yrow, (row == 2) ? (lw * 2) / 3 : lw, 3, 1, 0xFF79747EU);
            }
            break;
        }

        case ICON_APPCENTER: {
            /* Material App Store bag with smooth Bezier handle */
            cv.draw_vector_panel(x + pad, y + pad, size - pad * 2, size - pad * 2, rad,
                                 0xFF00897BU, 0xFF00695CU, 0xFF4DB6ACU, 16);
            /* Play-style triangle prism in white/mint */
            int p1x = cx16 - (size * 16) / 7;
            int p2x = cx16 + (size * 16) / 5;
            int py0 = cy16 - (size * 16) / 5;
            int py1 = cy16 + (size * 16) / 5;
            g_icon_vp.clear();
            g_icon_vp.move_to_16(p1x, py0);
            g_icon_vp.line_to_16(p2x, cy16);
            g_icon_vp.line_to_16(p1x, py1);
            g_icon_vp.close_contour();
            g_icon_vp.fill_gradient_to_canvas(cv, 0xFFFFFFFFU, 0xFFB2DFDBU, 0xFF80CBC4U, 255);
            break;
        }

        case ICON_HELP: {
            cv.fill_circle_f16(cx16, cy16, r16, 0xFF2B78DCU, 255);
            cv.stroke_circle_f16(cx16, cy16, r16, 16, 0xFF8AB4F8U, 160);
            cos_font::draw_text_centered(cv, x + size / 2, y + size / 2 - size / 4, "?", 0xFFFFFFFFU, true, (size * 45) / 100);
            break;
        }

        case ICON_SETTINGS: {
            /* Official Ubuntu Yaru SVG Gear inside Material Slate Squircle */
            cv.draw_vector_panel(x + pad, y + pad, size - pad * 2, size - pad * 2, rad,
                                 0xFF545B6BU, 0xFF3A3F4BU, 0xFF767E91U, 16);
            int gsz = (size * 64) / 100;
            g_icon_vp.clear();
            g_icon_vp.append_svg_norm1000(k_svg_yaru_gear, x + (size - gsz) / 2, y + (size - gsz) / 2, gsz, gsz);
            g_icon_vp.fill_gradient_to_canvas(cv, 0xFFFFFFFFU, 0xFFE8EAEDU, 0xFFCFD4DCU, 255, true);
            break;
        }

        case ICON_TERMINAL: {
            /* Crisp Vector Terminal Squircle */
            cv.draw_vector_panel(x + pad, y + pad, size - pad * 2, size - pad * 2, rad,
                                 0xFF2B2538U, 0xFF191522U, 0xFF625B71U, 18);
            int sx = x + size / 4;
            int sy = y + size / 2;
            cv.draw_capsule_16(sx * 16, (sy - size / 7) * 16, (sx + size / 6) * 16, sy * 16, 18, 0xFFD0BCFFU);
            cv.draw_capsule_16((sx + size / 6) * 16, sy * 16, sx * 16, (sy + size / 7) * 16, 18, 0xFFD0BCFFU);
            cv.draw_capsule_16((sx + size / 4) * 16, (sy + size / 7) * 16, (sx + size / 2 - 2) * 16, (sy + size / 7) * 16, 18, 0xFFEADDFFU);
            break;
        }

        case ICON_SYSMON: {
            /* Smooth Vector ECG Telemetry Icon */
            cv.draw_vector_panel(x + pad, y + pad, size - pad * 2, size - pad * 2, rad,
                                 0xFF1B3B32U, 0xFF102620U, 0xFF2EC27EU, 18);
            int x0 = (x + pad + 5) * 16;
            int x4 = (x + size - pad - 5) * 16;
            int xm = cx16;
            cv.draw_capsule_16(x0, cy16 + 16, xm - 72, cy16 + 16, 16, 0xFF34D084U);
            cv.draw_capsule_16(xm - 72, cy16 + 16, xm - 28, cy16 - (size * 16) / 4, 16, 0xFF69F0AEU);
            cv.draw_capsule_16(xm - 28, cy16 - (size * 16) / 4, xm + 28, cy16 + (size * 16) / 5, 16, 0xFF69F0AEU);
            cv.draw_capsule_16(xm + 28, cy16 + (size * 16) / 5, xm + 68, cy16, 16, 0xFF34D084U);
            cv.draw_capsule_16(xm + 68, cy16, x4, cy16, 16, 0xFF34D084U);
            break;
        }

        case ICON_DISK: {
            cv.draw_vector_panel(x + pad + 2, y + pad + 2, size - pad * 2 - 4, size - pad * 2 - 4, 8,
                                 0xFFB8B8C2U, 0xFF8C8C98U, 0xFF6E6E7AU, 16);
            cv.fill_circle_f16(cx16, cy16 - 24, (r16 * 35) / 100, 0xFF52525EU, 255);
            cv.fill_circle_f16(cx16, cy16 - 24, (r16 * 14) / 100, 0xFFF4F4FAU, 255);
            break;
        }

        case ICON_TRASH: {
            cv.draw_vector_panel(x + pad + 4, y + pad + 5, size - pad * 2 - 8, size - pad * 2 - 7, 6,
                                 0xFFA8A8B4U, 0xFF7D7D8AU, 0xFF646470U, 16);
            cv.draw_vector_panel(x + pad + 2, y + pad + 2, size - pad * 2 - 4, 5, 2,
                                 0xFFD8D8E2U, 0xFFB4B4C0U, 0, 0);
            break;
        }

        case ICON_SHOW_APPS: {
            cv.fill_circle_f16(cx16, cy16, r16, 0xFF6750A4U, 255);
            for (int r = -1; r <= 1; r++) {
                for (int c = -1; c <= 1; c++) {
                    cv.fill_circle_f16(cx16 + c * 96, cy16 + r * 96, 28, 0xFFFFFFFFU, 255);
                }
            }
            break;
        }
    }
}

void draw_folder_icon(Canvas& cv, int x, int y, int w, int h, bool home_badge) {
    /* Material You / Yaru smooth vector folder */
    cv.fill_round_rect(x + 2, y + 3, w / 2 - 1, 12, 5, 0xFF9A82DBU);
    cv.draw_vector_panel(x + 2, y + 7, w - 4, h - 9, 8,
                         0xFF7F67BEU, 0xFF6750A4U, 0xFF584290U, 14);
    cv.draw_vector_panel(x + 1, y + 12, w - 2, h - 13, 8,
                         0xFFEADDFFU, 0xFFD0BCFFU, 0xFFB69DF8U, 16);

    if (home_badge) {
        int hx16 = x * 16 + w * 8;
        int hy16 = y * 16 + h * 8 + 64;
        cv.draw_capsule_16(hx16 - 112, hy16, hx16, hy16 - 96, 15, 0xFF4F378BU);
        cv.draw_capsule_16(hx16, hy16 - 96, hx16 + 112, hy16, 15, 0xFF4F378BU);
        cv.fill_round_rect(x + w / 2 - 5, y + h / 2 + 4, 10, 7, 2, 0xFF4F378BU);
    }
}

void draw_file_icon(Canvas& cv, int x, int y, int w, int h) {
    cv.draw_vector_panel(x + 6, y + 2, w - 12, h - 4, 7,
                         0xFFFFFFFFU, 0xFFECE6F0U, 0xFFCAC4D0U, 16);
    for (int i = 0; i < 4; i++) {
        cv.fill_round_rect(x + 11, y + 11 + i * 6, w - 22 - (i == 3 ? 6 : 0), 2, 1, 0xFF79747EU);
    }
}

/* Pre-rasterized 28x28 ultra-smooth anti-aliased vector pointer cursor */
static uint32_t cursor_rgba[CURSOR_SIZE * CURSOR_SIZE];
static bool     cursor_built = false;

static void build_vector_cursor() {
    VectorPath outer_p;
    outer_p.move_to_16(20,  16);
    outer_p.line_to_16(20,  332);
    outer_p.line_to_16(96,  260);
    outer_p.line_to_16(142, 368);
    outer_p.line_to_16(192, 346);
    outer_p.line_to_16(146, 240);
    outer_p.line_to_16(246, 240);
    outer_p.close_contour();

    VectorPath inner_p;
    inner_p.move_to_16(38,  52);
    inner_p.line_to_16(38,  290);
    inner_p.line_to_16(100, 232);
    inner_p.line_to_16(148, 342);
    inner_p.line_to_16(170, 332);
    inner_p.line_to_16(122, 222);
    inner_p.line_to_16(210, 222);
    inner_p.close_contour();

    uint8_t a_out[CURSOR_SIZE * CURSOR_SIZE];
    uint8_t a_in[CURSOR_SIZE * CURSOR_SIZE];
    outer_p.rasterize_alpha(a_out, 0, 0, CURSOR_SIZE, CURSOR_SIZE, false);
    inner_p.rasterize_alpha(a_in,  0, 0, CURSOR_SIZE, CURSOR_SIZE, false);

    for (int y = 0; y < CURSOR_SIZE; y++) {
        for (int x = 0; x < CURSOR_SIZE; x++) {
            int idx = y * CURSOR_SIZE + x;
            uint8_t sh = 0;
            if (x >= 2 && y >= 2) {
                sh = (uint8_t)((a_out[(y - 2) * CURSOR_SIZE + (x - 1)] * 95U) >> 8);
            }
            uint8_t wo = a_out[idx];
            uint8_t bi = a_in[idx];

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
                r = (24U * bi + r * inv) / 255U;
                g = (20U * bi + g * inv) / 255U;
                b = (34U * bi + b * inv) / 255U;
                if (bi > a) a = bi;
            }
            cursor_rgba[idx] = (a << 24) | (r << 16) | (g << 8) | b;
        }
    }
    cursor_built = true;
}

void draw_cursor(Canvas& cv, int x, int y) {
    if (!cursor_built) build_vector_cursor();
    for (int r = 0; r < CURSOR_SIZE; r++) {
        for (int c = 0; c < CURSOR_SIZE; c++) {
            uint32_t px = cursor_rgba[r * CURSOR_SIZE + c];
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
            g_icon_vp.clear();
            g_icon_vp.move_to_16(x16 - 48, y16 - 32);
            g_icon_vp.line_to_16(x16 + 16, y16 - 84);
            g_icon_vp.line_to_16(x16 + 16, y16 + 84);
            g_icon_vp.line_to_16(x16 - 48, y16 + 32);
            g_icon_vp.close_contour();
            g_icon_vp.add_arc_stroke_16(x16 + 16, y16, 68, -140, 140, 11);
            g_icon_vp.fill_to_canvas(cv, col, 235);
            break;
        }
        case 1: { /* Power */
            g_icon_vp.clear();
            g_icon_vp.add_arc_stroke_16(x16, y16 + 12, 82, -160, 672, 12);
            g_icon_vp.fill_to_canvas(cv, col, 240);
            cv.draw_capsule_16(x16, y16 - 92, x16, y16 - 8, 12, col);
            break;
        }
        case 2:
            cv.stroke_round_rect_w(cx - 6, cy - 4, 8, 7, 2, 18, col);
            cv.stroke_round_rect_w(cx - 2, cy - 2, 8, 7, 2, 18, col);
            break;
        case 3:
            cv.stroke_round_rect_w(cx - 6, cy - 5, 12, 9, 3, 18, col);
            cv.fill_circle_f16(x16 - 32, y16 - 16, 32, col);
            cv.draw_capsule_16(x16 - 48, y16 + 84, x16 + 48, y16 + 84, 10, col);
            break;
        case 4:
            cv.stroke_round_rect_w(cx - 6, cy - 5, 12, 10, 3, 18, col);
            cv.fill_round_rect(cx - 4, cy - 3, 2, 6, 1, col);
            break;
        case 5:
            for (int r = -1; r <= 1; r++)
                for (int c = -1; c <= 1; c++)
                    cv.fill_circle_f16(x16 + c * 64, y16 + r * 64, 18, col);
            break;
        case 6:
            cv.stroke_circle_f16(x16, y16 - 16, 64, 18, col);
            cv.draw_capsule_16(x16 - 76, y16 + 52, x16 + 76, y16 + 52, 10, col);
            break;
        case 7:
            cv.stroke_circle_f16(x16 - 16, y16 - 16, 64, 18, col);
            cv.draw_capsule_16(x16 + 28, y16 + 28, x16 + 82, y16 + 82, 12, col);
            break;
        case 8:
            cv.stroke_round_rect_w(cx - 4, cy - 6, 9, 12, 4, 18, col);
            cv.draw_capsule_16(x16, y16 - 60, x16, y16 - 20, 10, col);
            break;
        case 9:
            cv.stroke_round_rect_w(cx - 6, cy - 4, 13, 9, 2, 18, col);
            cv.draw_capsule_16(x16 - 44, y16 + 24, x16 + 44, y16 + 24, 10, col);
            break;
        case 10:
            cv.stroke_circle_f16(x16, y16, 80, 18, col);
            cv.fill_circle_f16(x16 - 32, y16 - 16, 18, col);
            cv.fill_circle_f16(x16 + 32, y16 - 16, 18, col);
            cv.fill_circle_f16(x16, y16 + 32, 18, col);
            break;
        case 11:
            cv.fill_circle_f16(x16, y16 - 80, 32, col);
            cv.draw_capsule_16(x16 - 76, y16 - 28, x16 + 76, y16 - 28, 10, col);
            cv.draw_capsule_16(x16, y16 - 28, x16, y16 + 28, 11, col);
            cv.draw_capsule_16(x16, y16 + 28, x16 - 46, y16 + 92, 10, col);
            cv.draw_capsule_16(x16, y16 + 28, x16 + 46, y16 + 92, 10, col);
            break;
        default:
            cv.stroke_circle_f16(x16, y16, 80, 18, col);
            cv.draw_capsule_16(x16, y16 - 12, x16, y16 + 48, 11, col);
            cv.fill_circle_f16(x16, y16 - 48, 18, col);
            break;
    }
}

void draw_topbar_icons(Canvas& cv, int right_x, int cy, bool muted, uint32_t col) {
    int y16 = cy * 16 + 8;

    /* [1] Wi-Fi smooth Android signal fan */
    int nx = right_x - 108;
    int nx16 = nx * 16 + 8;
    cv.fill_circle_f16(nx16, (cy + 4) * 16 + 8, 22, col);
    g_icon_vp.clear();
    g_icon_vp.add_arc_stroke_16(nx16, (cy + 4) * 16, 4 * 16 + 4, 650, 886, 11);
    g_icon_vp.add_arc_stroke_16(nx16, (cy + 4) * 16, 8 * 16,     650, 886, 11);
    g_icon_vp.fill_to_canvas(cv, col, 245);

    /* [2] Android Cellular Signal Triangle */
    int cx_sig = right_x - 82;
    g_icon_vp.clear();
    g_icon_vp.move_to_16((cx_sig - 6) * 16, (cy + 6) * 16);
    g_icon_vp.line_to_16((cx_sig + 6) * 16, (cy - 6) * 16);
    g_icon_vp.line_to_16((cx_sig + 6) * 16, (cy + 6) * 16);
    g_icon_vp.close_contour();
    g_icon_vp.fill_to_canvas(cv, col, 240);

    /* [3] Sound / Volume vector glyph */
    int sx = right_x - 58;
    int sx16 = sx * 16 + 8;
    cv.fill_round_rect(sx - 4, cy - 2, 3, 5, 1, col);
    g_icon_vp.clear();
    g_icon_vp.move_to_16(sx16 - 24, y16 - 32);
    g_icon_vp.line_to_16(sx16 + 24, y16 - 76);
    g_icon_vp.line_to_16(sx16 + 24, y16 + 76);
    g_icon_vp.line_to_16(sx16 - 24, y16 + 32);
    g_icon_vp.close_contour();
    if (!muted) {
        g_icon_vp.add_arc_stroke_16(sx16 + 24, y16, 56, -140, 140, 11);
    }
    g_icon_vp.fill_to_canvas(cv, col, 245);
    if (muted) {
        cv.draw_capsule_16(sx16 + 48, y16 - 32, sx16 + 104, y16 + 32, 10, 0xFFFF6B6BU);
        cv.draw_capsule_16(sx16 + 104, y16 - 32, sx16 + 48, y16 + 32, 10, 0xFFFF6B6BU);
    }

    /* [4] Android Horizontal Battery Capsule (98%) */
    int bx = right_x - 36;
    cv.stroke_round_rect_w(bx, cy - 5, 22, 11, 3, 20, col, 240);
    cv.fill_round_rect(bx + 2, cy - 3, 17, 7, 2, 0xFF81C995U);
    cv.fill_round_rect(bx + 22, cy - 2, 2, 5, 1, col, 225);
}

void draw_android_nav_glyph(Canvas& cv, int cx, int cy, int nav_type, uint32_t col) {
    int c16x = cx * 16 + 8;
    int c16y = cy * 16 + 8;
    if (nav_type == 0) {
        g_icon_vp.clear();
        g_icon_vp.move_to_16(c16x - 92, c16y);
        g_icon_vp.line_to_16(c16x + 76, c16y - 96);
        g_icon_vp.line_to_16(c16x + 76, c16y + 96);
        g_icon_vp.close_contour();
        g_icon_vp.fill_to_canvas(cv, col, 240);
    } else if (nav_type == 1) {
        cv.stroke_circle_f16(c16x, c16y, 7 * 16, 28, col, 245);
        cv.fill_circle_f16(c16x, c16y, 3 * 16 + 8, col, 190);
    } else {
        cv.stroke_round_rect_w(cx - 7, cy - 7, 14, 14, 4, 26, col, 240);
    }
}

} // namespace cos_icons
