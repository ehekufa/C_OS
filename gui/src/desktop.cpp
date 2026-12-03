#include "desktop.hpp"
#include "apps.hpp"
#include "theme.hpp"
#include "wallpaper.hpp"
#include "icons.hpp"
#include "font.hpp"
#include "math_util.hpp"
#include "vbe.h"
#include "mouse.h"
#include "keyboard.h"
#include "rtc.h"
#include "pit.h"
#include "pmm.h"
#include "vfs.h"
#include "cpu.h"
#include "speaker.h"
#include "io.h"
#include "string.h"

SystemTheme g_theme = {
    false, /* dark_mode: false = Material Design 3 Light default (#FEF7FF, matches attached HTML!) */
    0,     /* accent_idx: Material You Violet (#6750A4 / #D0BCFF) */
    1,     /* wallpaper_idx: Android 15/16 Material You Violet-Lavender Silk */
    40,    /* dock_icon_size */
    false, /* dock_autohide */
    false, /* night_light */
    true,  /* show_desktop_icons */
    true,  /* russian_ui: true (Russian Material You UI) */
    0      /* active_workspace */
};

namespace cos_desktop {

static int       scr_w = 1280;
static int       scr_h = 720;
static uint32_t* scene_buf = nullptr;
static uint32_t* frame_buf = nullptr;
static Canvas    scene_cv;
static Canvas    frame_cv;

static Window*   windows[MAX_WINDOWS];
static int       win_count = 0;

static bool      ui_dirty = true;
static bool      show_overview      = false;
static bool      show_quick_menu    = false;
static bool      show_calendar_pop  = false;
static bool      show_ctx_menu      = false;
static int       ctx_x = 0, ctx_y = 0;
static int       hovered_dock_idx   = -1;

/* Window dragging state */
static Window*   dragging_win = nullptr;
static int       drag_off_x = 0, drag_off_y = 0;

struct TaskbarEntry {
    AppIconId   icon;
    const char* label_ru;
    const char* label_en;
};

static const TaskbarEntry k_taskbar_apps[] = {
    {ICON_MATERIAL_YOU, "My App (Material You)", "My App (Material You)"},
    {ICON_BROWSER,      "Mozilla Firefox",       "Mozilla Firefox"},
    {ICON_FILES,        "Файлы",                 "Files"},
    {ICON_MUSIC,        "Музыка",                "Music"},
    {ICON_EDITOR,       "Редактор",              "Editor"},
    {ICON_APPCENTER,    "Маркет приложений",     "App Store"},
    {ICON_SETTINGS,     "Настройки",             "Settings"},
    {ICON_TERMINAL,     "Терминал",              "Terminal"},
    {ICON_SYSMON,       "Монитор системы",       "System Monitor"}
};
static const int TASKBAR_APP_COUNT = (int)(sizeof(k_taskbar_apps) / sizeof(k_taskbar_apps[0]));

/* Taskbar geometry helpers */
static int taskbar_width() {
    /* Drawer btn (52) + 9 apps * 48 + divider (16) + 3 Android nav btns * 44 + side pad (28) */
    return 52 + TASKBAR_APP_COUNT * 48 + 16 + 3 * 44 + 28;
}

static int taskbar_x() {
    return (scr_w - taskbar_width()) / 2;
}

static int taskbar_y() {
    return scr_h - 60;
}

void request_redraw() {
    ui_dirty = true;
}

int get_window_count() {
    return win_count;
}

const Window* get_window(int idx) {
    if (idx < 0 || idx >= win_count) return nullptr;
    return windows[idx];
}

static void bring_to_front(int idx) {
    if (idx < 0 || idx >= win_count || idx == win_count - 1) return;
    Window* w = windows[idx];
    for (int i = idx; i < win_count - 1; i++) {
        windows[i] = windows[i + 1];
    }
    windows[win_count - 1] = w;
}

static void add_window(Window* w) {
    if (!w) return;
    if (win_count < MAX_WINDOWS) {
        w->workspace = g_theme.active_workspace;
        windows[win_count++] = w;
        ui_dirty = true;
    }
}

static bool is_app_running(AppIconId icon) {
    if (icon == ICON_HELP) icon = ICON_BROWSER;
    for (int i = 0; i < win_count; i++) {
        if (windows[i] && windows[i]->visible && windows[i]->icon_id == icon) {
            return true;
        }
    }
    return false;
}

void open_or_focus_app(AppIconId app_id) {
    show_overview     = false;
    show_quick_menu   = false;
    show_calendar_pop = false;
    show_ctx_menu     = false;

    if (app_id == ICON_SHOW_APPS) {
        show_overview = !show_overview;
        ui_dirty = true;
        return;
    }
    if (app_id == ICON_TRASH) {
        open_files_at("/Trash");
        return;
    }
    if (app_id == ICON_DISK) {
        open_files_at("/");
        return;
    }

    AppIconId match_id = (app_id == ICON_HELP) ? ICON_BROWSER : app_id;

    for (int i = win_count - 1; i >= 0; i--) {
        if (windows[i] && windows[i]->icon_id == match_id) {
            windows[i]->visible   = true;
            windows[i]->minimized = false;
            windows[i]->workspace = g_theme.active_workspace;
            if (app_id == ICON_HELP) {
                ((BrowserWindow*)windows[i])->navigate("about:support", true);
            }
            bring_to_front(i);
            ui_dirty = true;
            return;
        }
    }

    int cascade = (win_count % 5) * 24;
    int ff_w = cos_math::min_i(900, scr_w - 320);
    int ff_h = cos_math::min_i(680, scr_h - 116);
    int ff_x = cos_math::clamp_i((scr_w - ff_w) / 2 + cascade, 290, cos_math::max_i(290, scr_w - ff_w - 16));
    Window* nw = nullptr;
    switch (app_id) {
        case ICON_MATERIAL_YOU: nw = new MaterialYouWindow(336, 38, 608, cos_math::min_i(640, scr_h - 108)); break;
        case ICON_SETTINGS:     nw = new SettingsWindow(scr_w, scr_h); break;
        case ICON_FILES:        nw = new FilesWindow(290 + cascade, 56 + cascade); break;
        case ICON_TERMINAL:     nw = new TerminalWindow(280 + cascade, 64 + cascade); break;
        case ICON_EDITOR:       nw = new TextEditorWindow(300 + cascade, 60 + cascade); break;
        case ICON_SYSMON:       nw = new SystemMonitorWindow(310 + cascade, 68 + cascade); break;
        case ICON_APPCENTER:    nw = new AppCenterWindow(296 + cascade, 58 + cascade); break;
        case ICON_BROWSER:      nw = new BrowserWindow(ff_x, 46 + cascade, 0); nw->w = ff_w; nw->h = ff_h; break;
        case ICON_HELP:         nw = new BrowserWindow(ff_x, 46 + cascade, 2); nw->w = ff_w; nw->h = ff_h; break;
        case ICON_MUSIC:        nw = new MusicWindow(340 + cascade, 92 + cascade); break;
        default: break;
    }
    if (nw) add_window(nw);
}

void open_files_at(const char* path) {
    int dir = vfs_resolve(path, 0);
    if (dir < 0) dir = 0;
    for (int i = win_count - 1; i >= 0; i--) {
        if (windows[i] && windows[i]->icon_id == ICON_FILES) {
            ((FilesWindow*)windows[i])->navigate_to(dir);
            windows[i]->visible   = true;
            windows[i]->minimized = false;
            windows[i]->workspace = g_theme.active_workspace;
            bring_to_front(i);
            ui_dirty = true;
            return;
        }
    }
    add_window(new FilesWindow(290, 62, dir));
}

void open_editor_with_node(int node_idx) {
    for (int i = win_count - 1; i >= 0; i--) {
        if (windows[i] && windows[i]->icon_id == ICON_EDITOR) {
            ((TextEditorWindow*)windows[i])->load_node(node_idx);
            windows[i]->visible   = true;
            windows[i]->minimized = false;
            windows[i]->workspace = g_theme.active_workspace;
            bring_to_front(i);
            ui_dirty = true;
            return;
        }
    }
    add_window(new TextEditorWindow(300, 66, node_idx));
}

void open_settings_page(int category_idx) {
    open_or_focus_app(ICON_SETTINGS);
    for (int i = win_count - 1; i >= 0; i--) {
        if (windows[i] && windows[i]->icon_id == ICON_SETTINGS) {
            ((SettingsWindow*)windows[i])->selected_cat = category_idx;
            ui_dirty = true;
            break;
        }
    }
}

/* ======================== ANDROID DESKTOP WIDGETS & SHELL ======================== */

static void draw_desktop_widgets(Canvas& cv) {
    /* 1. Android 16 Material You "At a Glance" + Clock Card on Left Home Screen */
    int wx = 26, wy = 48, ww = 258, wh = 144;
    cv.draw_shadow(wx, wy, ww, wh, 26, 10, 75);
    cv.draw_vector_panel(wx, wy, ww, wh, 26,
                         g_theme.md_surface_container(),
                         g_theme.md_surface_container_high(),
                         g_theme.md_outline_variant(), 16, 236);

    rtc_time_t rt;
    rtc_read(&rt);
    char clk[16];
    ksnprintf(clk, sizeof(clk), "%02u:%02u", rt.hour, rt.minute);
    cos_font::draw_text(cv, wx + 22, wy + 16, clk, g_theme.md_primary(), true, false, 36);

    static const char* months_ru[12] = {
        "янв","фев","мар","апр","мая","июн","июл","авг","сен","окт","ноя","дек"
    };
    static const char* months_en[12] = {
        "Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"
    };
    int mi = (rt.month >= 1 && rt.month <= 12) ? (rt.month - 1) : 11;
    char dline[48];
    if (g_theme.russian_ui) {
        ksnprintf(dline, sizeof(dline), "%u %s %04u · Android Desktop", rt.day, months_ru[mi], rt.year);
    } else {
        ksnprintf(dline, sizeof(dline), "%s %u, %04u · Android Desktop", months_en[mi], rt.day, rt.year);
    }
    cos_font::draw_text(cv, wx + 22, wy + 66, dline, g_theme.md_on_surface_variant(), false, false, 13);

    /* Material You Tonal Chip inside Clock Widget */
    cv.draw_vector_panel(wx + 20, wy + 96, ww - 40, 30, 15,
                         g_theme.md_primary_container(), g_theme.md_primary_container(), 0, 0);
    cos_font::draw_text_centered(cv, wx + ww / 2, wy + 104,
                                 "Material You · Bare-Metal x86",
                                 g_theme.md_on_primary_container(), true, 12);

    if (!g_theme.show_desktop_icons) return;

    /* 2. 2x2 Android Home Adaptive App Shortcuts + Folders */
    struct HomeShortcut {
        AppIconId   icon;
        const char* ru;
        const char* en;
    };
    static const HomeShortcut sc[4] = {
        {ICON_MATERIAL_YOU, "My App",    "My App"},
        {ICON_BROWSER,      "Firefox",   "Firefox"},
        {ICON_FILES,        "Файлы",     "Files"},
        {ICON_SETTINGS,     "Настройки", "Settings"}
    };

    for (int i = 0; i < 4; i++) {
        int col = i % 2;
        int row = i / 2;
        int sx = 46 + col * 116;
        int sy = 214 + row * 92;

        cv.fill_circle_f16((sx + 26) * 16, (sy + 26) * 16, 27 * 16, g_theme.md_surface_container(), 165);
        cos_icons::draw_app_icon(cv, sx + 4, sy + 4, 44, sc[i].icon);
        cos_font::draw_text_centered(cv, sx + 26, sy + 56,
                                     g_theme.russian_ui ? sc[i].ru : sc[i].en,
                                     0xFFF8F4FFU, true, 12);
    }

    /* User Home & Pingvinus Folders */
    int fy = 406;
    cos_icons::draw_folder_icon(cv, 48, fy, 48, 42, true);
    cos_font::draw_text_centered(cv, 72, fy + 46, g_theme.russian_ui ? "Домашняя" : "Home", 0xFFF8F4FFU, false, 12);

    cos_icons::draw_folder_icon(cv, 164, fy, 48, 42, false);
    cos_font::draw_text_centered(cv, 188, fy + 46, "Pingvinus", 0xFFF8F4FFU, false, 12);
}

static void draw_window_frame(Canvas& cv, Window* win, bool focused) {
    int wx = win->x;
    int wy = win->y;
    int ww = win->w;
    int wh = win->h;
    int rad = 22; /* Material Design 3 extra-rounded window corners */

    cv.draw_shadow(wx, wy, ww, wh, rad, focused ? 14 : 9, focused ? 95 : 58);

    if (win->custom_header) {
        win->draw_content(cv, wx, wy, ww, wh, focused);
        cv.stroke_round_rect(wx, wy, ww, wh, rad, g_theme.border_col(), 220);
        return;
    }

    int hdr_h = 44;
    cv.set_clip(wx, wy, ww, hdr_h);
    cv.fill_round_rect(wx, wy, ww, hdr_h + 24, rad, g_theme.header_bg());

    cv.set_clip(wx, wy + hdr_h, ww, wh - hdr_h);
    cv.fill_round_rect(wx, wy + hdr_h - 24, ww, wh - hdr_h + 24, rad, g_theme.win_bg());

    cv.reset_clip();
    cv.fill_rect(wx + 1, wy + hdr_h, ww - 2, 1, g_theme.border_col());

    /* App icon badge + Material title on left/center */
    cos_icons::draw_app_icon(cv, wx + 12, wy + 8, 28, win->icon_id);
    cos_font::draw_text(cv, wx + 48, wy + 13, win->title, g_theme.text_primary(), true, false, 15);

    /* Smooth Vector Circular Material Window Controls */
    uint32_t tcol = g_theme.md_on_surface_variant();
    uint32_t bcol = g_theme.md_surface_container_highest();
    cos_icons::draw_window_button(cv, wx + ww - 80, wy + 22, WINBTN_MINIMIZE, bcol, tcol);
    cos_icons::draw_window_button(cv, wx + ww - 50, wy + 22, WINBTN_MAXIMIZE, bcol, tcol);
    cos_icons::draw_window_button(cv, wx + ww - 20, wy + 22, WINBTN_CLOSE,    bcol, tcol);

    cv.set_clip(wx + 2, wy + hdr_h + 1, ww - 4, wh - hdr_h - 4);
    win->draw_content(cv, wx + 1, wy + hdr_h + 1, ww - 2, wh - hdr_h - 2, focused);
    cv.reset_clip();

    cv.stroke_round_rect(wx, wy, ww, wh, rad, g_theme.border_col(), 220);
}

static void draw_android_taskbar(Canvas& cv) {
    int tbw = taskbar_width();
    int tbx = taskbar_x();
    int tby = taskbar_y();
    int tbh = 52;

    /* Floating Material Design 3 Capsule Taskbar */
    cv.draw_shadow(tbx, tby, tbw, tbh, 26, 10, 90);
    cv.draw_vector_panel(tbx, tby, tbw, tbh, 26,
                         g_theme.md_surface_container(),
                         g_theme.md_surface_container_high(),
                         g_theme.md_outline_variant(), 16, 245);

    Window* top_win = nullptr;
    for (int i = win_count - 1; i >= 0; i--) {
        if (windows[i] && windows[i]->visible && !windows[i]->minimized &&
            windows[i]->workspace == g_theme.active_workspace) {
            top_win = windows[i];
            break;
        }
    }

    /* [1] Left Circular All-Apps Drawer Button (3x3 Material dots) */
    int dr_cx = tbx + 30;
    int dr_cy = tby + tbh / 2;
    cv.fill_circle(dr_cx, dr_cy, 19, show_overview ? g_theme.md_primary() : g_theme.md_primary_container());
    uint32_t dot_c = show_overview ? g_theme.md_on_primary() : g_theme.md_on_primary_container();
    for (int r = -1; r <= 1; r++) {
        for (int c = -1; c <= 1; c++) {
            cv.fill_circle(dr_cx + c * 5, dr_cy + r * 5, 1, dot_c);
        }
    }

    /* [2] Pinned Android Adaptive App Icons */
    int ax0 = tbx + 62;
    for (int i = 0; i < TASKBAR_APP_COUNT; i++) {
        int ix = ax0 + i * 48;
        int iy = tby + 6;
        AppIconId ic = k_taskbar_apps[i].icon;
        bool focused_this = top_win && (top_win->icon_id == ic);
        bool running_this = is_app_running(ic);

        if (focused_this || hovered_dock_idx == i) {
            cv.draw_vector_panel(ix - 2, iy - 1, 44, 42, 14,
                                 focused_this ? g_theme.md_secondary_container() : g_theme.md_surface_container_highest(),
                                 focused_this ? g_theme.md_secondary_container() : g_theme.md_surface_container_highest(),
                                 0, 0);
        }

        cos_icons::draw_app_icon(cv, ix + 1, iy + 1, 38, ic);

        if (running_this) {
            int pill_w = focused_this ? 14 : 6;
            cv.fill_round_rect(ix + 20 - pill_w / 2, tby + tbh - 6, pill_w, 3, 1, g_theme.md_primary());
        }
    }

    /* [3] Divider + Classic Android Navigation Trio (◁ Back, ○ Home, ▢ Recents) */
    int div_x = ax0 + TASKBAR_APP_COUNT * 48 + 6;
    cv.fill_rect(div_x, tby + 12, 1, tbh - 24, g_theme.md_outline_variant());

    int nav_x0 = div_x + 12;
    for (int n = 0; n < 3; n++) {
        int ncx = nav_x0 + n * 44 + 20;
        int ncy = tby + tbh / 2;
        if (hovered_dock_idx == 100 + n) {
            cv.fill_circle(ncx, ncy, 17, g_theme.md_surface_container_highest());
        }
        cos_icons::draw_android_nav_glyph(cv, ncx, ncy, n, g_theme.md_on_surface_variant());
    }

    /* Floating Material Tooltip above hovered Taskbar icon */
    if (hovered_dock_idx >= 0 && hovered_dock_idx < TASKBAR_APP_COUNT) {
        const char* lbl = g_theme.russian_ui ? k_taskbar_apps[hovered_dock_idx].label_ru
                                             : k_taskbar_apps[hovered_dock_idx].label_en;
        int tw = cos_font::text_width(lbl, false, 12) + 22;
        int icx = ax0 + hovered_dock_idx * 48 + 20;
        int tx = cos_math::clamp_i(icx - tw / 2, 12, scr_w - tw - 12);
        int ty = tby - 34;
        cv.draw_vector_panel(tx, ty, tw, 26, 8, 0xFF313033U, 0xFF313033U, 0, 0);
        cos_font::draw_text_centered(cv, tx + tw / 2, ty + 6, lbl, 0xFFF4EFF4U, false, 12);
    }
}

static void draw_topbar(Canvas& cv) {
    /* Translucent Android Status Bar */
    cv.fill_rect_alpha(0, 0, scr_w, TOPBAR_H, 0xFF141218U, 196);

    rtc_time_t rt;
    rtc_read(&rt);
    char clk[16];
    ksnprintf(clk, sizeof(clk), "%02u:%02u", rt.hour, rt.minute);

    /* Top-Left: Time + Android notification dots */
    cos_font::draw_text(cv, 16, 7, clk, 0xFFF4EFF4U, true, false, 13);
    cv.fill_circle(66, TOPBAR_H / 2, 4, 0xFFD0BCFFU);
    cos_font::draw_text(cv, 76, 7, "C_OS · Material You", 0xFFCAC4D0U, false, false, 12);

    /* Center: Notification & Date Pill */
    static const char* m_ru[12] = {"янв","фев","мар","апр","мая","июн","июл","авг","сен","окт","ноя","дек"};
    int mi = (rt.month >= 1 && rt.month <= 12) ? (rt.month - 1) : 11;
    char center_lbl[40];
    ksnprintf(center_lbl, sizeof(center_lbl), "%u %s  •  Уведомления", rt.day, m_ru[mi]);
    if (show_calendar_pop) {
        int cw = cos_font::text_width(center_lbl, false, 12) + 24;
        cv.fill_round_rect(scr_w / 2 - cw / 2, 4, cw, 22, 11, 0xFF4F378BU);
    }
    cos_font::draw_text_centered(cv, scr_w / 2, 7, center_lbl, 0xFFF4EFF4U, true, 12);

    /* Top-Right: Android Status Cluster (Wi-Fi, Signal, Sound, 98% Battery) */
    if (show_quick_menu) {
        cv.fill_round_rect(scr_w - 156, 4, 148, 22, 11, 0xFF4F378BU);
    }
    cos_icons::draw_topbar_icons(cv, scr_w - 38, TOPBAR_H / 2, speaker_is_muted(), 0xFFF4EFF4U);
    cos_font::draw_text(cv, scr_w - 42, 7, "98%", 0xFFF4EFF4U, true, false, 12);
}

static void draw_quick_settings_popover(Canvas& cv) {
    /* Android 15/16 Material You Quick Settings Shade */
    int pw = 324, ph = 258;
    int px = scr_w - pw - 12;
    int py = TOPBAR_H + 8;

    uint32_t surf_high = g_theme.md_surface_container_high();
    uint32_t surf_max  = g_theme.md_surface_container_highest();
    uint32_t on_surf   = g_theme.md_on_surface();
    uint32_t on_var    = g_theme.md_on_surface_variant();
    uint32_t primary   = g_theme.md_primary();
    uint32_t on_prim   = g_theme.md_on_primary();
    uint32_t sec_cont  = g_theme.md_secondary_container();
    uint32_t on_scont  = g_theme.md_on_secondary_container();

    cv.draw_shadow(px, py, pw, ph, 26, 14, 105);
    cv.draw_vector_panel(px, py, pw, ph, 26, surf_high, surf_high, g_theme.md_outline_variant(), 16);

    /* Top Header: Quick Settings + Reboot / Power Off Pills */
    cos_font::draw_text(cv, px + 18, py + 16, "Быстрые настройки", on_surf, true, false, 15);
    cv.draw_vector_panel(px + pw - 144, py + 12, 68, 26, 13, sec_cont, sec_cont, 0, 0);
    cos_font::draw_text_centered(cv, px + pw - 110, py + 17, "Рестарт", on_scont, true, 12);

    cv.draw_vector_panel(px + pw - 70, py + 12, 54, 26, 13, g_theme.md_error(), g_theme.md_error(), 0, 0);
    cos_font::draw_text_centered(cv, px + pw - 43, py + 17, "Выкл", 0xFFFFFFFFU, true, 12);

    /* Thick Android Material 3 Volume Pill Slider */
    cos_font::draw_text(cv, px + 18, py + 54, "Звук", on_var, false, false, 13);
    int bx = px + 66, bw = pw - 86, by = py + 50;
    cv.fill_round_rect(bx, by, bw, 20, 10, surf_max);
    int fw = cos_math::max_i(20, (bw * speaker_get_volume()) / 100);
    cv.fill_round_rect(bx, by, fw, 20, 10, primary);

    /* 2x2 Rounded-22 Android Quick Tiles */
    int tw = (pw - 42) / 2;
    /* [0] Internet */
    cv.draw_vector_panel(px + 16, py + 86, tw, 52, 22, primary, primary, 0, 0);
    cos_font::draw_text_centered(cv, px + 16 + tw / 2, py + 104, "Интернет · PCI", on_prim, true, 13);

    /* [1] Dark Theme */
    bool dm = g_theme.dark_mode;
    cv.draw_vector_panel(px + 26 + tw, py + 86, tw, 52, 22, dm ? primary : surf_max, dm ? primary : surf_max, 0, 0);
    cos_font::draw_text_centered(cv, px + 26 + tw + tw / 2, py + 104, "Тёмная тема", dm ? on_prim : on_surf, true, 13);

    /* [2] Night Light */
    bool nl = g_theme.night_light;
    cv.draw_vector_panel(px + 16, py + 148, tw, 52, 22, nl ? primary : surf_max, nl ? primary : surf_max, 0, 0);
    cos_font::draw_text_centered(cv, px + 16 + tw / 2, py + 166, "Ночной свет", nl ? on_prim : on_surf, true, 13);

    /* [3] All Settings */
    cv.draw_vector_panel(px + 26 + tw, py + 148, tw, 52, 22, sec_cont, sec_cont, 0, 0);
    cos_font::draw_text_centered(cv, px + 26 + tw + tw / 2, py + 166, "Все настройки", on_scont, true, 13);

    char stat[64];
    ksnprintf(stat, sizeof(stat), "Android UI · C_OS Bare-Metal · Аптайм %u сек", pit_get_seconds());
    cos_font::draw_text_centered(cv, px + pw / 2, py + ph - 32, stat, on_var, false, 12);
}

static void draw_calendar_popover(Canvas& cv) {
    int pw = 344, ph = 236;
    int px = scr_w / 2 - pw / 2;
    int py = TOPBAR_H + 8;

    uint32_t surf_high = g_theme.md_surface_container_high();
    uint32_t on_surf   = g_theme.md_on_surface();
    uint32_t on_var    = g_theme.md_on_surface_variant();

    cv.draw_shadow(px, py, pw, ph, 26, 14, 105);
    cv.draw_vector_panel(px, py, pw, ph, 26, surf_high, surf_high, g_theme.md_outline_variant(), 16);

    rtc_time_t rt;
    rtc_read(&rt);
    char hdr[56];
    ksnprintf(hdr, sizeof(hdr), "Календарь Android · %04u-%02u-%02u", rt.year, rt.month, rt.day);
    cos_font::draw_text(cv, px + 20, py + 16, hdr, on_surf, true, false, 14);

    static const char* dnames[7] = {"Пн","Вт","Ср","Чт","Пт","Сб","Вс"};
    for (int c = 0; c < 7; c++) {
        cos_font::draw_text_centered(cv, px + 34 + c * 46, py + 46, dnames[c], on_var, true, 12);
    }
    for (int d = 1; d <= 31; d++) {
        int idx = d - 1;
        int gx = px + 34 + (idx % 7) * 46;
        int gy = py + 72 + (idx / 7) * 28;
        bool today = (d == rt.day);
        if (today) {
            cv.fill_circle(gx, gy + 7, 12, g_theme.md_primary());
        }
        char db[4];
        ksnprintf(db, sizeof(db), "%d", d);
        cos_font::draw_text_centered(cv, gx, gy, db, today ? g_theme.md_on_primary() : on_surf, today, 13);
    }
}

static void draw_context_menu(Canvas& cv) {
    int mw = 224, mh = 176;
    int mx = cos_math::min_i(ctx_x, scr_w - mw - 8);
    int my = cos_math::min_i(ctx_y, scr_h - mh - 8);

    cv.draw_shadow(mx, my, mw, mh, 16, 10, 95);
    cv.draw_vector_panel(mx, my, mw, mh, 16,
                         g_theme.md_surface_container_high(),
                         g_theme.md_surface_container_high(),
                         g_theme.md_outline_variant(), 16);

    static const char* items[5] = {
        "Открыть My App (Material 3)",
        "Сменить обои Material You",
        "Переключить Тёмную тему",
        "Открыть Терминал",
        "Параметры системы"
    };
    for (int i = 0; i < 5; i++) {
        cos_font::draw_text(cv, mx + 16, my + 13 + i * 32, items[i], g_theme.text_primary(), false, false, 13);
    }
}

static void draw_app_drawer_overview(Canvas& cv) {
    /* Android Material You Full-Screen Translucent App Drawer */
    cv.fill_rect_alpha(0, TOPBAR_H, scr_w, scr_h - TOPBAR_H, 0xFF141218U, 218);

    int card_w = 720, card_h = 460;
    int cx = (scr_w - card_w) / 2;
    int cy = TOPBAR_H + 36;

    cv.draw_shadow(cx, cy, card_w, card_h, 28, 16, 110);
    cv.draw_vector_panel(cx, cy, card_w, card_h, 28,
                         g_theme.md_surface_container(),
                         g_theme.md_surface_container_high(),
                         g_theme.md_outline_variant(), 16, 248);

    /* Material Search Bar at top of App Drawer */
    cv.draw_vector_panel(cx + 36, cy + 24, card_w - 72, 44, 22,
                         g_theme.md_surface_container_highest(),
                         g_theme.md_surface_container_highest(), 0, 0);
    cos_font::draw_text_centered(cv, scr_w / 2, cy + 38,
                                 "Все приложения Android · Material Design 3",
                                 g_theme.md_on_surface_variant(), true, 14);

    /* Workspace Switcher Chips */
    for (int ws = 0; ws < 2; ws++) {
        int wx = scr_w / 2 - 144 + ws * 152;
        int wy = cy + 84;
        bool act = (g_theme.active_workspace == ws);
        cv.draw_vector_panel(wx, wy, 140, 32, 16,
                             act ? g_theme.md_primary() : g_theme.md_secondary_container(),
                             act ? g_theme.md_primary() : g_theme.md_secondary_container(), 0, 0);
        char wb[32];
        ksnprintf(wb, sizeof(wb), "Рабочий стол %d", ws + 1);
        cos_font::draw_text_centered(cv, wx + 70, wy + 9, wb,
                                     act ? g_theme.md_on_primary() : g_theme.md_on_secondary_container(),
                                     true, 13);
    }

    /* 5x2 App Grid */
    int cols = 5;
    int gx0  = cx + (card_w - cols * 124) / 2;
    int gy0  = cy + 140;

    for (int i = 0; i < TASKBAR_APP_COUNT; i++) {
        int col = i % cols;
        int row = i / cols;
        int ix = gx0 + col * 124;
        int iy = gy0 + row * 132;

        cv.fill_circle(ix + 56, iy + 36, 32, g_theme.md_secondary_container(), 160);
        cos_icons::draw_app_icon(cv, ix + 32, iy + 12, 48, k_taskbar_apps[i].icon);
        cos_font::draw_text_centered(cv, ix + 56, iy + 78,
                                     g_theme.russian_ui ? k_taskbar_apps[i].label_ru : k_taskbar_apps[i].label_en,
                                     g_theme.md_on_surface(), true, 12);
    }
}

static void composite_scene() {
    const uint32_t* wp = cos_wallpaper::get_desktop_buffer();
    if (wp) {
        asm_memcpy32(scene_buf, wp, (uint32_t)(scr_w * scr_h));
    } else {
        scene_cv.clear(0xFF381E72U);
    }

    draw_desktop_widgets(scene_cv);

    int top_idx = -1;
    for (int i = win_count - 1; i >= 0; i--) {
        if (windows[i] && windows[i]->visible && !windows[i]->minimized &&
            windows[i]->workspace == g_theme.active_workspace) {
            top_idx = i;
            break;
        }
    }

    for (int i = 0; i < win_count; i++) {
        Window* w = windows[i];
        if (w && w->visible && !w->minimized && w->workspace == g_theme.active_workspace) {
            draw_window_frame(scene_cv, w, i == top_idx);
        }
    }

    if (show_overview) {
        draw_app_drawer_overview(scene_cv);
    }

    draw_android_taskbar(scene_cv);
    draw_topbar(scene_cv);

    if (show_quick_menu)   draw_quick_settings_popover(scene_cv);
    if (show_calendar_pop) draw_calendar_popover(scene_cv);
    if (show_ctx_menu)     draw_context_menu(scene_cv);

    if (g_theme.night_light) {
        scene_cv.fill_rect_alpha(0, 0, scr_w, scr_h, 0xFFFF8820U, 26);
    }
}

/* ======================== ANDROID NAVIGATION ACTIONS ======================== */

static void trigger_android_back() {
    if (show_quick_menu || show_calendar_pop || show_ctx_menu || show_overview) {
        show_quick_menu = show_calendar_pop = show_ctx_menu = show_overview = false;
        ui_dirty = true;
        return;
    }
    for (int i = win_count - 1; i >= 0; i--) {
        Window* w = windows[i];
        if (w && w->visible && !w->minimized && w->workspace == g_theme.active_workspace) {
            if (w->icon_id == ICON_MATERIAL_YOU) {
                MaterialYouWindow* mw = (MaterialYouWindow*)w;
                if (mw->dialog_visible) {
                    mw->dialog_visible = false;
                    ui_dirty = true;
                    return;
                }
            }
            w->minimized = true;
            ui_dirty = true;
            return;
        }
    }
}

static void trigger_android_home() {
    show_quick_menu = show_calendar_pop = show_ctx_menu = show_overview = false;
    bool any_open = false;
    for (int i = 0; i < win_count; i++) {
        if (windows[i] && windows[i]->visible && !windows[i]->minimized &&
            windows[i]->workspace == g_theme.active_workspace) {
            windows[i]->minimized = true;
            any_open = true;
        }
    }
    if (!any_open) {
        open_or_focus_app(ICON_MATERIAL_YOU);
    }
    ui_dirty = true;
}

/* ======================== INPUT DISPATCH ======================== */

static void handle_mouse_down(int mx, int my, uint8_t btn) {
    /* 1. Top Android Status Bar */
    if (my < TOPBAR_H && btn == 1) {
        show_ctx_menu = false;
        if (mx >= scr_w / 2 - 110 && mx <= scr_w / 2 + 110) {
            show_calendar_pop = !show_calendar_pop;
            show_quick_menu = false;
            ui_dirty = true;
            return;
        }
        if (mx >= scr_w - 164) {
            show_quick_menu = !show_quick_menu;
            show_calendar_pop = false;
            ui_dirty = true;
            return;
        }
        return;
    }

    /* 2. Quick Settings Shade clicks */
    if (show_quick_menu && btn == 1) {
        int pw = 324, ph = 258;
        int px = scr_w - pw - 12, py = TOPBAR_H + 8;
        if (mx >= px && mx < px + pw && my >= py && my < py + ph) {
            if (mx >= px + pw - 144 && mx < px + pw - 76 && my >= py + 12 && my < py + 38) {
                system_reboot();
            }
            if (mx >= px + pw - 70 && mx < px + pw - 16 && my >= py + 12 && my < py + 38) {
                system_poweroff();
            }
            int bx = px + 66, bw = pw - 86;
            if (mx >= bx && mx <= bx + bw && my >= py + 46 && my <= py + 74) {
                speaker_set_volume(((mx - bx) * 100) / bw);
                ui_dirty = true;
                return;
            }
            int tw = (pw - 42) / 2;
            if (mx >= px + 26 + tw && my >= py + 86 && my < py + 138) {
                g_theme.dark_mode = !g_theme.dark_mode;
            } else if (mx >= px + 16 && mx < px + 16 + tw && my >= py + 148 && my < py + 200) {
                g_theme.night_light = !g_theme.night_light;
            } else if (mx >= px + 26 + tw && my >= py + 148 && my < py + 200) {
                show_quick_menu = false;
                open_or_focus_app(ICON_SETTINGS);
                return;
            }
            ui_dirty = true;
            return;
        }
        show_quick_menu = false;
        ui_dirty = true;
    }

    if (show_calendar_pop) {
        show_calendar_pop = false;
        ui_dirty = true;
        return;
    }

    /* 3. Desktop Context Menu */
    if (show_ctx_menu) {
        int mw = 224, mh = 176;
        int cx = cos_math::min_i(ctx_x, scr_w - mw - 8);
        int cy = cos_math::min_i(ctx_y, scr_h - mh - 8);
        show_ctx_menu = false;
        ui_dirty = true;
        if (btn == 1 && mx >= cx && mx < cx + mw && my >= cy && my < cy + mh) {
            int row = (my - cy - 8) / 32;
            if (row == 0) open_or_focus_app(ICON_MATERIAL_YOU);
            else if (row == 1) {
                int next = (cos_wallpaper::get_active() + 1) % WALLPAPER_COUNT;
                cos_wallpaper::set_active(next);
                g_theme.wallpaper_idx = next;
            } else if (row == 2) {
                g_theme.dark_mode = !g_theme.dark_mode;
            } else if (row == 3) {
                open_or_focus_app(ICON_TERMINAL);
            } else if (row == 4) {
                open_settings_page(3);
            }
            return;
        }
    }

    /* 4. Bottom Floating Android Taskbar & Navigation Trio */
    int tbw = taskbar_width();
    int tbx = taskbar_x();
    int tby = taskbar_y();
    if (btn == 1 && mx >= tbx && mx <= tbx + tbw && my >= tby && my <= tby + 54) {
        /* All Apps Drawer button */
        if (mx < tbx + 56) {
            show_overview = !show_overview;
            ui_dirty = true;
            return;
        }
        /* Pinned Apps */
        int ax0 = tbx + 62;
        if (mx >= ax0 && mx < ax0 + TASKBAR_APP_COUNT * 48) {
            int idx = (mx - ax0) / 48;
            if (idx >= 0 && idx < TASKBAR_APP_COUNT) {
                open_or_focus_app(k_taskbar_apps[idx].icon);
                return;
            }
        }
        /* Android Back / Home / Recents buttons */
        int nav_x0 = ax0 + TASKBAR_APP_COUNT * 48 + 18;
        if (mx >= nav_x0) {
            int n = (mx - nav_x0) / 44;
            if (n == 0) trigger_android_back();
            else if (n == 1) trigger_android_home();
            else if (n == 2) { show_overview = !show_overview; ui_dirty = true; }
            return;
        }
    }

    /* 5. Android App Drawer Overview */
    if (show_overview && btn == 1) {
        int card_w = 720;
        int cx = (scr_w - card_w) / 2;
        int cy = TOPBAR_H + 36;
        for (int ws = 0; ws < 2; ws++) {
            int wx = scr_w / 2 - 144 + ws * 152;
            int wy = cy + 84;
            if (mx >= wx && mx < wx + 140 && my >= wy && my < wy + 32) {
                g_theme.active_workspace = ws;
                show_overview = false;
                ui_dirty = true;
                return;
            }
        }
        int cols = 5;
        int gx0  = cx + (card_w - cols * 124) / 2;
        int gy0  = cy + 140;
        for (int i = 0; i < TASKBAR_APP_COUNT; i++) {
            int ix = gx0 + (i % cols) * 124;
            int iy = gy0 + (i / cols) * 132;
            if (mx >= ix && mx < ix + 112 && my >= iy && my < iy + 104) {
                open_or_focus_app(k_taskbar_apps[i].icon);
                return;
            }
        }
        show_overview = false;
        ui_dirty = true;
        return;
    }

    /* 6. Window hit-testing (top-most first) */
    for (int i = win_count - 1; i >= 0; i--) {
        Window* w = windows[i];
        if (!w || !w->visible || w->minimized || w->workspace != g_theme.active_workspace) continue;
        if (mx >= w->x && mx < w->x + w->w && my >= w->y && my < w->y + w->h) {
            bring_to_front(i);
            w = windows[win_count - 1];
            ui_dirty = true;

            int lx = mx - w->x;
            int ly = my - w->y;

            if (w->icon_id == ICON_MATERIAL_YOU) {
                /* MaterialYouWindow custom 54px Top App Bar: buttons + window controls + drag */
                if (ly < 54 && btn == 1) {
                    if (lx >= w->w - 38) { w->visible = false; return; }
                    if (lx >= w->w - 68 && lx < w->w - 38) { w->minimized = true; return; }
                    /* Menu (lx<=46) or Theme/More (w-154..w-78) handled by app */
                    if (lx <= 46 || (lx >= w->w - 154 && lx < w->w - 74)) {
                        w->on_mouse_down(lx, ly, btn);
                        return;
                    }
                    if (!w->maximized) {
                        dragging_win = w;
                        drag_off_x = lx;
                        drag_off_y = ly;
                    }
                    return;
                }
                w->on_mouse_down(lx, ly, btn);
                return;
            }

            if (w->icon_id == ICON_BROWSER) {
                /* Firefox Proton 42px Tab Strip: tabs/'+' on left, drag in middle, window controls on right */
                if (ly < 42 && btn == 1) {
                    if (lx >= w->w - 35) { w->visible = false; return; }
                    if (lx >= w->w - 65 && lx < w->w - 35) {
                        w->toggle_maximize(8, TOPBAR_H + 4, scr_w - 16, scr_h - TOPBAR_H - TASKBAR_H - 4);
                        return;
                    }
                    if (lx >= w->w - 95 && lx < w->w - 65) { w->minimized = true; return; }
                    if (lx < ((BrowserWindow*)w)->tabs_end_x()) {
                        w->on_mouse_down(lx, ly, btn);
                        return;
                    }
                    if (!w->maximized) {
                        dragging_win = w;
                        drag_off_x = lx;
                        drag_off_y = ly;
                    }
                    return;
                }
                w->on_mouse_down(lx, ly, btn);
                return;
            }

            int hdr_h = w->custom_header ? 40 : 44;
            if (ly < hdr_h && btn == 1) {
                if (!w->custom_header) {
                    if (lx >= w->w - 35) { w->visible = false; return; }
                    if (lx >= w->w - 65 && lx < w->w - 35) {
                        w->toggle_maximize(8, TOPBAR_H + 4, scr_w - 16, scr_h - TOPBAR_H - TASKBAR_H - 4);
                        return;
                    }
                    if (lx >= w->w - 95 && lx < w->w - 65) {
                        w->minimized = true;
                        return;
                    }
                } else if (lx >= w->w - 60) {
                    w->on_mouse_down(lx, ly, btn);
                    return;
                }
                if (!w->maximized) {
                    dragging_win = w;
                    drag_off_x = lx;
                    drag_off_y = ly;
                }
                return;
            }

            if (w->custom_header) {
                w->on_mouse_down(lx, ly, btn);
            } else {
                w->on_mouse_down(lx - 1, ly - 45, btn);
            }
            return;
        }
    }

    /* 7. Desktop Right-Click & Android Home Shortcuts */
    if (btn == 2) {
        ctx_x = mx;
        ctx_y = my;
        show_ctx_menu = true;
        ui_dirty = true;
        return;
    }

    if (btn == 1 && g_theme.show_desktop_icons) {
        static const AppIconId sc_ids[4] = {
            ICON_MATERIAL_YOU, ICON_BROWSER, ICON_FILES, ICON_SETTINGS
        };
        for (int i = 0; i < 4; i++) {
            int sx = 46 + (i % 2) * 116;
            int sy = 214 + (i / 2) * 92;
            if (mx >= sx && mx <= sx + 56 && my >= sy && my <= sy + 72) {
                open_or_focus_app(sc_ids[i]);
                return;
            }
        }
        int fy = 406;
        if (mx >= 44 && mx <= 104 && my >= fy && my <= fy + 64) {
            open_files_at("/home/user");
            return;
        }
        if (mx >= 160 && mx <= 220 && my >= fy && my <= fy + 64) {
            open_files_at("/home/user/Pingvinus");
            return;
        }
    }
}

/* ======================== MAIN DESKTOP INIT & EVENT LOOP ======================== */

void init(int screen_w, int screen_h) {
    scr_w = screen_w;
    scr_h = screen_h;

    scene_buf = (uint32_t*)kmalloc((size_t)(scr_w * scr_h) * sizeof(uint32_t));
    frame_buf = (uint32_t*)kmalloc((size_t)(scr_w * scr_h) * sizeof(uint32_t));
    scene_cv.init(scene_buf, scr_w, scr_h);
    frame_cv.init(frame_buf, scr_w, scr_h);

    cos_font::init();
    cos_wallpaper::init(scr_w, scr_h);

    /* Launch flagship Android Material Design 3 ("My App") + Built-in Mozilla Firefox! */
    win_count = 0;
    if (scr_w >= 1600) {
        int win_h = cos_math::min_i(860, scr_h - 130);
        add_window(new MaterialYouWindow(312, 48, 608, win_h));
        BrowserWindow* ff = new BrowserWindow(944, 48, 0);
        ff->w = scr_w - 972;
        ff->h = win_h;
        add_window(ff);
    } else {
        add_window(new MaterialYouWindow(320, 38, 608, cos_math::min_i(606, scr_h - 108)));
    }
    ui_dirty = true;
}

void run_loop() {
    int prev_mx = scr_w / 2;
    int prev_my = scr_h / 2;
    uint8_t prev_btn = 0;

    rtc_time_t last_rtc;
    rtc_read(&last_rtc);
    uint8_t last_minute = last_rtc.minute;
    uint32_t last_rtc_poll = 0;

    for (;;) {
        uint32_t now_ticks = pit_get_ticks();

        /* 1. Poll PS/2 Keyboard Events */
        key_event_t kev;
        while (keyboard_poll(&kev)) {
            if (kev.pressed) {
                if (kev.key == KEY_SUPER) {
                    show_overview = !show_overview;
                    ui_dirty = true;
                    continue;
                }
                if (kev.ctrl && kev.alt && (kev.ascii == 't' || kev.ascii == 'T')) {
                    open_or_focus_app(ICON_TERMINAL);
                    continue;
                }
            }

            for (int i = win_count - 1; i >= 0; i--) {
                Window* w = windows[i];
                if (w && w->visible && !w->minimized && w->workspace == g_theme.active_workspace) {
                    w->on_key(kev);
                    ui_dirty = true;
                    break;
                }
            }
        }

        /* 2. Poll PS/2 Mouse State */
        mouse_state_t ms;
        mouse_get_state(&ms);

        /* Taskbar hover detection */
        int new_hover = -1;
        int tbw = taskbar_width();
        int tbx = taskbar_x();
        int tby = taskbar_y();
        if (ms.x >= tbx && ms.x <= tbx + tbw && ms.y >= tby && ms.y <= tby + 54) {
            int ax0 = tbx + 62;
            if (ms.x >= ax0 && ms.x < ax0 + TASKBAR_APP_COUNT * 48) {
                new_hover = (ms.x - ax0) / 48;
            } else {
                int nav_x0 = ax0 + TASKBAR_APP_COUNT * 48 + 18;
                if (ms.x >= nav_x0) {
                    int n = (ms.x - nav_x0) / 44;
                    if (n >= 0 && n < 3) new_hover = 100 + n;
                }
            }
        }
        if (new_hover != hovered_dock_idx) {
            hovered_dock_idx = new_hover;
            ui_dirty = true;
        }

        /* Window drag motion */
        if (dragging_win) {
            if (ms.buttons & MOUSE_LEFT) {
                int nx = cos_math::clamp_i(ms.x - drag_off_x, 4, scr_w - 80);
                int ny = cos_math::clamp_i(ms.y - drag_off_y, TOPBAR_H + 2, scr_h - TASKBAR_H - 36);
                if (nx != dragging_win->x || ny != dragging_win->y) {
                    dragging_win->x = nx;
                    dragging_win->y = ny;
                    ui_dirty = true;
                }
            } else {
                dragging_win = nullptr;
            }
        } else if ((ms.buttons & MOUSE_LEFT) && win_count > 0) {
            Window* top = windows[win_count - 1];
            if (top && top->visible && !top->minimized && top->workspace == g_theme.active_workspace) {
                if (ms.x >= top->x && ms.x < top->x + top->w && ms.y >= top->y && ms.y < top->y + top->h) {
                    top->on_mouse_move(ms.x - top->x, ms.y - top->y, ms.buttons);
                    ui_dirty = true;
                }
            }
        }

        /* Button edges */
        uint8_t newly_pressed = ms.buttons & (uint8_t)~prev_btn;
        if (newly_pressed & MOUSE_LEFT)  handle_mouse_down(ms.x, ms.y, 1);
        if (newly_pressed & MOUSE_RIGHT) handle_mouse_down(ms.x, ms.y, 2);
        prev_btn = ms.buttons;

        /* Scroll wheel */
        if (ms.scroll_delta != 0) {
            for (int i = win_count - 1; i >= 0; i--) {
                Window* w = windows[i];
                if (w && w->visible && !w->minimized && w->workspace == g_theme.active_workspace &&
                    ms.x >= w->x && ms.x < w->x + w->w && ms.y >= w->y && ms.y < w->y + w->h) {
                    w->on_scroll(ms.scroll_delta);
                    ui_dirty = true;
                    break;
                }
            }
        }

        /* 3. Periodic Window Ticks & Clock Minute Check */
        for (int i = 0; i < win_count; i++) {
            if (windows[i] && windows[i]->on_tick(now_ticks)) {
                ui_dirty = true;
            }
        }
        if (now_ticks - last_rtc_poll >= 1000) {
            last_rtc_poll = now_ticks;
            rtc_time_t rt;
            rtc_read(&rt);
            if (rt.minute != last_minute) {
                last_minute = rt.minute;
                ui_dirty = true;
            }
        }

        /* 4. Present Framebuffer */
        if (ui_dirty) {
            ui_dirty = false;
            composite_scene();
            asm_memcpy32(frame_buf, scene_buf, (uint32_t)(scr_w * scr_h));
            cos_icons::draw_cursor(frame_cv, ms.x, ms.y);
            vbe_blit_full(frame_buf);
            prev_mx = ms.x;
            prev_my = ms.y;
        } else if (ms.x != prev_mx || ms.y != prev_my) {
            for (int r = 0; r < CURSOR_SIZE; r++) {
                int py = prev_my + r;
                if (py < 0 || py >= scr_h) continue;
                for (int c = 0; c < CURSOR_SIZE; c++) {
                    int px = prev_mx + c;
                    if (px >= 0 && px < scr_w) {
                        frame_buf[py * scr_w + px] = scene_buf[py * scr_w + px];
                    }
                }
            }
            cos_icons::draw_cursor(frame_cv, ms.x, ms.y);
            vbe_blit_rect(frame_buf, scr_w, prev_mx, prev_my, CURSOR_SIZE, CURSOR_SIZE);
            vbe_blit_rect(frame_buf, scr_w, ms.x, ms.y, CURSOR_SIZE, CURSOR_SIZE);
            prev_mx = ms.x;
            prev_my = ms.y;
        } else {
            cpu_hlt();
        }
    }
}

} // namespace cos_desktop
