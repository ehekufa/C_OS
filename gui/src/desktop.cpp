#include "desktop.hpp"
#include "cos_lvgl.hpp"
#include "network.h"
#include "vbe.h"
#include "pit.h"
#include "rtc.h"
#include "cpu.h"
#include "speaker.h"
#include "string.h"
#include "stdio.h"

/* Global Material Design 3 system theme instance */
SystemTheme g_theme = {
    false, /* dark_mode (Light Material You default matching HTML reference) */
    0,     /* accent_idx: Baseline Material Violet (#6750A4) */
    1,     /* wallpaper_idx: blue Windows-inspired desktop wallpaper */
    42,    /* dock_icon_size */
    false, /* dock_autohide */
    false, /* night_light */
    true,  /* show_desktop_icons */
    true,  /* russian_ui */
    0      /* active_workspace */
};

namespace cos_desktop {

static inline lv_color_t mcol(uint32_t c) {
    return lv_color_hex(c & 0xFFFFFFU);
}

static lv_obj_t* g_desk_scr      = nullptr;
static lv_obj_t* g_wp_img        = nullptr;
static lv_obj_t* g_clock_lbl     = nullptr;
static lv_obj_t* g_win_layer     = nullptr;
static lv_obj_t* g_dock_pill     = nullptr;
static lv_obj_t* g_qs_panel      = nullptr;
static lv_obj_t* g_drawer_panel  = nullptr;
static lv_obj_t* g_dock_dots[9]  = {};

static CosWindow g_wins[9] = {};

static const char* app_title(AppIconId id) {
    bool ru = g_theme.russian_ui;
    switch (id) {
        case ICON_MATERIAL_YOU: return ru ? "Моё приложение (Material 3)" : "My App";
        case ICON_BROWSER:      return "Mozilla Firefox";
        case ICON_FILES:        return ru ? "Файлы" : "Files";
        case ICON_MUSIC:        return ru ? "Синтезатор" : "Music Synth";
        case ICON_EDITOR:       return ru ? "Редактор кода" : "Text Editor";
        case ICON_APPCENTER:    return ru ? "Каталог приложений" : "App Store";
        case ICON_SETTINGS:     return ru ? "Настройки" : "Settings";
        case ICON_TERMINAL:     return ru ? "Терминал" : "Terminal";
        case ICON_SYSMON:       return ru ? "Монитор ресурсов" : "System Monitor";
        default:                return "App";
    }
}

static void update_dock_indicators() {
    for (int i = 0; i < 9; i++) {
        if (!g_dock_dots[i]) continue;
        bool open = (g_wins[i].frame != nullptr &&
                     !lv_obj_has_flag(g_wins[i].frame, LV_OBJ_FLAG_HIDDEN));
        if (open) lv_obj_remove_flag(g_dock_dots[i], LV_OBJ_FLAG_HIDDEN);
        else      lv_obj_add_flag(g_dock_dots[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_bg_color(g_dock_dots[i], mcol(g_theme.md_primary()), 0);
    }
}

/* Window Frame Callbacks */
static void on_win_focus_cb(lv_event_t* e) {
    CosWindow* w = (CosWindow*)lv_event_get_user_data(e);
    if (w && w->frame) {
        lv_obj_move_foreground(w->frame);
    }
}

static void on_titlebar_drag_cb(lv_event_t* e) {
    CosWindow* w = (CosWindow*)lv_event_get_user_data(e);
    if (!w || !w->frame || w->maximized) return;

    lv_obj_move_foreground(w->frame);
    lv_indev_t* indev = lv_indev_active();
    if (!indev) return;
    lv_point_t vect;
    lv_indev_get_vect(indev, &vect);
    if (vect.x == 0 && vect.y == 0) return;

    int32_t nx = lv_obj_get_x(w->frame) + vect.x;
    int32_t ny = lv_obj_get_y(w->frame) + vect.y;
    if (ny < 8) ny = 8;
    if (ny > cos_lvgl::screen_h() - 120) ny = cos_lvgl::screen_h() - 120;
    lv_obj_set_pos(w->frame, nx, ny);
}

static void on_win_min_cb(lv_event_t* e) {
    CosWindow* w = (CosWindow*)lv_event_get_user_data(e);
    if (!w || !w->frame) return;
    lv_obj_add_flag(w->frame, LV_OBJ_FLAG_HIDDEN);
    update_dock_indicators();
}

static void on_win_max_cb(lv_event_t* e) {
    CosWindow* w = (CosWindow*)lv_event_get_user_data(e);
    if (!w || !w->frame) return;
    int sw = cos_lvgl::screen_w();
    int sh = cos_lvgl::screen_h();

    if (!w->maximized) {
        w->saved_x = lv_obj_get_x(w->frame);
        w->saved_y = lv_obj_get_y(w->frame);
        w->saved_w = lv_obj_get_width(w->frame);
        w->saved_h = lv_obj_get_height(w->frame);
        w->maximized = true;
        lv_obj_set_pos(w->frame, 12, 12);
        lv_obj_set_size(w->frame, sw - 24, sh - 92);
    } else {
        w->maximized = false;
        lv_obj_set_pos(w->frame, w->saved_x, w->saved_y);
        lv_obj_set_size(w->frame, w->saved_w, w->saved_h);
    }
    lv_obj_move_foreground(w->frame);
}

static void on_win_close_cb(lv_event_t* e) {
    CosWindow* w = (CosWindow*)lv_event_get_user_data(e);
    if (!w || !w->frame) return;
    /* Hide window instead of destroying state so re-opening is instant & preserves tabs/files */
    lv_obj_add_flag(w->frame, LV_OBJ_FLAG_HIDDEN);
    update_dock_indicators();
}

static void style_window_frame(CosWindow& w) {
    if (!w.frame) return;
    lv_obj_set_style_bg_color(w.frame, mcol(g_theme.md_surface()), 0);
    lv_obj_set_style_border_color(w.frame, mcol(g_theme.md_outline_variant()), 0);
    if (w.titlebar) {
        lv_obj_set_style_bg_color(w.titlebar, mcol(g_theme.md_surface_container()), 0);
    }
    if (w.title_lbl) {
        lv_label_set_text(w.title_lbl, app_title(w.app_id));
        lv_obj_set_style_text_color(w.title_lbl, mcol(g_theme.md_on_surface()), 0);
    }
}

static void create_app_window(AppIconId id, int32_t x, int32_t y, int32_t w, int32_t h) {
    const cos_lvgl::Fonts& f = cos_lvgl::fonts();
    CosWindow& win = g_wins[(int)id];
    win.app_id    = id;
    win.maximized = false;
    win.saved_x   = x;
    win.saved_y   = y;
    win.saved_w   = w;
    win.saved_h   = h;

    lv_obj_t* frame = lv_obj_create(g_win_layer);
    win.frame = frame;
    lv_obj_set_pos(frame, x, y);
    lv_obj_set_size(frame, w, h);
    lv_obj_set_style_radius(frame, 14, 0);
    lv_obj_set_style_bg_opa(frame, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(frame, 1, 0);
    lv_obj_set_style_shadow_width(frame, 26, 0);
    lv_obj_set_style_shadow_opa(frame, LV_OPA_30, 0);
    lv_obj_set_style_shadow_color(frame, lv_color_hex(0x000000), 0);
    lv_obj_set_style_shadow_offset_y(frame, 8, 0);
    lv_obj_set_style_pad_all(frame, 0, 0);
    lv_obj_set_style_pad_row(frame, 0, 0);
    lv_obj_set_style_clip_corner(frame, true, 0);
    lv_obj_set_flex_flow(frame, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(frame, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(frame, on_win_focus_cb, LV_EVENT_PRESSED, &win);

    /* Material 3 Window Titlebar */
    lv_obj_t* tbar = lv_obj_create(frame);
    win.titlebar = tbar;
    lv_obj_set_size(tbar, lv_pct(100), 44);
    lv_obj_set_style_radius(tbar, 0, 0);
    lv_obj_set_style_border_width(tbar, 0, 0);
    lv_obj_set_style_pad_hor(tbar, 14, 0);
    lv_obj_set_flex_flow(tbar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tbar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(tbar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(tbar, on_titlebar_drag_cb, LV_EVENT_PRESSING, &win);

    /* Left: PlutoVG icon + Title */
    lv_obj_t* tleft = lv_obj_create(tbar);
    lv_obj_set_size(tleft, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(tleft, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(tleft, 0, 0);
    lv_obj_set_style_pad_all(tleft, 0, 0);
    lv_obj_set_flex_flow(tleft, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tleft, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(tleft, 10, 0);
    lv_obj_remove_flag(tleft, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t* ic = lv_image_create(tleft);
    lv_image_set_src(ic, (id == ICON_BROWSER) ? cos_svg::firefox_logo_24() : cos_svg::app_icon_40(id));
    if (id != ICON_BROWSER) {
        lv_image_set_scale(ic, 154); /* ~24px */
    }

    win.title_lbl = lv_label_create(tleft);
    lv_obj_set_style_text_font(win.title_lbl, f.med_15, 0);

    /* Right: Minimize, Maximize, Close circular buttons */
    lv_obj_t* tright = lv_obj_create(tbar);
    lv_obj_set_size(tright, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(tright, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(tright, 0, 0);
    lv_obj_set_style_pad_all(tright, 0, 0);
    lv_obj_set_flex_flow(tright, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(tright, 8, 0);

    struct WBtn { const char* sym; uint32_t bg; uint32_t fg; lv_event_cb_t cb; };
    WBtn wbs[3] = {
        {LV_SYMBOL_MINUS,    0xE9EEF5, 0x36465A, on_win_min_cb},
        {LV_SYMBOL_NEW_LINE, 0xE9EEF5, 0x36465A, on_win_max_cb},
        {LV_SYMBOL_CLOSE,    0xD94B4B, 0xFFFFFF, on_win_close_cb}
    };
    for (int i = 0; i < 3; i++) {
        lv_obj_t* b = lv_button_create(tright);
        lv_obj_set_size(b, 30, 28);
        lv_obj_set_style_radius(b, 6, 0);
        lv_obj_set_style_bg_color(b, lv_color_hex(wbs[i].bg), 0);
        lv_obj_set_style_shadow_width(b, 0, 0);
        lv_obj_set_style_pad_all(b, 0, 0);
        lv_obj_add_event_cb(b, wbs[i].cb, LV_EVENT_CLICKED, &win);

        lv_obj_t* l = lv_label_create(b);
        lv_label_set_text(l, wbs[i].sym);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(l, lv_color_hex(wbs[i].fg), 0);
        lv_obj_center(l);
    }

    /* Window Content Root */
    lv_obj_t* content = lv_obj_create(frame);
    win.content = content;
    lv_obj_set_width(content, lv_pct(100));
    lv_obj_set_flex_grow(content, 1);
    lv_obj_set_style_radius(content, 0, 0);
    lv_obj_set_style_border_width(content, 0, 0);

    style_window_frame(win);

    switch (id) {
        case ICON_MATERIAL_YOU: cos_apps::build_material_you(content); break;
        case ICON_BROWSER:      cos_apps::build_firefox(content);      break;
        case ICON_SETTINGS:     cos_apps::build_settings(content);     break;
        case ICON_FILES:        cos_apps::build_files(content);        break;
        case ICON_TERMINAL:     cos_apps::build_terminal(content);     break;
        case ICON_EDITOR:       cos_apps::build_editor(content);       break;
        case ICON_SYSMON:       cos_apps::build_sysmon(content);       break;
        case ICON_APPCENTER:    cos_apps::build_appcenter(content);    break;
        case ICON_MUSIC:        cos_apps::build_music(content);        break;
    }

    update_dock_indicators();
}

void open_or_focus_app(AppIconId app_id) {
    /* Ignore hotkeys while the installer/OOBE is active. */
    if (!g_desk_scr || (int)app_id < 0 || (int)app_id >= 9) return;
    if (g_drawer_panel) lv_obj_add_flag(g_drawer_panel, LV_OBJ_FLAG_HIDDEN);
    if (g_qs_panel)     lv_obj_add_flag(g_qs_panel, LV_OBJ_FLAG_HIDDEN);

    CosWindow& w = g_wins[(int)app_id];
    if (w.frame) {
        lv_obj_remove_flag(w.frame, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(w.frame);
        update_dock_indicators();
        return;
    }

    int sw = cos_lvgl::screen_w();
    int sh = cos_lvgl::screen_h();
    int idx = (int)app_id;
    int32_t ww = (app_id == ICON_BROWSER) ? (sw * 56 / 100) : (sw * 42 / 100);
    int32_t wh = sh * 78 / 100;
    int32_t wx = 180 + (idx % 4) * 46;
    int32_t wy = 56  + (idx % 3) * 28;
    if (wx + ww > sw - 20) wx = sw - ww - 20;
    if (wy + wh > sh - 100) wy = 52;

    create_app_window(app_id, wx, wy, ww, wh);
}

static void on_dock_app_cb(lv_event_t* e) {
    AppIconId id = (AppIconId)(intptr_t)lv_event_get_user_data(e);
    if ((int)id < 0 || (int)id >= 9) return;
    if (g_drawer_panel) lv_obj_add_flag(g_drawer_panel, LV_OBJ_FLAG_HIDDEN);
    if (g_qs_panel) lv_obj_add_flag(g_qs_panel, LV_OBJ_FLAG_HIDDEN);
    CosWindow& w = g_wins[(int)id];
    if (w.frame && !lv_obj_has_flag(w.frame, LV_OBJ_FLAG_HIDDEN)) {
        /* If already front-most, focus; otherwise bring to front */
        lv_obj_move_foreground(w.frame);
        return;
    }
    open_or_focus_app(id);
}

static void on_toggle_drawer_cb(lv_event_t* e) {
    (void)e;
    if (!g_drawer_panel) return;
    if (lv_obj_has_flag(g_drawer_panel, LV_OBJ_FLAG_HIDDEN)) {
        if (g_qs_panel) lv_obj_add_flag(g_qs_panel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(g_drawer_panel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(g_drawer_panel);
    } else {
        lv_obj_add_flag(g_drawer_panel, LV_OBJ_FLAG_HIDDEN);
    }
}

static void on_toggle_qs_cb(lv_event_t* e) {
    (void)e;
    if (!g_qs_panel) return;
    if (lv_obj_has_flag(g_qs_panel, LV_OBJ_FLAG_HIDDEN)) {
        if (g_drawer_panel) lv_obj_add_flag(g_drawer_panel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(g_qs_panel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(g_qs_panel);
    } else {
        lv_obj_add_flag(g_qs_panel, LV_OBJ_FLAG_HIDDEN);
    }
}

static void on_qs_dark_cb(lv_event_t* e) {
    lv_obj_t* sw = (lv_obj_t*)lv_event_get_target(e);
    g_theme.dark_mode = lv_obj_has_state(sw, LV_STATE_CHECKED);
    cos_svg::rebuild_wallpaper(cos_lvgl::screen_w(), cos_lvgl::screen_h(),
                               g_theme.wallpaper_idx, g_theme.dark_mode);
    refresh_theme();
}

static void on_qs_vol_cb(lv_event_t* e) {
    lv_obj_t* sl = (lv_obj_t*)lv_event_get_target(e);
    speaker_set_volume((int)lv_slider_get_value(sl));
}

static void on_qs_reboot_cb(lv_event_t* e)   { (void)e; system_reboot(); }
static void on_qs_poweroff_cb(lv_event_t* e) { (void)e; system_poweroff(); }

static void clock_timer_cb(lv_timer_t* t) {
    (void)t;
    rtc_time_t rt;
    rtc_read(&rt);
    char cbuf[48];
    snprintf(cbuf, sizeof(cbuf), "%02u:%02u\n%02u/%02u/%04u",
             rt.hour, rt.minute, rt.month, rt.day, rt.year);
    if (g_clock_lbl) lv_label_set_text(g_clock_lbl, cbuf);
}

void refresh_theme() {
    cos_svg::rebuild_wallpaper(cos_lvgl::screen_w(), cos_lvgl::screen_h(),
                               g_theme.wallpaper_idx, g_theme.dark_mode);
    if (g_wp_img) {
        lv_image_set_src(g_wp_img, cos_svg::wallpaper_img());
        lv_obj_invalidate(g_wp_img);
    }
    if (g_dock_pill) {
        lv_obj_set_style_bg_color(g_dock_pill, lv_color_hex(0xE9F1FA), 0);
        lv_obj_set_style_border_color(g_dock_pill, lv_color_hex(0xD6DFE9), 0);
    }
    if (g_qs_panel) {
        lv_obj_set_style_bg_color(g_qs_panel, lv_color_hex(0xF5F8FC), 0);
    }
    if (g_drawer_panel) {
        lv_obj_set_style_bg_color(g_drawer_panel, lv_color_hex(0xF5F8FC), 0);
    }

    for (int i = 0; i < 9; i++) {
        style_window_frame(g_wins[i]);
    }
    cos_apps::restyle_material_you();
    cos_apps::restyle_firefox();
    cos_apps::restyle_settings();
    cos_apps::restyle_files();
    update_dock_indicators();
}

static void add_windows_mark(lv_obj_t* parent, int x, int y, int size, uint32_t rgb) {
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
        lv_obj_set_style_bg_color(square, lv_color_hex(rgb), 0);
        lv_obj_set_style_bg_opa(square, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(square, 0, 0);
        lv_obj_set_style_radius(square, 1, 0);
        lv_obj_set_style_pad_all(square, 0, 0);
        lv_obj_remove_flag(square, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_remove_flag(square, LV_OBJ_FLAG_SCROLLABLE);
    }
}

static const char* shell_text(const char* ru, const char* en) {
    return g_theme.russian_ui ? ru : en;
}

void init(int sw, int sh) {
    cos_lvgl::init_hal(sw, sh);
    const cos_lvgl::Fonts& f = cos_lvgl::fonts();

    /* Start with the blue, flowing wallpaper used by the Windows-inspired shell. */
    cos_svg::rebuild_wallpaper(sw, sh, g_theme.wallpaper_idx, g_theme.dark_mode);

    g_desk_scr = lv_obj_create(nullptr);
    lv_obj_remove_flag(g_desk_scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(g_desk_scr, 0, 0);
    lv_obj_set_style_border_width(g_desk_scr, 0, 0);

    g_wp_img = lv_image_create(g_desk_scr);
    lv_image_set_src(g_wp_img, cos_svg::wallpaper_img());
    lv_obj_set_pos(g_wp_img, 0, 0);

    /* Familiar desktop shortcuts down the left edge. */
    struct DeskIcon { AppIconId id; const char* ru; const char* en; };
    static const DeskIcon desktop_icons[4] = {
        {ICON_FILES,    "Файлы",         "Files"},
        {ICON_BROWSER,  "Firefox",       "Firefox"},
        {ICON_TERMINAL, "Терминал",      "Terminal"},
        {ICON_SETTINGS, "Параметры",     "Settings"}
    };
    for (int i = 0; i < 4; i++) {
        lv_obj_t* tile = lv_button_create(g_desk_scr);
        lv_obj_set_pos(tile, 18, 24 + i * 104);
        lv_obj_set_size(tile, 94, 94);
        lv_obj_set_style_radius(tile, 12, 0);
        lv_obj_set_style_bg_color(tile, lv_color_hex(0x102A49), 0);
        lv_obj_set_style_bg_opa(tile, LV_OPA_20, 0);
        lv_obj_set_style_border_width(tile, 0, 0);
        lv_obj_set_style_shadow_width(tile, 0, 0);
        lv_obj_set_style_pad_all(tile, 4, 0);
        lv_obj_set_flex_flow(tile, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(tile, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(tile, 3, 0);
        lv_obj_add_event_cb(tile, on_dock_app_cb, LV_EVENT_CLICKED,
                            (void*)(intptr_t)desktop_icons[i].id);

        lv_obj_t* icon = lv_image_create(tile);
        lv_image_set_src(icon, cos_svg::app_icon_40(desktop_icons[i].id));
        lv_obj_t* label = lv_label_create(tile);
        lv_label_set_text(label, g_theme.russian_ui ? desktop_icons[i].ru : desktop_icons[i].en);
        lv_obj_set_width(label, 84);
        lv_obj_set_style_text_font(label, f.reg_12, 0);
        lv_obj_set_style_text_color(label, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    }

    /* Windows and app content live underneath the taskbar, Start menu and tray. */
    g_win_layer = lv_obj_create(g_desk_scr);
    lv_obj_set_pos(g_win_layer, 0, 0);
    lv_obj_set_size(g_win_layer, sw, sh);
    lv_obj_set_style_bg_opa(g_win_layer, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(g_win_layer, 0, 0);
    lv_obj_set_style_pad_all(g_win_layer, 0, 0);
    lv_obj_remove_flag(g_win_layer, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(g_win_layer, LV_OBJ_FLAG_SCROLLABLE);

    /* Full-width, centered Windows 11-inspired taskbar. */
    g_dock_pill = lv_obj_create(g_desk_scr);
    lv_obj_set_pos(g_dock_pill, 0, sh - 68);
    lv_obj_set_size(g_dock_pill, sw, 68);
    lv_obj_set_style_radius(g_dock_pill, 0, 0);
    lv_obj_set_style_bg_color(g_dock_pill, lv_color_hex(0xE9F1FA), 0);
    lv_obj_set_style_bg_opa(g_dock_pill, LV_OPA_90, 0);
    lv_obj_set_style_border_width(g_dock_pill, 1, 0);
    lv_obj_set_style_border_color(g_dock_pill, lv_color_hex(0xD6DFE9), 0);
    lv_obj_set_style_shadow_width(g_dock_pill, 10, 0);
    lv_obj_set_style_shadow_opa(g_dock_pill, LV_OPA_20, 0);
    lv_obj_set_style_pad_all(g_dock_pill, 0, 0);
    lv_obj_remove_flag(g_dock_pill, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* task_center = lv_obj_create(g_dock_pill);
    lv_obj_set_size(task_center, LV_SIZE_CONTENT, 56);
    lv_obj_align(task_center, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_opa(task_center, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(task_center, 0, 0);
    lv_obj_set_style_pad_all(task_center, 0, 0);
    lv_obj_set_flex_flow(task_center, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(task_center, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(task_center, 7, 0);
    lv_obj_remove_flag(task_center, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* start_button = lv_button_create(task_center);
    lv_obj_set_size(start_button, 46, 46);
    lv_obj_set_style_radius(start_button, 12, 0);
    lv_obj_set_style_bg_color(start_button, lv_color_hex(0xD9EAFB), 0);
    lv_obj_set_style_shadow_width(start_button, 0, 0);
    lv_obj_set_style_pad_all(start_button, 0, 0);
    lv_obj_add_event_cb(start_button, on_toggle_drawer_cb, LV_EVENT_CLICKED, nullptr);
    add_windows_mark(start_button, 11, 11, 24, 0x1673D1);

    const int search_width = sw < 900 ? 100 : (sw < 1250 ? 126 : 150);
    lv_obj_t* search_button = lv_button_create(task_center);
    lv_obj_set_size(search_button, search_width, 40);
    lv_obj_set_style_radius(search_button, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(search_button, lv_color_hex(0xF8FAFD), 0);
    lv_obj_set_style_border_color(search_button, lv_color_hex(0xD2DCE8), 0);
    lv_obj_set_style_border_width(search_button, 1, 0);
    lv_obj_set_style_shadow_width(search_button, 0, 0);
    lv_obj_add_event_cb(search_button, on_toggle_drawer_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* search_text = lv_label_create(search_button);
    lv_label_set_text(search_text, shell_text("Поиск", "Search"));
    lv_obj_set_style_text_font(search_text, f.reg_14, 0);
    lv_obj_set_style_text_color(search_text, lv_color_hex(0x5C6B7E), 0);
    lv_obj_center(search_text);

    static const AppIconId dock_order[8] = {
        ICON_MATERIAL_YOU, ICON_BROWSER, ICON_FILES, ICON_TERMINAL,
        ICON_EDITOR, ICON_SYSMON, ICON_APPCENTER, ICON_SETTINGS
    };
    const int dock_count = sw < 900 ? 4 : (sw < 1250 ? 6 : 8);
    for (int i = 0; i < dock_count; i++) {
        AppIconId aid = dock_order[i];
        lv_obj_t* slot = lv_button_create(task_center);
        lv_obj_set_size(slot, 46, 52);
        lv_obj_set_style_radius(slot, 10, 0);
        lv_obj_set_style_bg_opa(slot, LV_OPA_TRANSP, 0);
        lv_obj_set_style_shadow_width(slot, 0, 0);
        lv_obj_set_style_pad_all(slot, 2, 0);
        lv_obj_set_flex_flow(slot, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(slot, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(slot, 1, 0);
        lv_obj_add_event_cb(slot, on_dock_app_cb, LV_EVENT_CLICKED, (void*)(intptr_t)aid);

        lv_obj_t* icon = lv_image_create(slot);
        lv_image_set_src(icon, cos_svg::app_icon_40(aid));
        lv_image_set_scale(icon, 224);

        lv_obj_t* dot = lv_obj_create(slot);
        lv_obj_set_size(dot, 12, 3);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(dot, mcol(g_theme.md_primary()), 0);
        lv_obj_set_style_border_width(dot, 0, 0);
        lv_obj_add_flag(dot, LV_OBJ_FLAG_HIDDEN);
        g_dock_dots[(int)aid] = dot;
    }

    lv_obj_t* tray_button = lv_button_create(g_dock_pill);
    lv_obj_set_size(tray_button, 178, 58);
    lv_obj_align(tray_button, LV_ALIGN_RIGHT_MID, -8, 0);
    lv_obj_set_style_radius(tray_button, 10, 0);
    lv_obj_set_style_bg_opa(tray_button, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(tray_button, 0, 0);
    lv_obj_set_style_pad_all(tray_button, 2, 0);
    lv_obj_add_event_cb(tray_button, on_toggle_qs_cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t* tray_symbols = lv_label_create(tray_button);
    lv_label_set_text(tray_symbols, LV_SYMBOL_WIFI "  " LV_SYMBOL_VOLUME_MAX);
    lv_obj_set_style_text_font(tray_symbols, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(tray_symbols, lv_color_hex(0x34465C), 0);
    lv_obj_align(tray_symbols, LV_ALIGN_LEFT_MID, 4, 0);

    g_clock_lbl = lv_label_create(tray_button);
    lv_label_set_text(g_clock_lbl, "12:00\n01/01/2026");
    lv_obj_set_width(g_clock_lbl, 104);
    lv_obj_set_height(g_clock_lbl, 46);
    lv_obj_set_style_text_font(g_clock_lbl, f.reg_12, 0);
    lv_obj_set_style_text_color(g_clock_lbl, lv_color_hex(0x26374A), 0);
    lv_obj_set_style_text_align(g_clock_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(g_clock_lbl, LV_ALIGN_RIGHT_MID, -2, 0);

    /* Compact system tray flyout, opened from the right edge of the taskbar. */
    g_qs_panel = lv_obj_create(g_desk_scr);
    lv_obj_set_size(g_qs_panel, 330, LV_SIZE_CONTENT);
    lv_obj_align(g_qs_panel, LV_ALIGN_BOTTOM_RIGHT, -14, -76);
    lv_obj_set_style_radius(g_qs_panel, 18, 0);
    lv_obj_set_style_bg_color(g_qs_panel, lv_color_hex(0xF5F8FC), 0);
    lv_obj_set_style_bg_opa(g_qs_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_qs_panel, 1, 0);
    lv_obj_set_style_border_color(g_qs_panel, lv_color_hex(0xD6DFE9), 0);
    lv_obj_set_style_shadow_width(g_qs_panel, 24, 0);
    lv_obj_set_style_shadow_opa(g_qs_panel, LV_OPA_30, 0);
    lv_obj_set_style_pad_all(g_qs_panel, 18, 0);
    lv_obj_set_flex_flow(g_qs_panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(g_qs_panel, 12, 0);
    lv_obj_add_flag(g_qs_panel, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t* qsh = lv_label_create(g_qs_panel);
    lv_label_set_text(qsh, shell_text("Быстрые настройки", "Quick settings"));
    lv_obj_set_style_text_font(qsh, f.med_18, 0);
    lv_obj_set_style_text_color(qsh, lv_color_hex(0x1F3045), 0);

    lv_obj_t* qdrow = lv_obj_create(g_qs_panel);
    lv_obj_set_size(qdrow, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(qdrow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(qdrow, 0, 0);
    lv_obj_set_style_pad_all(qdrow, 0, 0);
    lv_obj_set_flex_flow(qdrow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(qdrow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t* qdl = lv_label_create(qdrow);
    lv_label_set_text(qdl, shell_text("Тёмная тема", "Dark mode"));
    lv_obj_set_style_text_font(qdl, f.reg_15, 0);
    lv_obj_set_style_text_color(qdl, lv_color_hex(0x26374A), 0);
    lv_obj_t* qsw = lv_switch_create(qdrow);
    if (g_theme.dark_mode) lv_obj_add_state(qsw, LV_STATE_CHECKED);
    lv_obj_add_event_cb(qsw, on_qs_dark_cb, LV_EVENT_VALUE_CHANGED, nullptr);

    lv_obj_t* vsl = lv_slider_create(g_qs_panel);
    lv_obj_set_width(vsl, lv_pct(100));
    lv_slider_set_range(vsl, 0, 100);
    lv_slider_set_value(vsl, speaker_get_volume(), LV_ANIM_OFF);
    lv_obj_add_event_cb(vsl, on_qs_vol_cb, LV_EVENT_VALUE_CHANGED, nullptr);

    lv_obj_t* prow = lv_obj_create(g_qs_panel);
    lv_obj_set_size(prow, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(prow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(prow, 0, 0);
    lv_obj_set_style_pad_all(prow, 0, 0);
    lv_obj_set_flex_flow(prow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(prow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* reboot = lv_button_create(prow);
    lv_obj_set_style_radius(reboot, 9, 0);
    lv_obj_add_event_cb(reboot, on_qs_reboot_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* reboot_label = lv_label_create(reboot);
    lv_label_set_text(reboot_label, shell_text(LV_SYMBOL_REFRESH "  Перезагрузить",
                                               LV_SYMBOL_REFRESH "  Restart"));
    lv_obj_set_style_text_font(reboot_label, &lv_font_montserrat_14, 0);

    lv_obj_t* power = lv_button_create(prow);
    lv_obj_set_style_radius(power, 9, 0);
    lv_obj_set_style_bg_color(power, lv_color_hex(0xB3261E), 0);
    lv_obj_add_event_cb(power, on_qs_poweroff_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* power_label = lv_label_create(power);
    lv_label_set_text(power_label, shell_text(LV_SYMBOL_POWER "  Выключить",
                                              LV_SYMBOL_POWER "  Shut down"));
    lv_obj_set_style_text_font(power_label, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(power_label, lv_color_hex(0xFFFFFF), 0);

    /* Start menu: a searchable-looking header, pinned apps and session controls. */
    const int start_w = (sw - 32) < 660 ? (sw - 32) : 660;
    const int start_h = (sh - 96) < 500 ? (sh - 96) : 500;
    g_drawer_panel = lv_obj_create(g_desk_scr);
    lv_obj_set_size(g_drawer_panel, start_w, start_h);
    lv_obj_align(g_drawer_panel, LV_ALIGN_BOTTOM_MID, 0, -76);
    lv_obj_set_style_radius(g_drawer_panel, 22, 0);
    lv_obj_set_style_bg_color(g_drawer_panel, lv_color_hex(0xF5F8FC), 0);
    lv_obj_set_style_bg_opa(g_drawer_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_drawer_panel, 1, 0);
    lv_obj_set_style_border_color(g_drawer_panel, lv_color_hex(0xD6DFE9), 0);
    lv_obj_set_style_shadow_width(g_drawer_panel, 28, 0);
    lv_obj_set_style_shadow_opa(g_drawer_panel, LV_OPA_30, 0);
    lv_obj_set_style_pad_all(g_drawer_panel, 20, 0);
    lv_obj_set_style_pad_row(g_drawer_panel, 10, 0);
    lv_obj_set_flex_flow(g_drawer_panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(g_drawer_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g_drawer_panel, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t* start_title = lv_label_create(g_drawer_panel);
    lv_label_set_text(start_title, shell_text("Закреплено", "Pinned"));
    lv_obj_set_style_text_font(start_title, f.med_18, 0);
    lv_obj_set_style_text_color(start_title, lv_color_hex(0x1F3045), 0);

    lv_obj_t* start_search = lv_button_create(g_drawer_panel);
    lv_obj_set_size(start_search, start_w - 44, 38);
    lv_obj_set_style_radius(start_search, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(start_search, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_color(start_search, lv_color_hex(0xD6DFE9), 0);
    lv_obj_set_style_border_width(start_search, 1, 0);
    lv_obj_set_style_shadow_width(start_search, 0, 0);
    lv_obj_t* start_search_label = lv_label_create(start_search);
    lv_label_set_text(start_search_label, shell_text("Поиск приложений и параметров",
                                                      "Search apps and settings"));
    lv_obj_set_style_text_font(start_search_label, f.reg_14, 0);
    lv_obj_set_style_text_color(start_search_label, lv_color_hex(0x6B7888), 0);
    lv_obj_center(start_search_label);

    lv_obj_t* app_grid = lv_obj_create(g_drawer_panel);
    lv_obj_set_size(app_grid, start_w - 44, start_h - 168);
    lv_obj_set_style_bg_opa(app_grid, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(app_grid, 0, 0);
    lv_obj_set_style_pad_all(app_grid, 0, 0);
    lv_obj_set_style_pad_column(app_grid, 8, 0);
    lv_obj_set_style_pad_row(app_grid, 8, 0);
    lv_obj_set_flex_flow(app_grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(app_grid, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_remove_flag(app_grid, LV_OBJ_FLAG_SCROLLABLE);

    const int cell_w = (start_w - 76) / 3;
    for (int i = 0; i < 9; i++) {
        lv_obj_t* cell = lv_button_create(app_grid);
        lv_obj_set_size(cell, cell_w, 70);
        lv_obj_set_style_radius(cell, 12, 0);
        lv_obj_set_style_bg_color(cell, lv_color_hex(0xEAF1F8), 0);
        lv_obj_set_style_shadow_width(cell, 0, 0);
        lv_obj_set_style_border_width(cell, 0, 0);
        lv_obj_set_style_pad_hor(cell, 8, 0);
        lv_obj_set_style_pad_ver(cell, 6, 0);
        lv_obj_set_flex_flow(cell, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(cell, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(cell, 8, 0);
        lv_obj_add_event_cb(cell, on_dock_app_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);

        lv_obj_t* icon = lv_image_create(cell);
        lv_image_set_src(icon, cos_svg::app_icon_40((AppIconId)i));
        lv_image_set_scale(icon, 205);

        lv_obj_t* label = lv_label_create(cell);
        lv_label_set_text(label, app_title((AppIconId)i));
        lv_obj_set_width(label, cell_w - 64);
        lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_font(label, f.reg_12, 0);
        lv_obj_set_style_text_color(label, lv_color_hex(0x25364A), 0);
    }

    lv_obj_t* footer = lv_obj_create(g_drawer_panel);
    lv_obj_set_size(footer, start_w - 44, 42);
    lv_obj_set_style_bg_opa(footer, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(footer, 0, 0);
    lv_obj_set_style_pad_all(footer, 0, 0);
    lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(footer, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t* user_label = lv_label_create(footer);
    lv_label_set_text(user_label, shell_text("Локальный профиль", "Local profile"));
    lv_obj_set_style_text_font(user_label, f.med_13, 0);
    lv_obj_set_style_text_color(user_label, lv_color_hex(0x33465D), 0);
    lv_obj_t* power_menu = lv_button_create(footer);
    lv_obj_set_size(power_menu, 42, 38);
    lv_obj_set_style_radius(power_menu, 10, 0);
    lv_obj_set_style_bg_color(power_menu, lv_color_hex(0xE4EBF3), 0);
    lv_obj_add_event_cb(power_menu, on_qs_poweroff_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* power_menu_icon = lv_label_create(power_menu);
    lv_label_set_text(power_menu_icon, LV_SYMBOL_POWER);
    lv_obj_set_style_text_font(power_menu_icon, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(power_menu_icon, lv_color_hex(0x33465D), 0);
    lv_obj_center(power_menu_icon);

    /* Keep the built-in showcase and Firefox available on first desktop entry. */
    const int32_t left_x = 132;
    const int32_t win_y = 28;
    const int32_t win_h = sh - 108;
    const int32_t usable_w = sw - left_x - 28;
    const int32_t my_w = usable_w * 38 / 100;
    const int32_t ff_w = usable_w - my_w - 14;
    create_app_window(ICON_MATERIAL_YOU, left_x, win_y, my_w, win_h);
    create_app_window(ICON_BROWSER, left_x + my_w + 14, win_y, ff_w, win_h);

    lv_screen_load_anim(g_desk_scr, LV_SCREEN_LOAD_ANIM_NONE, 0, 0, true);
    clock_timer_cb(nullptr);
    lv_timer_create(clock_timer_cb, 1000, nullptr);
}

void run_loop() {
    while (true) {
        network_poll();
        cos_lvgl::poll_scroll_wheel();
        lv_timer_handler();
        __asm__ volatile("hlt");
    }
}

} // namespace cos_desktop
