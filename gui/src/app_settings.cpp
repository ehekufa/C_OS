#include "apps.hpp"
#include "desktop.hpp"
#include "theme.hpp"
#include "wallpaper.hpp"
#include "font.hpp"
#include "math_util.hpp"
#include "speaker.h"
#include "mouse.h"
#include "cpu.h"
#include "pmm.h"
#include "vbe.h"
#include "pci.h"
#include "pit.h"
#include "string.h"

Window::Window(const char* t, AppIconId icon, int px, int py, int pw, int ph, bool custom_hdr)
    : icon_id(icon), x(px), y(py), w(pw), h(ph),
      saved_x(px), saved_y(py), saved_w(pw), saved_h(ph),
      workspace(0), visible(true), minimized(false), maximized(false),
      custom_header(custom_hdr) {
    strncpy(title, t ? t : "Window", sizeof(title) - 1);
    title[sizeof(title) - 1] = '\0';
}

void Window::toggle_maximize(int desk_x, int desk_y, int desk_w, int desk_h) {
    if (!maximized) {
        saved_x = x; saved_y = y; saved_w = w; saved_h = h;
        x = desk_x; y = desk_y; w = desk_w; h = desk_h;
        maximized = true;
    } else {
        x = saved_x; y = saved_y; w = saved_w; h = saved_h;
        maximized = false;
    }
}

static const int SETTINGS_CAT_COUNT = 13;
static const char* cat_names_en[SETTINGS_CAT_COUNT] = {
    "Sound",
    "Power",
    "Multitasking",
    "Appearance",
    "Ubuntu Desktop",
    "Apps",
    "Notifications",
    "Search",
    "Mouse & Touchpad",
    "Keyboard",
    "Color Management",
    "Accessibility",
    "About System"
};

static const char* cat_names_ru[SETTINGS_CAT_COUNT] = {
    "Звук",
    "Питание",
    "Многозадачность",
    "Внешний вид",
    "Рабочий стол",
    "Приложения",
    "Уведомления",
    "Поиск",
    "Мышь и тачпад",
    "Клавиатура",
    "Цвет",
    "Спецвозможности",
    "О системе"
};

SettingsWindow::SettingsWindow(int scr_w, int scr_h)
    : Window("Settings", ICON_SETTINGS,
             scr_w - 474, 62, 464, cos_math::min_i(636, scr_h - 74), true),
      selected_cat(3), /* Appearance open by default (matches Ubuntu 25.10 screenshot!) */
      scroll_y(0),
      dragging_vol(false) {}

void SettingsWindow::draw_content(Canvas& cv, int cx, int cy, int cw, int ch, bool focused) {
    (void)focused;
    int side_w = 176;
    int pane_x = cx + side_w;
    int pane_w = cw - side_w;
    int hdr_h  = 40;

    uint32_t side_col   = g_theme.sidebar_bg();
    uint32_t main_col   = g_theme.win_bg();
    uint32_t card_col   = g_theme.card_bg();
    uint32_t border_col = g_theme.border_col();
    uint32_t txt_pri    = g_theme.text_primary();
    uint32_t txt_sec    = g_theme.text_secondary();
    uint32_t accent     = g_theme.accent_color();

    /* Split Libadwaita rounded window without double-blending outer corners */
    cv.set_clip(cx, cy, side_w, ch);
    cv.fill_round_rect(cx, cy, side_w + 16, ch, 12, side_col);

    cv.set_clip(pane_x, cy, pane_w, ch);
    cv.fill_round_rect(pane_x - 16, cy, pane_w + 16, ch, 12, main_col);

    cv.set_clip(cx, cy, cw, ch);

    /* Vertical divider between sidebar & content */
    cv.fill_rect(pane_x, cy + 1, 1, ch - 2, border_col);

    /* Left Sidebar Header: Search icon + "Settings" + Menu icon */
    cos_icons::draw_settings_sidebar_glyph(cv, cx + 18, cy + 20, 7, txt_sec);
    cos_font::draw_text_centered(cv, cx + side_w / 2 + 2, cy + 11,
                                 g_theme.russian_ui ? "Настройки" : "Settings", txt_pri, true, 14);
    /* Smooth vector hamburger menu icon */
    for (int i = -1; i <= 1; i++) {
        cv.draw_capsule_16((cx + side_w - 22) * 16, (cy + 20 + i * 4) * 16,
                           (cx + side_w - 12) * 16, (cy + 20 + i * 4) * 16, 10, txt_sec);
    }

    /* Right Content Header: Page title + smooth circular vector Minimize & Close buttons */
    const char* page_title = g_theme.russian_ui ? cat_names_ru[selected_cat] : cat_names_en[selected_cat];
    cos_font::draw_text_centered(cv, pane_x + pane_w / 2 - 14, cy + 11, page_title, txt_pri, true, 14);

    cos_icons::draw_window_button(cv, cx + cw - 46, cy + 20, WINBTN_MINIMIZE, g_theme.hover_bg(), txt_pri);
    cos_icons::draw_window_button(cv, cx + cw - 19, cy + 20, WINBTN_CLOSE,    g_theme.hover_bg(), txt_pri);

    /* Subtle header separator */
    cv.fill_rect(cx, cy + hdr_h, cw, 1, border_col);

    /* Sidebar Categories List */
    int item_y = cy + hdr_h + 8;
    for (int i = 0; i < SETTINGS_CAT_COUNT; i++) {
        int row_h = 36;
        if (i == 5 || i == 8 || i == 11) {
            cv.fill_rect(cx + 12, item_y + 2, side_w - 24, 1, border_col);
            item_y += 7;
        }
        if (item_y + row_h > cy + ch - 4) break;

        if (i == selected_cat) {
            cv.draw_vector_panel(cx + 8, item_y, side_w - 16, row_h, 9,
                                 g_theme.selected_row_bg(), g_theme.selected_row_bg(), 0, 0);
        }
        cos_icons::draw_settings_sidebar_glyph(cv, cx + 22, item_y + row_h / 2, i, txt_pri);
        const char* lbl = g_theme.russian_ui ? cat_names_ru[i] : cat_names_en[i];
        cos_font::draw_text_clipped(cv, cx + 38, item_y + 11, side_w - 46, lbl, txt_pri, i == selected_cat, 13);
        item_y += row_h + 2;
    }

    /* Right Pane Content Area */
    cv.set_clip(pane_x + 1, cy + hdr_h + 1, pane_w - 2, ch - hdr_h - 2);
    int rx = pane_x + 14;
    int ry = cy + hdr_h + 12 - scroll_y;
    int rw = pane_w - 28;

    if (selected_cat == 3) {
        /* === APPEARANCE PAGE (Matches Ubuntu 25.10 Screenshot!) === */
        int card_h = ch - hdr_h - 20;
        cv.draw_vector_panel(rx, cy + hdr_h + 10, rw, card_h, 12, card_col, card_col, border_col, 16);

        int grid_x0 = rx + (rw - (THUMB_W * 2 + 12)) / 2;
        int grid_y0 = ry + 12;

        for (int i = 0; i < WALLPAPER_COUNT; i++) {
            int col = i % 2;
            int row = i / 2;
            int tx = grid_x0 + col * (THUMB_W + 12);
            int ty = grid_y0 + row * (THUMB_H + 12);

            const uint32_t* thumb = cos_wallpaper::get_thumbnail(i);
            if (thumb) {
                cv.blit_rounded_card(thumb, THUMB_W, THUMB_H, tx, ty, 9);
                if (i == cos_wallpaper::get_active()) {
                    cv.stroke_round_rect_w(tx - 3, ty - 3, THUMB_W + 6, THUMB_H + 6, 11, 36, accent);
                } else {
                    cv.stroke_round_rect_w(tx, ty, THUMB_W, THUMB_H, 9, 14, 0xFF000000U, 35);
                }
            }
        }

        /* In the bottom-right slot (row 5, col 1), provide quick Dark/Light & Accent vector controls! */
        int sx = grid_x0 + (THUMB_W + 12);
        int sy = grid_y0 + 5 * (THUMB_H + 12);
        cv.draw_vector_panel(sx, sy, THUMB_W, THUMB_H, 9, g_theme.sidebar_bg(), g_theme.sidebar_bg(), border_col, 16);

        /* Smooth Vector Light / Dark toggle buttons */
        uint32_t l_bg = !g_theme.dark_mode ? accent : g_theme.hover_bg();
        uint32_t d_bg =  g_theme.dark_mode ? accent : g_theme.hover_bg();
        cv.draw_vector_button(sx + 6, sy + 7, 50, 24, 7, l_bg, 0);
        cos_font::draw_text_centered(cv, sx + 31, sy + 11, "Light", !g_theme.dark_mode ? 0xFFFFFFFFU : txt_pri, !g_theme.dark_mode, 13);

        cv.draw_vector_button(sx + 62, sy + 7, 50, 24, 7, d_bg, 0);
        cos_font::draw_text_centered(cv, sx + 87, sy + 11, "Dark", g_theme.dark_mode ? 0xFFFFFFFFU : txt_pri, g_theme.dark_mode, 13);

        /* 8 Ubuntu Accent Color swatches */
        static const uint32_t sw_cols[ACCENT_COUNT] = {
            0xFFE95420U, 0xFF77216FU, 0xFF3584E4U, 0xFF2190A4U,
            0xFF2EC27EU, 0xFFD58D00U, 0xFFE01B24U, 0xFFD56199U
        };
        for (int a = 0; a < ACCENT_COUNT; a++) {
            int ax = sx + 16 + (a % 4) * 28;
            int ay = sy + 43 + (a / 4) * 19;
            if (g_theme.accent_idx == a) {
                cv.stroke_circle(ax, ay, 7, 2, txt_pri, 220);
            }
            cv.fill_circle(ax, ay, 5, sw_cols[a]);
        }
    } else if (selected_cat == 0) {
        /* === SOUND === */
        cos_font::draw_text(cv, rx, ry + 4, g_theme.russian_ui ? "Громкость ПК-динамика" : "Output Volume", txt_pri, true);
        cv.draw_vector_panel(rx, ry + 28, rw, 58, 10, card_col, card_col, border_col, 16);

        int vol = speaker_get_volume();
        int bar_x = rx + 16;
        int bar_w = rw - 32;
        int bar_y = ry + 54;
        cv.fill_round_rect(bar_x, bar_y, bar_w, 6, 3, g_theme.hover_bg());
        int fill_w = (bar_w * vol) / 100;
        if (fill_w > 0) cv.fill_round_rect(bar_x, bar_y, fill_w, 6, 3, accent);
        cv.fill_circle(bar_x + fill_w, bar_y + 3, 8, accent);
        cv.fill_circle(bar_x + fill_w, bar_y + 3, 4, 0xFFFFFFFFU);

        char vbuf[32];
        ksnprintf(vbuf, sizeof(vbuf), "%d%% %s", vol, speaker_is_muted() ? "(Muted)" : "");
        cos_font::draw_text(cv, rx + 16, ry + 34, vbuf, txt_sec);

        /* Vector Mute & Test Chime buttons */
        cv.draw_vector_button(rx, ry + 100, 120, 34, 9, speaker_is_muted() ? accent : card_col, border_col);
        cos_font::draw_text_centered(cv, rx + 60, ry + 109, speaker_is_muted() ? "Unmute" : "Mute",
                                     speaker_is_muted() ? 0xFFFFFFFFU : txt_pri, true);

        cv.draw_vector_button(rx + 132, ry + 100, 124, 34, 9, accent, 0);
        cos_font::draw_text_centered(cv, rx + 194, ry + 109, "Test Chime", 0xFFFFFFFFU, true);
    } else if (selected_cat == 1) {
        /* === POWER === */
        cos_font::draw_text(cv, rx, ry + 4, g_theme.russian_ui ? "Управление питанием ACPI" : "Power & ACPI Actions", txt_pri, true);
        cv.draw_vector_panel(rx, ry + 30, rw, 90, 10, card_col, card_col, border_col, 16);
        cos_font::draw_text(cv, rx + 14, ry + 44, "Profile: Balanced (Hardware HLT Idle)", txt_pri);
        char up[48];
        ksnprintf(up, sizeof(up), "System Uptime: %u seconds", pit_get_seconds());
        cos_font::draw_text(cv, rx + 14, ry + 70, up, txt_sec);

        cv.draw_vector_button(rx, ry + 138, 124, 36, 9, accent, 0);
        cos_font::draw_text_centered(cv, rx + 62, ry + 148, "Reboot PC", 0xFFFFFFFFU, true);

        cv.draw_vector_button(rx + 136, ry + 138, 124, 36, 9, 0xFFE01B24U, 0);
        cos_font::draw_text_centered(cv, rx + 198, ry + 148, "Power Off", 0xFFFFFFFFU, true);
    } else if (selected_cat == 2) {
        /* === MULTITASKING === */
        cos_font::draw_text(cv, rx, ry + 4, "Workspaces", txt_pri, true);
        cv.draw_vector_panel(rx, ry + 30, rw, 94, 10, card_col, card_col, border_col, 16);
        cos_font::draw_text(cv, rx + 14, ry + 44, "Dynamic GNOME Workspaces:", txt_sec);

        for (int ws = 0; ws < 2; ws++) {
            int bx = rx + 14 + ws * 124;
            uint32_t bg = (g_theme.active_workspace == ws) ? accent : g_theme.hover_bg();
            cv.draw_vector_button(bx, ry + 72, 112, 34, 9, bg, 0);
            char wlbl[24];
            ksnprintf(wlbl, sizeof(wlbl), "Workspace %d", ws + 1);
            cos_font::draw_text_centered(cv, bx + 56, ry + 81, wlbl,
                                         (g_theme.active_workspace == ws) ? 0xFFFFFFFFU : txt_pri, true);
        }
    } else if (selected_cat == 4) {
        /* === UBUNTU DESKTOP === */
        cos_font::draw_text(cv, rx, ry + 4, "Ubuntu Desktop & Dock", txt_pri, true);
        cv.draw_vector_panel(rx, ry + 30, rw, 190, 10, card_col, card_col, border_col, 16);

        /* Smooth Vector Toggle Switches */
        cos_font::draw_text(cv, rx + 14, ry + 48, "Show Desktop Icons", txt_pri);
        cv.draw_toggle_switch(rx + rw - 58, ry + 45, g_theme.show_desktop_icons, accent, g_theme.hover_bg());

        cos_font::draw_text(cv, rx + 14, ry + 92, "Night Light Warm Filter", txt_pri);
        cv.draw_toggle_switch(rx + rw - 58, ry + 89, g_theme.night_light, accent, g_theme.hover_bg());

        /* UI Language switch (English / Русский) */
        cos_font::draw_text(cv, rx + 14, ry + 136, "Interface Language", txt_pri);
        cv.draw_vector_button(rx + 14, ry + 162, 112, 32, 8, !g_theme.russian_ui ? accent : g_theme.hover_bg(), 0);
        cos_font::draw_text_centered(cv, rx + 70, ry + 170, "English", !g_theme.russian_ui ? 0xFFFFFFFFU : txt_pri, true);

        cv.draw_vector_button(rx + 136, ry + 162, 112, 32, 8, g_theme.russian_ui ? accent : g_theme.hover_bg(), 0);
        cos_font::draw_text_centered(cv, rx + 192, ry + 170, "Русский", g_theme.russian_ui ? 0xFFFFFFFFU : txt_pri, true);
    } else if (selected_cat == 5) {
        /* === APPS === */
        cos_font::draw_text(cv, rx, ry + 4, "Native Bare-Metal C++ Apps", txt_pri, true);
        static const char* app_list[6] = {
            "GNOME Files (VFS Manager)",
            "GNOME Terminal (Shell)",
            "GNOME Text Editor",
            "System Monitor (CPU/PCI)",
            "Ubuntu App Center",
            "Amberol Music Synth"
        };
        for (int i = 0; i < 6; i++) {
            int ay = ry + 32 + i * 44;
            cv.draw_vector_panel(rx, ay, rw, 38, 9, card_col, card_col, border_col, 16);
            cos_font::draw_text_clipped(cv, rx + 12, ay + 11, rw - 76, app_list[i], txt_pri);
            cv.draw_vector_button(rx + rw - 62, ay + 6, 52, 26, 7, accent, 0);
            cos_font::draw_text_centered(cv, rx + rw - 36, ay + 11, "Open", 0xFFFFFFFFU, true, 13);
        }
    } else if (selected_cat == 8) {
        /* === MOUSE & TOUCHPAD === */
        cos_font::draw_text(cv, rx, ry + 4, "PS/2 Mouse Pointer Speed", txt_pri, true);
        cv.draw_vector_panel(rx, ry + 30, rw, 84, 10, card_col, card_col, border_col, 16);
        int cur_spd = mouse_get_speed();
        for (int s = 1; s <= 5; s++) {
            int bx = rx + 12 + (s - 1) * 48;
            uint32_t bg = (cur_spd == s) ? accent : g_theme.hover_bg();
            cv.draw_vector_button(bx, ry + 56, 40, 34, 8, bg, 0);
            char nb[8];
            ksnprintf(nb, sizeof(nb), "%dx", s);
            cos_font::draw_text_centered(cv, bx + 20, ry + 65, nb, (cur_spd == s) ? 0xFFFFFFFFU : txt_pri, true);
        }
    } else if (selected_cat == 12) {
        /* === ABOUT SYSTEM === */
        cv.draw_vector_panel(rx, ry + 4, rw, 82, 12, 0xFF561540U, 0xFF340B28U, 0xFF7A285EU, 16);
        cos_font::draw_text_centered(cv, rx + rw / 2, ry + 16, "C_OS 25.10 \"Questing Quokka\"", 0xFFFFFFFFU, true, 15);
        cos_font::draw_text_centered(cv, rx + rw / 2, ry + 39, "GNOME 49 Desktop  •  Zero Linux Kernel", 0xFFEAD4E4U, false, 13);
        cos_font::draw_text_centered(cv, rx + rw / 2, ry + 59, "Pure x86 Assembly + C11 + C++17", 0xFFF8B070U, true, 13);

        cv.draw_vector_panel(rx, ry + 98, rw, 210, 10, card_col, card_col, border_col, 16);

        const cpu_info_t* ci = cpu_get_info();
        const vbe_mode_t* vm = vbe_get_mode();
        char line[64];

        cos_font::draw_text(cv, rx + 12, ry + 110, "Processor:", txt_sec, false, false, 13);
        cos_font::draw_text_clipped(cv, rx + 12, ry + 128, rw - 24, ci->brand, txt_pri, true);

        ksnprintf(line, sizeof(line), "Memory: %u MB RAM (%u KB Heap Used)",
                  memory_get_total_kb() / 1024U, memory_get_used_bytes() / 1024U);
        cos_font::draw_text_clipped(cv, rx + 12, ry + 158, rw - 24, line, txt_pri);

        ksnprintf(line, sizeof(line), "Graphics: VBE %ux%ux%u LFB", vm->width, vm->height, vm->bpp);
        cos_font::draw_text_clipped(cv, rx + 12, ry + 184, rw - 24, line, txt_pri);

        ksnprintf(line, sizeof(line), "PCI Devices: %d  •  Arch: i686 Protected", pci_get_device_count());
        cos_font::draw_text_clipped(cv, rx + 12, ry + 210, rw - 24, line, txt_pri);

        cos_font::draw_text(cv, rx + 12, ry + 240, "Font Engine: Native C++ TrueType (.ttf)", txt_sec, false, false, 13);
        cos_font::draw_text(cv, rx + 12, ry + 262, "UI Renderer: 16x SDF + 8x Vector Paths", txt_sec, false, false, 13);
    } else {
        /* Notifications / Search / Keyboard / Color / Accessibility summary card */
        cv.draw_vector_panel(rx, ry + 8, rw, 150, 10, card_col, card_col, border_col, 16);
        cos_font::draw_text(cv, rx + 14, ry + 24, page_title, txt_pri, true);
        cos_font::draw_text(cv, rx + 14, ry + 52, "Active in C_OS GNOME Compositor:", txt_sec);
        cos_font::draw_text(cv, rx + 14, ry + 78, "• Super / Top-Left: Activities Overview", txt_pri);
        cos_font::draw_text(cv, rx + 14, ry + 100, "• Right-Click Desktop: Context Menu", txt_pri);
        cos_font::draw_text(cv, rx + 14, ry + 122, "• Top Clock: Calendar & Notifications", txt_pri);
    }

    cv.set_clip(0, 0, cv.width, cv.height);
}

void SettingsWindow::on_mouse_down(int lx, int ly, uint8_t button) {
    if (button != 1) return;
    int side_w = 176;
    int hdr_h  = 40;

    /* Minimize / Close buttons in top-right of custom headerbar */
    if (ly < hdr_h) {
        if (lx >= w - 30 && lx <= w - 6) {
            visible = false;
            return;
        }
        if (lx >= w - 56 && lx < w - 30) {
            minimized = true;
            return;
        }
        return;
    }

    /* Sidebar click */
    if (lx < side_w) {
        int item_y = hdr_h + 8;
        for (int i = 0; i < SETTINGS_CAT_COUNT; i++) {
            int row_h = 36;
            if (i == 5 || i == 8 || i == 11) item_y += 7;
            if (ly >= item_y && ly < item_y + row_h) {
                selected_cat = i;
                scroll_y = 0;
                return;
            }
            item_y += row_h + 2;
        }
        return;
    }

    /* Right pane clicks */
    int pane_x = side_w;
    int pane_w = w - side_w;
    int rx = pane_x + 14;
    int ry = hdr_h + 12 - scroll_y;
    int rw = pane_w - 28;

    if (selected_cat == 3) {
        int grid_x0 = rx + (rw - (THUMB_W * 2 + 12)) / 2;
        int grid_y0 = ry + 12;
        for (int i = 0; i < WALLPAPER_COUNT; i++) {
            int col = i % 2;
            int row = i / 2;
            int tx = grid_x0 + col * (THUMB_W + 12);
            int ty = grid_y0 + row * (THUMB_H + 12);
            if (lx >= tx && lx < tx + THUMB_W && ly >= ty && ly < ty + THUMB_H) {
                g_theme.wallpaper_idx = i;
                cos_wallpaper::set_active(i);
                return;
            }
        }
        /* Style & Accent box in row 5, col 1 */
        int sx = grid_x0 + (THUMB_W + 12);
        int sy = grid_y0 + 5 * (THUMB_H + 12);
        if (lx >= sx + 6 && lx < sx + 56 && ly >= sy + 7 && ly < sy + 31) {
            g_theme.dark_mode = false;
            return;
        }
        if (lx >= sx + 62 && lx < sx + 112 && ly >= sy + 7 && ly < sy + 31) {
            g_theme.dark_mode = true;
            return;
        }
        for (int a = 0; a < ACCENT_COUNT; a++) {
            int ax = sx + 16 + (a % 4) * 28;
            int ay = sy + 43 + (a / 4) * 19;
            if ((lx - ax) * (lx - ax) + (ly - ay) * (ly - ay) <= 81) {
                g_theme.accent_idx = a;
                return;
            }
        }
    } else if (selected_cat == 0) {
        int bar_x = rx + 16;
        int bar_w = rw - 32;
        if (lx >= bar_x - 6 && lx <= bar_x + bar_w + 6 && ly >= ry + 42 && ly <= ry + 70) {
            int v = ((lx - bar_x) * 100) / bar_w;
            speaker_set_volume(v);
            return;
        }
        if (lx >= rx && lx < rx + 120 && ly >= ry + 100 && ly < ry + 134) {
            speaker_set_muted(!speaker_is_muted());
            return;
        }
        if (lx >= rx + 132 && lx < rx + 252 && ly >= ry + 100 && ly < ry + 134) {
            speaker_beep_ms(659, 45);
            speaker_beep_ms(880, 65);
            return;
        }
    } else if (selected_cat == 1) {
        if (lx >= rx && lx < rx + 124 && ly >= ry + 138 && ly < ry + 174) {
            system_reboot();
        }
        if (lx >= rx + 136 && lx < rx + 260 && ly >= ry + 138 && ly < ry + 174) {
            system_poweroff();
        }
    } else if (selected_cat == 2) {
        for (int ws = 0; ws < 2; ws++) {
            int bx = rx + 14 + ws * 124;
            if (lx >= bx && lx < bx + 112 && ly >= ry + 72 && ly < ry + 106) {
                g_theme.active_workspace = ws;
                return;
            }
        }
    } else if (selected_cat == 4) {
        if (lx >= rx + rw - 64 && ly >= ry + 42 && ly < ry + 72) {
            g_theme.show_desktop_icons = !g_theme.show_desktop_icons;
            return;
        }
        if (lx >= rx + rw - 64 && ly >= ry + 86 && ly < ry + 116) {
            g_theme.night_light = !g_theme.night_light;
            return;
        }
        if (lx >= rx + 14 && lx < rx + 126 && ly >= ry + 162 && ly < ry + 194) {
            g_theme.russian_ui = false;
            return;
        }
        if (lx >= rx + 136 && lx < rx + 248 && ly >= ry + 162 && ly < ry + 194) {
            g_theme.russian_ui = true;
            return;
        }
    } else if (selected_cat == 5) {
        static const AppIconId ids[6] = {
            ICON_FILES, ICON_TERMINAL, ICON_EDITOR, ICON_SYSMON, ICON_APPCENTER, ICON_MUSIC
        };
        for (int i = 0; i < 6; i++) {
            int ay = ry + 32 + i * 44;
            if (lx >= rx + rw - 64 && ly >= ay && ly < ay + 38) {
                cos_desktop::open_or_focus_app(ids[i]);
                return;
            }
        }
    } else if (selected_cat == 8) {
        for (int s = 1; s <= 5; s++) {
            int bx = rx + 12 + (s - 1) * 48;
            if (lx >= bx && lx < bx + 40 && ly >= ry + 56 && ly < ry + 90) {
                mouse_set_speed(s);
                return;
            }
        }
    }
}

void SettingsWindow::on_mouse_move(int lx, int ly, uint8_t buttons) {
    if ((buttons & 1) && selected_cat == 0) {
        int rx = 176 + 14;
        int rw = w - 176 - 28;
        int ry = 40 + 12 - scroll_y;
        int bar_x = rx + 16;
        int bar_w = rw - 32;
        if (lx >= bar_x - 8 && lx <= bar_x + bar_w + 8 && ly >= ry + 38 && ly <= ry + 76) {
            speaker_set_volume(((lx - bar_x) * 100) / bar_w);
        }
    }
}

void SettingsWindow::on_scroll(int delta) {
    scroll_y = cos_math::clamp_i(scroll_y - delta * 24, 0, 120);
}
