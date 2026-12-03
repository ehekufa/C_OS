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
    false, /* dark_mode: false = Ubuntu 25.10 Yaru Light default (matches screenshot!) */
    0,     /* accent_idx: Ubuntu Orange */
    1,     /* wallpaper_idx: Questing Quokka Aubergine */
    40,    /* dock_icon_size */
    false, /* dock_autohide */
    false, /* night_light */
    true,  /* show_desktop_icons */
    false, /* russian_ui */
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

struct DockEntry {
    AppIconId   icon;
    const char* label;
    bool        bottom_pinned;
};

static const DockEntry dock_items[] = {
    {ICON_BROWSER,   "GNOME Web",       false},
    {ICON_FILES,     "Files",           false},
    {ICON_MUSIC,     "Amberol Music",   false},
    {ICON_EDITOR,    "Text Editor",     false},
    {ICON_APPCENTER, "App Center",      false},
    {ICON_HELP,      "Help & Guide",    false},
    {ICON_SETTINGS,  "Settings",        false},
    {ICON_TERMINAL,  "Terminal",        false},
    {ICON_SYSMON,    "System Monitor",  false},
    {ICON_DISK,      "C_OS RAMDisk",    true},
    {ICON_TRASH,     "Trash",           true},
    {ICON_SHOW_APPS, "Show Apps",       true}
};
static const int DOCK_COUNT = (int)(sizeof(dock_items) / sizeof(dock_items[0]));

static int dock_item_y(int idx) {
    if (idx < 9) {
        return TOPBAR_H + 8 + idx * 48;
    }
    if (idx == 9)  return scr_h - 150;
    if (idx == 10) return scr_h - 100;
    return scr_h - 48;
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
                ((BrowserWindow*)windows[i])->page_idx = 2;
            }
            bring_to_front(i);
            ui_dirty = true;
            return;
        }
    }

    int cascade = (win_count % 5) * 26;
    Window* nw = nullptr;
    switch (app_id) {
        case ICON_SETTINGS:  nw = new SettingsWindow(scr_w, scr_h); break;
        case ICON_FILES:     nw = new FilesWindow(150 + cascade, 78 + cascade); break;
        case ICON_TERMINAL:  nw = new TerminalWindow(160 + cascade, 86 + cascade); break;
        case ICON_EDITOR:    nw = new TextEditorWindow(180 + cascade, 92 + cascade); break;
        case ICON_SYSMON:    nw = new SystemMonitorWindow(200 + cascade, 88 + cascade); break;
        case ICON_APPCENTER: nw = new AppCenterWindow(190 + cascade, 84 + cascade); break;
        case ICON_BROWSER:   nw = new BrowserWindow(170 + cascade, 82 + cascade, 0); break;
        case ICON_HELP:      nw = new BrowserWindow(170 + cascade, 82 + cascade, 2); break;
        case ICON_MUSIC:     nw = new MusicWindow(240 + cascade, 120 + cascade); break;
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
    add_window(new FilesWindow(168, 86, dir));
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
    add_window(new TextEditorWindow(196, 94, node_idx));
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

/* ======================== RENDERING SHELL COMPONENTS ======================== */

static void draw_desktop_icons(Canvas& cv) {
    if (!g_theme.show_desktop_icons) return;

    int x0 = DOCK_W + 18;
    int y0 = TOPBAR_H + 14;

    /* 1. Home folder (with house badge) */
    cos_icons::draw_folder_icon(cv, x0 + 6, y0, 48, 42, true);
    cos_font::draw_text_centered(cv, x0 + 30, y0 + 46,
                                 g_theme.russian_ui ? "Дом" : "Home", 0xFFF4F4F8U);

    /* 2. Pingvinus folder (matches screenshot!) */
    int y1 = y0 + 82;
    cos_icons::draw_folder_icon(cv, x0 + 6, y1, 48, 42, false);
    cos_font::draw_text_centered(cv, x0 + 30, y1 + 46, "Pingvinus", 0xFFF4F4F8U);

    /* Any user-created items inside /home/user/Desktop */
    int desk_dir = vfs_resolve("/home/user/Desktop", 0);
    if (desk_dir >= 0) {
        int kids[8];
        int cnt = vfs_list_children(desk_dir, kids, 8);
        for (int i = 0; i < cnt && i < 5; i++) {
            int yi = y1 + 82 + i * 82;
            if (yi + 64 > scr_h) break;
            const vfs_node_t* kn = vfs_get_node(kids[i]);
            if (!kn) continue;
            if (kn->type == VFS_TYPE_DIR) cos_icons::draw_folder_icon(cv, x0 + 6, yi, 48, 42, false);
            else cos_icons::draw_file_icon(cv, x0 + 10, yi, 40, 40);
            cos_font::draw_text_centered(cv, x0 + 30, yi + 46, kn->name, 0xFFF4F4F8U);
        }
    }
}

static void draw_window_frame(Canvas& cv, Window* win, bool focused) {
    int wx = win->x;
    int wy = win->y;
    int ww = win->w;
    int wh = win->h;

    /* Smooth quadratic-falloff SDF drop shadow */
    cv.draw_shadow(wx, wy, ww, wh, 12, focused ? 14 : 9, focused ? 105 : 65);

    if (win->custom_header) {
        win->draw_content(cv, wx, wy, ww, wh, focused);
        cv.stroke_round_rect(wx, wy, ww, wh, 12, g_theme.border_col(), 210);
        return;
    }

    int hdr_h = 38;
    /* Render header and body into separate vertical clips so rounded corners never double-blend */
    cv.set_clip(wx, wy, ww, hdr_h);
    cv.fill_round_rect(wx, wy, ww, hdr_h + 16, 12, g_theme.header_bg());

    cv.set_clip(wx, wy + hdr_h, ww, wh - hdr_h);
    cv.fill_round_rect(wx, wy + hdr_h - 16, ww, wh - hdr_h + 16, 12, g_theme.win_bg());

    cv.reset_clip();
    cv.fill_rect(wx + 1, wy + hdr_h, ww - 2, 1, g_theme.border_col());

    cos_font::draw_text_centered(cv, wx + ww / 2 - 24, wy + 11, win->title, g_theme.text_primary(), true, 14);

    /* Smooth Vector Circular Libadwaita Window Buttons */
    uint32_t tcol = g_theme.text_primary();
    cos_icons::draw_window_button(cv, wx + ww - 74, wy + 19, WINBTN_MINIMIZE, g_theme.hover_bg(), tcol);
    cos_icons::draw_window_button(cv, wx + ww - 46, wy + 19, WINBTN_MAXIMIZE, g_theme.hover_bg(), tcol);
    cos_icons::draw_window_button(cv, wx + ww - 18, wy + 19, WINBTN_CLOSE,    g_theme.hover_bg(), tcol);

    cv.set_clip(wx + 1, wy + hdr_h + 1, ww - 2, wh - hdr_h - 3);
    win->draw_content(cv, wx + 1, wy + hdr_h + 1, ww - 2, wh - hdr_h - 2, focused);
    cv.reset_clip();

    cv.stroke_round_rect(wx, wy, ww, wh, 12, g_theme.border_col(), 210);
}

static void draw_dock(Canvas& cv) {
    /* Translucent dark aubergine Ubuntu Dock along left edge */
    cv.fill_rect_alpha(0, TOPBAR_H, DOCK_W, scr_h - TOPBAR_H, 0xFF140C18U, 218);
    cv.fill_rect_alpha(DOCK_W - 1, TOPBAR_H, 1, scr_h - TOPBAR_H, 0xFFFFFFFFU, 24);

    Window* top_win = nullptr;
    for (int i = win_count - 1; i >= 0; i--) {
        if (windows[i] && windows[i]->visible && !windows[i]->minimized &&
            windows[i]->workspace == g_theme.active_workspace) {
            top_win = windows[i];
            break;
        }
    }

    for (int i = 0; i < DOCK_COUNT; i++) {
        int iy = dock_item_y(i);
        if (i == 9) {
            cv.fill_rect_alpha(10, iy - 8, DOCK_W - 20, 1, 0xFFFFFFFFU, 45);
        }

        AppIconId ic = dock_items[i].icon;
        bool focused_this = top_win && (top_win->icon_id == ic);
        bool running_this = is_app_running(ic);

        if (focused_this || hovered_dock_idx == i) {
            cv.fill_round_rect(5, iy - 2, DOCK_W - 10, 44, 9, 0xFFFFFFFFU, focused_this ? 45 : 28);
        }

        if (running_this) {
            cv.fill_circle(3, iy + 20, 2, g_theme.accent_color());
        }

        cos_icons::draw_app_icon(cv, 7, iy, 40, ic);
    }

    /* Floating Dock Tooltip on hover */
    if (hovered_dock_idx >= 0 && hovered_dock_idx < DOCK_COUNT) {
        const char* lbl = dock_items[hovered_dock_idx].label;
        int tw = cos_font::text_width(lbl) + 20;
        int ty = dock_item_y(hovered_dock_idx) + 6;
        cv.fill_round_rect(DOCK_W + 8, ty, tw, 26, 7, 0xFF1D1D22U, 240);
        cv.stroke_round_rect(DOCK_W + 8, ty, tw, 26, 7, 0xFF454550U);
        cos_font::draw_text(cv, DOCK_W + 18, ty + 5, lbl, 0xFFFFFFFFU);
    }
}

static void draw_topbar(Canvas& cv) {
    cv.fill_rect(0, 0, scr_w, TOPBAR_H, 0xFF131316U);

    /* Top-Left GNOME 49 Workspace Pill Indicator [━━ •] */
    if (g_theme.active_workspace == 0) {
        cv.fill_round_rect(10, 10, 20, 8, 4, 0xFFFFFFFFU);
        cv.fill_circle(38, 14, 3, 0xFF7A7A85U);
    } else {
        cv.fill_circle(14, 14, 3, 0xFF7A7A85U);
        cv.fill_round_rect(24, 10, 20, 8, 4, 0xFFFFFFFFU);
    }

    /* Center Date & Time from CMOS RTC (e.g., "Oct 12  12:50") */
    static const char* months[12] = {
        "Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"
    };
    rtc_time_t rt;
    rtc_read(&rt);
    char clk[32];
    const char* mname = months[(rt.month >= 1 && rt.month <= 12) ? (rt.month - 1) : 9];
    ksnprintf(clk, sizeof(clk), "%s %u  %02u:%02u", mname, rt.day, rt.hour, rt.minute);

    if (show_calendar_pop) {
        int cw = cos_font::text_width(clk) + 24;
        cv.fill_round_rect(scr_w / 2 - cw / 2, 3, cw, 22, 11, 0xFF34343CU);
    }
    cos_font::draw_text_centered(cv, scr_w / 2, 6, clk, 0xFFF2F2F6U, true);

    /* Top-Right System Status Icons */
    if (show_quick_menu) {
        cv.fill_round_rect(scr_w - 64, 3, 58, 22, 11, 0xFF34343CU);
    }
    cos_icons::draw_topbar_icons(cv, scr_w - 6, TOPBAR_H / 2, speaker_is_muted());
}

static void draw_quick_settings_popover(Canvas& cv) {
    int pw = 290, ph = 236;
    int px = scr_w - pw - 10;
    int py = TOPBAR_H + 6;

    cv.draw_shadow(px, py, pw, ph, 14, 12, 115);
    cv.draw_vector_panel(px, py, pw, ph, 14, 0xFF2B2B32U, 0xFF232329U, 0xFF454550U, 16);

    uint32_t accent = g_theme.accent_color();

    /* Top header row: Settings gear, Reboot, Power Off */
    cos_font::draw_text(cv, px + 16, py + 14, "Quick Settings", 0xFFFFFFFFU, true);
    cv.draw_vector_button(px + pw - 132, py + 10, 56, 24, 12, 0xFF3A3A44U, 0xFF4E4E5AU);
    cos_font::draw_text_centered(cv, px + pw - 104, py + 14, "Reboot", 0xFFEAEAEFU, false, 13);

    cv.draw_vector_button(px + pw - 68, py + 10, 54, 24, 12, 0xFFE01B24U, 0);
    cos_font::draw_text_centered(cv, px + pw - 41, py + 14, "Off", 0xFFFFFFFFU, true, 13);

    /* Volume slider */
    cos_font::draw_text(cv, px + 16, py + 48, "Sound", 0xFFB8B8C4U, false, false, 13);
    int bx = px + 68, bw = pw - 86, by = py + 54;
    cv.fill_round_rect(bx, by, bw, 6, 3, 0xFF3E3E48U);
    int fw = (bw * speaker_get_volume()) / 100;
    if (fw > 0) cv.fill_round_rect(bx, by, fw, 6, 3, accent);
    cv.fill_circle(bx + fw, by + 3, 7, 0xFFFFFFFFU);

    /* 2x2 Smooth Vector Quick Toggle Pills */
    int tw = (pw - 40) / 2;
    cv.draw_vector_button(px + 14, py + 84, tw, 42, 14, accent, 0);
    cos_font::draw_text_centered(cv, px + 14 + tw / 2, py + 97, "Wired PCI ON", 0xFFFFFFFFU, true, 13);

    cv.draw_vector_button(px + 26 + tw, py + 84, tw, 42, 14, g_theme.dark_mode ? accent : 0xFF383842U, 0);
    cos_font::draw_text_centered(cv, px + 26 + tw + tw / 2, py + 97, "Dark Style", 0xFFFFFFFFU, true, 13);

    cv.draw_vector_button(px + 14, py + 136, tw, 42, 14, g_theme.night_light ? accent : 0xFF383842U, 0);
    cos_font::draw_text_centered(cv, px + 14 + tw / 2, py + 149, "Night Light", 0xFFFFFFFFU, true, 13);

    cv.draw_vector_button(px + 26 + tw, py + 136, tw, 42, 14, 0xFF383842U, 0xFF4C4C58U);
    cos_font::draw_text_centered(cv, px + 26 + tw + tw / 2, py + 149, "All Settings", 0xFFFFFFFFU, false, 13);

    char stat[48];
    ksnprintf(stat, sizeof(stat), "C_OS Bare-Metal  •  Uptime %us", pit_get_seconds());
    cos_font::draw_text_centered(cv, px + pw / 2, py + ph - 28, stat, 0xFF9A9AA6U, false, 13);
}

static void draw_calendar_popover(Canvas& cv) {
    int pw = 340, ph = 220;
    int px = scr_w / 2 - pw / 2;
    int py = TOPBAR_H + 6;

    cv.draw_shadow(px, py, pw, ph, 14, 12, 115);
    cv.draw_vector_panel(px, py, pw, ph, 14, 0xFF2B2B32U, 0xFF232329U, 0xFF454550U, 16);

    rtc_time_t rt;
    rtc_read(&rt);
    char hdr[48];
    ksnprintf(hdr, sizeof(hdr), "CMOS Hardware Date: %04u-%02u-%02u", rt.year, rt.month, rt.day);
    cos_font::draw_text(cv, px + 16, py + 14, hdr, 0xFFFFFFFFU, true);

    /* Mini 7-col Calendar Grid */
    static const char* dnames[7] = {"Mo","Tu","We","Th","Fr","Sa","Su"};
    for (int c = 0; c < 7; c++) {
        cos_font::draw_text_centered(cv, px + 32 + c * 44, py + 42, dnames[c], 0xFF9A9AA6U);
    }
    for (int d = 1; d <= 31; d++) {
        int idx = d - 1;
        int gx = px + 32 + (idx % 7) * 44;
        int gy = py + 66 + (idx / 7) * 26;
        if (d == rt.day) {
            cv.fill_circle(gx, gy + 7, 11, g_theme.accent_color());
        }
        char db[4];
        ksnprintf(db, sizeof(db), "%d", d);
        cos_font::draw_text_centered(cv, gx, gy, db, 0xFFFFFFFFU, d == rt.day);
    }
}

static void draw_context_menu(Canvas& cv) {
    int mw = 204, mh = 166;
    int mx = cos_math::min_i(ctx_x, scr_w - mw - 8);
    int my = cos_math::min_i(ctx_y, scr_h - mh - 8);

    cv.draw_shadow(mx, my, mw, mh, 10, 6, 110);
    cv.fill_round_rect(mx, my, mw, mh, 10, g_theme.card_bg());
    cv.stroke_round_rect(mx, my, mw, mh, 10, g_theme.border_col());

    static const char* items[5] = {
        "New Desktop Folder",
        "Open in Terminal",
        "Next Wallpaper",
        "Appearance Settings",
        "System Monitor"
    };
    for (int i = 0; i < 5; i++) {
        cos_font::draw_text(cv, mx + 14, my + 10 + i * 30, items[i], g_theme.text_primary());
    }
}

static void draw_activities_overview(Canvas& cv) {
    cv.fill_rect_alpha(DOCK_W, TOPBAR_H, scr_w - DOCK_W, scr_h - TOPBAR_H, 0xFF140B18U, 224);

    cos_font::draw_text_centered(cv, (scr_w + DOCK_W) / 2, TOPBAR_H + 34,
                                 "GNOME Activities & Applications", 0xFFFFFFFFU, true);

    /* Workspace Switcher Pills */
    for (int ws = 0; ws < 2; ws++) {
        int wx = (scr_w + DOCK_W) / 2 - 126 + ws * 134;
        int wy = TOPBAR_H + 68;
        uint32_t bg = (g_theme.active_workspace == ws) ? g_theme.accent_color() : 0xFF34283CU;
        cv.fill_round_rect(wx, wy, 120, 32, 16, bg);
        char wb[24];
        ksnprintf(wb, sizeof(wb), "Workspace %d", ws + 1);
        cos_font::draw_text_centered(cv, wx + 60, wy + 8, wb, 0xFFFFFFFFU, true);
    }

    /* 3x3 App Grid */
    int cols = 5;
    int gx0  = (scr_w + DOCK_W) / 2 - (cols * 116) / 2;
    int gy0  = TOPBAR_H + 138;

    for (int i = 0; i < 9; i++) {
        int col = i % cols;
        int row = i / cols;
        int ix = gx0 + col * 116;
        int iy = gy0 + row * 118;

        cv.fill_round_rect(ix + 16, iy, 68, 68, 16, 0xFFFFFFFFU, 30);
        cos_icons::draw_app_icon(cv, ix + 26, iy + 10, 48, dock_items[i].icon);
        cos_font::draw_text_centered(cv, ix + 50, iy + 76, dock_items[i].label, 0xFFFFFFFFU);
    }
}

static void composite_scene() {
    const uint32_t* wp = cos_wallpaper::get_desktop_buffer();
    if (wp) {
        asm_memcpy32(scene_buf, wp, (uint32_t)(scr_w * scr_h));
    } else {
        scene_cv.clear(0xFF3E0B2EU);
    }

    draw_desktop_icons(scene_cv);

    /* Find top-most visible window on active workspace */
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
        draw_activities_overview(scene_cv);
    }

    draw_dock(scene_cv);
    draw_topbar(scene_cv);

    if (show_quick_menu)   draw_quick_settings_popover(scene_cv);
    if (show_calendar_pop) draw_calendar_popover(scene_cv);
    if (show_ctx_menu)     draw_context_menu(scene_cv);

    /* Optional warm amber Night Light filter */
    if (g_theme.night_light) {
        scene_cv.fill_rect_alpha(0, 0, scr_w, scr_h, 0xFFFF8820U, 26);
    }
}

/* ======================== INPUT DISPATCH ======================== */

static void handle_mouse_down(int mx, int my, uint8_t btn) {
    /* 1. Top Bar clicks */
    if (my < TOPBAR_H && btn == 1) {
        show_ctx_menu = false;
        if (mx < 58) {
            show_overview = !show_overview;
            show_quick_menu = false;
            show_calendar_pop = false;
            ui_dirty = true;
            return;
        }
        if (mx >= scr_w / 2 - 80 && mx <= scr_w / 2 + 80) {
            show_calendar_pop = !show_calendar_pop;
            show_quick_menu = false;
            ui_dirty = true;
            return;
        }
        if (mx >= scr_w - 92) {
            show_quick_menu = !show_quick_menu;
            show_calendar_pop = false;
            ui_dirty = true;
            return;
        }
        return;
    }

    /* 2. Quick Settings Popover clicks */
    if (show_quick_menu && btn == 1) {
        int pw = 290, ph = 236;
        int px = scr_w - pw - 10, py = TOPBAR_H + 6;
        if (mx >= px && mx < px + pw && my >= py && my < py + ph) {
            if (mx >= px + pw - 132 && mx < px + pw - 76 && my >= py + 10 && my < py + 34) {
                system_reboot();
            }
            if (mx >= px + pw - 68 && mx < px + pw - 14 && my >= py + 10 && my < py + 34) {
                system_poweroff();
            }
            int bx = px + 68, bw = pw - 86;
            if (mx >= bx - 4 && mx <= bx + bw + 4 && my >= py + 44 && my <= py + 68) {
                speaker_set_volume(((mx - bx) * 100) / bw);
                ui_dirty = true;
                return;
            }
            int tw = (pw - 40) / 2;
            if (mx >= px + 26 + tw && my >= py + 84 && my < py + 126) {
                g_theme.dark_mode = !g_theme.dark_mode;
            } else if (mx >= px + 14 && mx < px + 14 + tw && my >= py + 136 && my < py + 178) {
                g_theme.night_light = !g_theme.night_light;
            } else if (mx >= px + 26 + tw && my >= py + 136 && my < py + 178) {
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

    /* 3. Desktop Context Menu clicks */
    if (show_ctx_menu) {
        int mw = 204, mh = 166;
        int cx = cos_math::min_i(ctx_x, scr_w - mw - 8);
        int cy = cos_math::min_i(ctx_y, scr_h - mh - 8);
        show_ctx_menu = false;
        ui_dirty = true;
        if (btn == 1 && mx >= cx && mx < cx + mw && my >= cy && my < cy + mh) {
            int row = (my - cy - 6) / 30;
            if (row == 0) {
                int dd = vfs_resolve("/home/user/Desktop", 0);
                if (dd >= 0) vfs_mkdir(dd, "New_Folder");
            } else if (row == 1) {
                open_or_focus_app(ICON_TERMINAL);
            } else if (row == 2) {
                int next = (cos_wallpaper::get_active() + 1) % WALLPAPER_COUNT;
                cos_wallpaper::set_active(next);
                g_theme.wallpaper_idx = next;
            } else if (row == 3) {
                open_settings_page(3);
            } else if (row == 4) {
                open_or_focus_app(ICON_SYSMON);
            }
            return;
        }
    }

    /* 4. Left Ubuntu Dock clicks */
    if (mx < DOCK_W && my >= TOPBAR_H && btn == 1) {
        for (int i = 0; i < DOCK_COUNT; i++) {
            int iy = dock_item_y(i);
            if (my >= iy - 2 && my < iy + 42) {
                open_or_focus_app(dock_items[i].icon);
                return;
            }
        }
        return;
    }

    /* 5. Activities Overview clicks */
    if (show_overview && btn == 1) {
        for (int ws = 0; ws < 2; ws++) {
            int wx = (scr_w + DOCK_W) / 2 - 126 + ws * 134;
            int wy = TOPBAR_H + 68;
            if (mx >= wx && mx < wx + 120 && my >= wy && my < wy + 32) {
                g_theme.active_workspace = ws;
                show_overview = false;
                ui_dirty = true;
                return;
            }
        }
        int cols = 5;
        int gx0  = (scr_w + DOCK_W) / 2 - (cols * 116) / 2;
        int gy0  = TOPBAR_H + 138;
        for (int i = 0; i < 9; i++) {
            int ix = gx0 + (i % cols) * 116;
            int iy = gy0 + (i / cols) * 118;
            if (mx >= ix && mx < ix + 100 && my >= iy && my < iy + 96) {
                open_or_focus_app(dock_items[i].icon);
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

            int hdr_h = w->custom_header ? 40 : 38;
            if (my < w->y + hdr_h && btn == 1) {
                if (!w->custom_header) {
                    int lx = mx - w->x;
                    if (lx >= w->w - 30) { w->visible = false; return; }
                    if (lx >= w->w - 58 && lx < w->w - 30) {
                        w->toggle_maximize(DOCK_W, TOPBAR_H, scr_w - DOCK_W, scr_h - TOPBAR_H);
                        return;
                    }
                    if (lx >= w->w - 86 && lx < w->w - 58) {
                        w->minimized = true;
                        return;
                    }
                } else if (mx - w->x >= w->w - 58) {
                    w->on_mouse_down(mx - w->x, my - w->y, btn);
                    return;
                }
                if (!w->maximized) {
                    dragging_win = w;
                    drag_off_x = mx - w->x;
                    drag_off_y = my - w->y;
                }
                return;
            }

            if (w->custom_header) {
                w->on_mouse_down(mx - w->x, my - w->y, btn);
            } else {
                w->on_mouse_down(mx - (w->x + 1), my - (w->y + 39), btn);
            }
            return;
        }
    }

    /* 7. Desktop Icons & Desktop Right-Click */
    if (btn == 2) {
        ctx_x = mx;
        ctx_y = my;
        show_ctx_menu = true;
        ui_dirty = true;
        return;
    }

    if (btn == 1 && g_theme.show_desktop_icons) {
        int x0 = DOCK_W + 18;
        int y0 = TOPBAR_H + 14;
        if (mx >= x0 && mx < x0 + 64 && my >= y0 && my < y0 + 68) {
            open_files_at("/home/user");
            return;
        }
        if (mx >= x0 && mx < x0 + 64 && my >= y0 + 82 && my < y0 + 150) {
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

    /* Open GNOME Settings -> Appearance on boot, matching Ubuntu 25.10 Questing Quokka! */
    win_count = 0;
    add_window(new SettingsWindow(scr_w, scr_h));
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
                if (kev.ctrl && kev.alt && kev.key == KEY_LEFT) {
                    g_theme.active_workspace = 0;
                    ui_dirty = true;
                    continue;
                }
                if (kev.ctrl && kev.alt && kev.key == KEY_RIGHT) {
                    g_theme.active_workspace = 1;
                    ui_dirty = true;
                    continue;
                }
            }

            /* Deliver key to focused top window */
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

        /* Dock hover detection */
        int new_hover = -1;
        if (ms.x < DOCK_W && ms.y >= TOPBAR_H) {
            for (int i = 0; i < DOCK_COUNT; i++) {
                int iy = dock_item_y(i);
                if (ms.y >= iy - 2 && ms.y < iy + 42) {
                    new_hover = i;
                    break;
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
                int nx = cos_math::clamp_i(ms.x - drag_off_x, DOCK_W, scr_w - 80);
                int ny = cos_math::clamp_i(ms.y - drag_off_y, TOPBAR_H, scr_h - 48);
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

        /* 4. Present Framebuffer (Full Scene Composite OR Ultra-Fast Cursor Dirty Blit) */
        if (ui_dirty) {
            ui_dirty = false;
            composite_scene();
            asm_memcpy32(frame_buf, scene_buf, (uint32_t)(scr_w * scr_h));
            cos_icons::draw_cursor(frame_cv, ms.x, ms.y);
            vbe_blit_full(frame_buf);
            prev_mx = ms.x;
            prev_my = ms.y;
        } else if (ms.x != prev_mx || ms.y != prev_my) {
            /* Restore previous 24x24 vector cursor patch from scene_buf */
            for (int r = 0; r < 24; r++) {
                int py = prev_my + r;
                if (py < 0 || py >= scr_h) continue;
                for (int c = 0; c < 24; c++) {
                    int px = prev_mx + c;
                    if (px >= 0 && px < scr_w) {
                        frame_buf[py * scr_w + px] = scene_buf[py * scr_w + px];
                    }
                }
            }
            cos_icons::draw_cursor(frame_cv, ms.x, ms.y);
            vbe_blit_rect(frame_buf, scr_w, prev_mx, prev_my, 24, 24);
            vbe_blit_rect(frame_buf, scr_w, ms.x, ms.y, 24, 24);
            prev_mx = ms.x;
            prev_my = ms.y;
        } else {
            cpu_hlt(); /* Sleep CPU cleanly until next PIT/Mouse/Keyboard hardware IRQ */
        }
    }
}

} // namespace cos_desktop
