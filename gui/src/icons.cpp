#include "icons.hpp"
#include "font.hpp"
#include "math_util.hpp"

namespace cos_icons {

void draw_app_icon(Canvas& cv, int x, int y, int size, AppIconId id) {
    int cx = x + size / 2;
    int cy = y + size / 2;
    int r  = size / 2 - 2;

    switch (id) {
        case ICON_BROWSER: {
            /* Firefox-inspired globe + warm orange-gold fox swirl */
            cv.fill_circle(cx, cy, r, 0xFF592ACB);
            cv.fill_circle(cx - 2, cy - 1, r - 3, 0xFF3A7BF4);
            /* Swirling orange crescent */
            cv.fill_circle(cx + 2, cy + 2, r - 2, 0xFFFF7139, 235);
            cv.fill_circle(cx - 3, cy - 3, r - 6, 0xFF6E38D8);
            cv.fill_circle(cx + 4, cy - 4, r / 3 + 1, 0xFFFFBD4F, 240);
            break;
        }

        case ICON_FILES: {
            /* Modern GNOME/Yaru Files cabinet / folder icon */
            cv.fill_round_rect(x + 3, y + 4, size - 6, size - 7, 7, 0xFF8C8C96);
            cv.fill_round_rect(x + 5, y + 2, size / 2 - 2, 7, 4, 0xFFA6A6B0);
            cv.fill_round_rect(x + 3, y + 9, size - 6, size - 12, 6, 0xFFDADAE0);
            cv.fill_round_rect(x + 5, y + 12, size - 10, (size - 16) / 2, 4, 0xFFF2F2F6);
            cv.fill_rect(cx - 4, y + 16, 8, 2, 0xFFE95420);
            break;
        }

        case ICON_MUSIC: {
            /* Rhythmbox / Amberol yellow speaker icon (like screenshot!) */
            cv.fill_round_rect(x + 4, y + 3, size - 8, size - 6, 7, 0xFFF5C211);
            cv.fill_circle(cx, cy + 2, r - 5, 0xFF241F31);
            cv.stroke_circle(cx, cy + 2, r - 7, 1, 0xFFF8E45C);
            cv.fill_circle(cx, cy + 2, 3, 0xFFF5C211);
            cv.fill_circle(cx - r / 2 + 2, y + 7, 2, 0xFF3D3846);
            cv.fill_circle(cx + r / 2 - 2, y + 7, 2, 0xFF3D3846);
            break;
        }

        case ICON_EDITOR: {
            /* Document / LibreWriter blue-header lined page */
            cv.fill_round_rect(x + 5, y + 3, size - 10, size - 6, 5, 0xFFF6F5F4);
            cv.fill_top_round_rect(x + 5, y + 3, size - 10, 9, 5, 0xFF3584E4);
            for (int row = 0; row < 4; row++) {
                int lw = (row == 3) ? (size - 22) : (size - 16);
                cv.fill_rect(x + 8, y + 16 + row * 4, lw, 2, 0xFF77767B);
            }
            break;
        }

        case ICON_APPCENTER: {
            /* Ubuntu App Center orange shopping bag with 'A' */
            cv.stroke_circle(cx, y + 8, 5, 2, 0xFFDEDDDA);
            cv.fill_round_rect(x + 4, y + 8, size - 8, size - 11, 6, 0xFFE95420);
            cv.fill_round_rect(x + 4, y + 8, size - 8, 5, 3, 0xFFF47442);
            cos_font::draw_text_centered(cv, cx, cy - 4, "A", 0xFFFFFFFFU, true);
            break;
        }

        case ICON_HELP: {
            /* Blue question mark circle */
            cv.fill_circle(cx, cy, r, 0xFF3584E4);
            cv.stroke_circle(cx, cy, r - 1, 1, 0xFF62A0EA);
            cos_font::draw_text_centered(cv, cx, cy - 8, "?", 0xFFFFFFFFU, true);
            break;
        }

        case ICON_SETTINGS: {
            /* GNOME Settings dark slate squircle + crisp silver gear */
            cv.fill_round_rect(x + 3, y + 3, size - 6, size - 6, 8, 0xFF4C4C54);
            cv.stroke_round_rect(x + 3, y + 3, size - 6, size - 6, 8, 0xFF6E6E78);
            for (int k = 0; k < 8; k++) {
                int ang = k * 128;
                int tx = cx + (cos_math::cos1024(ang) * (r - 5)) / 256;
                int ty = cy + (cos_math::sin1024(ang) * (r - 5)) / 256;
                cv.fill_circle(tx, ty, 3, 0xFFF2F2F6);
            }
            cv.fill_circle(cx, cy, r - 6, 0xFFF2F2F6);
            cv.fill_circle(cx, cy, 4, 0xFF3E3E46);
            break;
        }

        case ICON_TERMINAL: {
            /* GNOME Terminal / Ptyxis charcoal squircle with >_ */
            cv.fill_round_rect(x + 3, y + 4, size - 6, size - 8, 7, 0xFF241F31);
            cv.stroke_round_rect(x + 3, y + 4, size - 6, size - 8, 7, 0xFF5E5C64);
            cos_font::draw_text(cv, x + 8, cy - 8, ">_", 0xFFFFFFFFU, true, true);
            break;
        }

        case ICON_SYSMON: {
            /* GNOME System Monitor emerald graph */
            cv.fill_round_rect(x + 3, y + 4, size - 6, size - 8, 7, 0xFF1E322B);
            cv.stroke_round_rect(x + 3, y + 4, size - 6, size - 8, 7, 0xFF2EC27E);
            cv.draw_thick_line(x + 7, cy + 2, x + 13, cy + 2, 1, 0xFF2EC27E);
            cv.draw_thick_line(x + 13, cy + 2, x + 17, y + 9, 1, 0xFF57E389);
            cv.draw_thick_line(x + 17, y + 9, x + 22, cy + 7, 1, 0xFF57E389);
            cv.draw_thick_line(x + 22, cy + 7, x + 26, cy, 1, 0xFF2EC27E);
            cv.draw_thick_line(x + 26, cy, x + size - 7, cy, 1, 0xFF2EC27E);
            break;
        }

        case ICON_DISK: {
            /* Mounted Drive icon */
            cv.fill_round_rect(x + 5, y + 5, size - 10, size - 10, 5, 0xFFA8A8B2);
            cv.fill_round_rect(x + 5, cy + 4, size - 10, size / 2 - 9, 3, 0xFF5E5C64);
            cv.fill_circle(cx, cy - 3, 5, 0xFF77767B);
            cv.fill_circle(cx, cy - 3, 2, 0xFFDEDDDA);
            cv.fill_circle(x + size - 10, cy + 6, 1, 0xFF57E389);
            break;
        }

        case ICON_TRASH: {
            /* GNOME Trash bin */
            cv.fill_round_rect(x + 7, y + 6, size - 14, size - 10, 4, 0xFF9A9996);
            cv.fill_round_rect(x + 5, y + 4, size - 10, 4, 2, 0xFFC0BFBC);
            cv.fill_rect(x + 11, y + 11, 2, size - 18, 0xFF68676B);
            cv.fill_rect(cx - 1, y + 11, 2, size - 18, 0xFF68676B);
            cv.fill_rect(x + size - 13, y + 11, 2, size - 18, 0xFF68676B);
            break;
        }

        case ICON_SHOW_APPS: {
            /* Ubuntu Circle-of-Friends / Show Apps emblem at bottom-left */
            cv.stroke_circle(cx, cy, 9, 2, 0xFFFFFFFFU, 235);
            for (int k = 0; k < 3; k++) {
                int ang = k * 341 + 85;
                int dx = cx + (cos_math::cos1024(ang) * 11) / 256;
                int dy = cy + (cos_math::sin1024(ang) * 11) / 256;
                cv.fill_circle(dx, dy, 3, 0xFF1A1622U);
                cv.fill_circle(dx, dy, 2, 0xFFFFFFFFU);
            }
            break;
        }
    }
}

void draw_folder_icon(Canvas& cv, int x, int y, int w, int h, bool home_badge) {
    /* Yaru / Ubuntu 25.10 two-tone warm grey + orange-accent tab folder (matching screenshot!) */
    cv.fill_round_rect(x + 2, y + 3, w / 2 - 2, 9, 4, 0xFFD95826U);
    cv.fill_round_rect(x + 2, y + 7, w - 4, h - 10, 6, 0xFFC85022U);
    cv.fill_round_rect(x + 1, y + 11, w - 2, h - 13, 6, 0xFF8E8D94U);
    cv.fill_top_round_rect(x + 2, y + 11, w - 4, 4, 4, 0xFFA2A1A8U);

    if (home_badge) {
        int hx = x + w / 2;
        int hy = y + h / 2 + 4;
        cv.draw_thick_line(hx - 7, hy, hx, hy - 6, 1, 0xFFDCDCE2U);
        cv.draw_thick_line(hx, hy - 6, hx + 7, hy, 1, 0xFFDCDCE2U);
        cv.fill_rect(hx - 5, hy, 10, 7, 0xFFDCDCE2U);
        cv.fill_rect(hx - 2, hy + 3, 4, 4, 0xFF8E8D94U);
    }
}

void draw_file_icon(Canvas& cv, int x, int y, int w, int h) {
    cv.fill_round_rect(x + 6, y + 2, w - 12, h - 4, 4, 0xFFF4F4F8U);
    cv.stroke_round_rect(x + 6, y + 2, w - 12, h - 4, 4, 0xFFB8B8C4U);
    for (int i = 0; i < 4; i++) {
        cv.fill_rect(x + 11, y + 11 + i * 6, w - 22 - (i == 3 ? 6 : 0), 2, 0xFF90909CU);
    }
}

void draw_cursor(Canvas& cv, int x, int y) {
    /* Classic crisp GNOME Adwaita dark pointer with white outline */
    static const char* mask[18] = {
        "W...............",
        "WW..............",
        "WBW.............",
        "WBBW............",
        "WBBBW...........",
        "WBBBBW..........",
        "WBBBBBW.........",
        "WBBBBBBW........",
        "WBBBBBBBW.......",
        "WBBBBBBBBW......",
        "WBBBBBBBBBW.....",
        "WBBBBBBBBBBW....",
        "WBBBBBBWWWWWW...",
        "WBBBWBBW........",
        "WBBW.WBBW.......",
        "WBW..WBBW.......",
        "WW....WBBW......",
        "W......WW......."
    };
    for (int r = 0; r < 18; r++) {
        for (int c = 0; c < 16; c++) {
            char ch = mask[r][c];
            if (ch == 'W') cv.put_pixel(x + c, y + r, 0xFFFFFFFFU);
            else if (ch == 'B') cv.put_pixel(x + c, y + r, 0xFF141418U);
        }
    }
}

void draw_settings_sidebar_glyph(Canvas& cv, int cx, int cy, int cat_idx, uint32_t col) {
    switch (cat_idx) {
        case 0: /* Sound */
            cv.fill_rect(cx - 5, cy - 2, 3, 5, col);
            cv.draw_line(cx - 2, cy - 2, cx + 1, cy - 5, col);
            cv.draw_line(cx - 2, cy + 2, cx + 1, cy + 5, col);
            cv.draw_line(cx + 1, cy - 5, cx + 1, cy + 5, col);
            cv.stroke_circle(cx + 2, cy, 4, 1, col, 180);
            break;
        case 1: /* Power */
            cv.stroke_circle(cx, cy + 1, 5, 1, col);
            cv.fill_rect(cx - 1, cy - 6, 3, 5, col);
            break;
        case 2: /* Multitasking */
            cv.stroke_round_rect(cx - 6, cy - 4, 8, 7, 2, col);
            cv.stroke_round_rect(cx - 2, cy - 2, 8, 7, 2, col);
            break;
        case 3: /* Appearance */
            cv.stroke_round_rect(cx - 6, cy - 5, 12, 9, 2, col);
            cv.fill_circle(cx - 2, cy - 1, 2, col);
            cv.fill_rect(cx - 3, cy + 5, 6, 1, col);
            break;
        case 4: /* Ubuntu Desktop */
            cv.stroke_round_rect(cx - 6, cy - 5, 12, 10, 2, col);
            cv.fill_rect(cx - 5, cy - 4, 2, 8, col);
            break;
        case 5: /* Apps */
            for (int r = -1; r <= 1; r++)
                for (int c = -1; c <= 1; c++)
                    cv.fill_rect(cx + c * 4 - 1, cy + r * 4 - 1, 2, 2, col);
            break;
        case 6: /* Notifications */
            cv.stroke_circle(cx, cy - 1, 4, 1, col);
            cv.fill_rect(cx - 5, cy + 3, 10, 1, col);
            break;
        case 7: /* Search */
            cv.stroke_circle(cx - 1, cy - 1, 4, 1, col);
            cv.draw_line(cx + 2, cy + 2, cx + 5, cy + 5, col);
            break;
        case 8: /* Mouse & Touchpad */
            cv.stroke_round_rect(cx - 4, cy - 6, 8, 12, 4, col);
            cv.fill_rect(cx, cy - 4, 1, 3, col);
            break;
        case 9: /* Keyboard */
            cv.stroke_round_rect(cx - 6, cy - 4, 12, 8, 2, col);
            cv.fill_rect(cx - 3, cy + 1, 6, 1, col);
            break;
        case 10: /* Color Management */
            cv.stroke_circle(cx, cy, 5, 1, col);
            cv.fill_circle(cx - 2, cy - 1, 1, col);
            cv.fill_circle(cx + 2, cy - 1, 1, col);
            cv.fill_circle(cx, cy + 2, 1, col);
            break;
        case 11: /* Accessibility */
            cv.fill_circle(cx, cy - 5, 2, col);
            cv.draw_line(cx - 5, cy - 2, cx + 5, cy - 2, col);
            cv.draw_line(cx, cy - 2, cx, cy + 2, col);
            cv.draw_line(cx, cy + 2, cx - 3, cy + 6, col);
            cv.draw_line(cx, cy + 2, cx + 3, cy + 6, col);
            break;
        default: /* About C_OS */
            cv.stroke_circle(cx, cy, 5, 1, col);
            cv.fill_rect(cx, cy - 1, 1, 4, col);
            cv.put_pixel(cx, cy - 3, col);
            break;
    }
}

void draw_topbar_icons(Canvas& cv, int right_x, int cy, bool muted) {
    uint32_t col = 0xFFEAEAEFU;

    /* Accessibility human icon (left of system tray pill) */
    int ax = right_x - 78;
    cv.fill_circle(ax, cy - 4, 2, col);
    cv.draw_line(ax - 4, cy - 1, ax + 4, cy - 1, col);
    cv.draw_line(ax, cy - 1, ax, cy + 3, col);
    cv.draw_line(ax, cy + 3, ax - 2, cy + 6, col);
    cv.draw_line(ax, cy + 3, ax + 2, cy + 6, col);

    /* Network / Wi-Fi arc icon */
    int nx = right_x - 48;
    cv.fill_circle(nx, cy + 4, 1, col);
    cv.draw_line(nx - 3, cy + 1, nx, cy - 1, col);
    cv.draw_line(nx, cy - 1, nx + 3, cy + 1, col);
    cv.draw_line(nx - 5, cy - 2, nx, cy - 5, col);
    cv.draw_line(nx, cy - 5, nx + 5, cy - 2, col);

    /* Speaker icon */
    int sx = right_x - 30;
    cv.fill_rect(sx - 4, cy - 2, 3, 4, col);
    cv.draw_line(sx - 1, cy - 2, sx + 2, cy - 5, col);
    cv.draw_line(sx - 1, cy + 1, sx + 2, cy + 4, col);
    cv.draw_line(sx + 2, cy - 5, sx + 2, cy + 4, col);
    if (muted) {
        cv.draw_line(sx + 4, cy - 2, sx + 8, cy + 2, 0xFFFF6B6BU);
        cv.draw_line(sx + 8, cy - 2, sx + 4, cy + 2, 0xFFFF6B6BU);
    } else {
        cv.draw_line(sx + 5, cy - 2, sx + 5, cy + 2, col);
    }

    /* Power icon */
    int px = right_x - 12;
    cv.stroke_circle(px, cy + 1, 4, 1, col);
    cv.fill_rect(px, cy - 5, 1, 5, col);
}

} // namespace cos_icons
