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
    0,     /* wallpaper_idx */
    42,    /* dock_icon_size */
    false, /* dock_autohide */
    false, /* night_light */
    true,  /* show_desktop_icons */
    false, /* russian_ui */
    0      /* active_workspace */
};

namespace cos_desktop {

static inline lv_color_t mcol(uint32_t c) {
    return lv_color_hex(c & 0xFFFFFFU);
}

static lv_obj_t* g_desk_scr      = nullptr;
static lv_obj_t* g_wp_img        = nullptr;
static lv_obj_t* g_status_bar    = nullptr;
static lv_obj_t* g_clock_lbl     = nullptr;
static lv_obj_t* g_glance_clock  = nullptr;
static lv_obj_t* g_glance_sub    = nullptr;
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
    if (ny < 38) ny = 38;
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
        lv_obj_set_pos(w->frame, 12, 42);
        lv_obj_set_size(w->frame, sw - 24, sh - 128);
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
        lv_obj_set_style_bg_color(w.titlebar, mcol(g_theme.md_surface_container_high()), 0);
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
    lv_obj_set_style_radius(frame, 22, 0);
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

    struct WBtn { const char* sym; uint32_t col; lv_event_cb_t cb; };
    WBtn wbs[3] = {
        {LV_SYMBOL_MINUS,    0xF5A623, on_win_min_cb},
        {LV_SYMBOL_NEW_LINE, 0x2ECC71, on_win_max_cb},
        {LV_SYMBOL_CLOSE,    0xE5484D, on_win_close_cb}
    };
    for (int i = 0; i < 3; i++) {
        lv_obj_t* b = lv_button_create(tright);
        lv_obj_set_size(b, 26, 26);
        lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(b, lv_color_hex(wbs[i].col), 0);
        lv_obj_set_style_shadow_width(b, 0, 0);
        lv_obj_set_style_pad_all(b, 0, 0);
        lv_obj_add_event_cb(b, wbs[i].cb, LV_EVENT_CLICKED, &win);

        lv_obj_t* l = lv_label_create(b);
        lv_label_set_text(l, wbs[i].sym);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(l, lv_color_hex(0xFFFFFF), 0);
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
    if ((int)app_id < 0 || (int)app_id >= 9) return;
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
    char cbuf[64];
    snprintf(cbuf, sizeof(cbuf), "%02u:%02u:%02u  •  %04u-%02u-%02u",
             rt.hour, rt.minute, rt.second, rt.year, rt.month, rt.day);
    if (g_clock_lbl) lv_label_set_text(g_clock_lbl, cbuf);

    char gbuf[16];
    snprintf(gbuf, sizeof(gbuf), "%02u:%02u", rt.hour, rt.minute);
    if (g_glance_clock) lv_label_set_text(g_glance_clock, gbuf);
}

void refresh_theme() {
    cos_svg::rebuild_wallpaper(cos_lvgl::screen_w(), cos_lvgl::screen_h(),
                               g_theme.wallpaper_idx, g_theme.dark_mode);
    if (g_wp_img) {
        lv_image_set_src(g_wp_img, cos_svg::wallpaper_img());
        lv_obj_invalidate(g_wp_img);
    }
    if (g_dock_pill) {
        lv_obj_set_style_bg_color(g_dock_pill, mcol(g_theme.md_surface_container_high()), 0);
        lv_obj_set_style_border_color(g_dock_pill, mcol(g_theme.md_outline_variant()), 0);
    }
    if (g_qs_panel) {
        lv_obj_set_style_bg_color(g_qs_panel, mcol(g_theme.md_surface_container_high()), 0);
    }
    if (g_drawer_panel) {
        lv_obj_set_style_bg_color(g_drawer_panel, mcol(g_theme.md_surface_container_high()), 0);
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

void init(int sw, int sh) {
    cos_lvgl::init_hal(sw, sh);
    const cos_lvgl::Fonts& f = cos_lvgl::fonts();

    g_desk_scr = lv_obj_create(nullptr);
    lv_obj_remove_flag(g_desk_scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(g_desk_scr, 0, 0);
    lv_obj_set_style_border_width(g_desk_scr, 0, 0);

    /* 1. PlutoVG Silk Wallpaper Image */
    g_wp_img = lv_image_create(g_desk_scr);
    lv_image_set_src(g_wp_img, cos_svg::wallpaper_img());
    lv_obj_set_pos(g_wp_img, 0, 0);

    /* 2. Home Screen At-a-Glance Widget + Desktop Shortcuts (Left Column) */
    lv_obj_t* home_col = lv_obj_create(g_desk_scr);
    lv_obj_set_pos(home_col, 24, 54);
    lv_obj_set_size(home_col, 215, sh - 150);
    lv_obj_set_style_bg_opa(home_col, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(home_col, 0, 0);
    lv_obj_set_style_pad_all(home_col, 4, 0);
    lv_obj_set_flex_flow(home_col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(home_col, 14, 0);
    lv_obj_remove_flag(home_col, LV_OBJ_FLAG_SCROLLABLE);

    /* Android At-a-Glance Card */
    lv_obj_t* glance = lv_obj_create(home_col);
    lv_obj_set_size(glance, 204, LV_SIZE_CONTENT);
    lv_obj_set_style_radius(glance, 22, 0);
    lv_obj_set_style_bg_color(glance, lv_color_hex(0x1D192B), 0);
    lv_obj_set_style_bg_opa(glance, LV_OPA_60, 0);
    lv_obj_set_style_border_width(glance, 1, 0);
    lv_obj_set_style_border_color(glance, lv_color_hex(0xD0BCFF), 0);
    lv_obj_set_style_border_opa(glance, LV_OPA_40, 0);
    lv_obj_set_style_pad_all(glance, 16, 0);
    lv_obj_set_flex_flow(glance, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(glance, 4, 0);
    lv_obj_remove_flag(glance, LV_OBJ_FLAG_SCROLLABLE);

    g_glance_clock = lv_label_create(glance);
    lv_label_set_text(g_glance_clock, "12:00");
    lv_obj_set_style_text_font(g_glance_clock, f.med_34, 0);
    lv_obj_set_style_text_color(g_glance_clock, lv_color_hex(0xFFFFFF), 0);

    g_glance_sub = lv_label_create(glance);
    lv_label_set_text(g_glance_sub, "Material You • LVGL 9.6\nPlutoVG 1.3 SVG Engine");
    lv_obj_set_style_text_font(g_glance_sub, f.reg_12, 0);
    lv_obj_set_style_text_color(g_glance_sub, lv_color_hex(0xEADDFF), 0);

    /* Desktop Shortcut Tiles */
    struct DeskIcon { AppIconId id; const char* title; bool folder; };
    static const DeskIcon dicons[4] = {
        {ICON_FILES,        "Home Files",      true},
        {ICON_BROWSER,      "Mozilla Firefox", false},
        {ICON_MATERIAL_YOU, "My App (MD3)",    false},
        {ICON_TERMINAL,     "Terminal",        false}
    };
    for (int i = 0; i < 4; i++) {
        lv_obj_t* tile = lv_button_create(home_col);
        lv_obj_set_size(tile, 204, 58);
        lv_obj_set_style_radius(tile, 18, 0);
        lv_obj_set_style_bg_color(tile, lv_color_hex(0x1D192B), 0);
        lv_obj_set_style_bg_opa(tile, LV_OPA_50, 0);
        lv_obj_set_style_shadow_width(tile, 0, 0);
        lv_obj_set_flex_flow(tile, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(tile, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(tile, 12, 0);
        lv_obj_add_event_cb(tile, on_dock_app_cb, LV_EVENT_CLICKED, (void*)(intptr_t)dicons[i].id);

        lv_obj_t* ic = lv_image_create(tile);
        lv_image_set_src(ic, dicons[i].folder
                             ? cos_svg::folder_icon_44(true)
                             : cos_svg::app_icon_40(dicons[i].id));

        lv_obj_t* tl = lv_label_create(tile);
        lv_label_set_text(tl, dicons[i].title);
        lv_obj_set_style_text_font(tl, f.med_13, 0);
        lv_obj_set_style_text_color(tl, lv_color_hex(0xFFFFFF), 0);
    }

    /* 3. Window Manager Layer */
    g_win_layer = lv_obj_create(g_desk_scr);
    lv_obj_set_pos(g_win_layer, 0, 0);
    lv_obj_set_size(g_win_layer, sw, sh);
    lv_obj_set_style_bg_opa(g_win_layer, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(g_win_layer, 0, 0);
    lv_obj_set_style_pad_all(g_win_layer, 0, 0);
    lv_obj_remove_flag(g_win_layer, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(g_win_layer, LV_OBJ_FLAG_SCROLLABLE);

    /* 4. Android Top Status Bar */
    g_status_bar = lv_obj_create(g_desk_scr);
    lv_obj_set_pos(g_status_bar, 0, 0);
    lv_obj_set_size(g_status_bar, sw, 36);
    lv_obj_set_style_radius(g_status_bar, 0, 0);
    lv_obj_set_style_bg_color(g_status_bar, lv_color_hex(0x121017), 0);
    lv_obj_set_style_bg_opa(g_status_bar, LV_OPA_80, 0);
    lv_obj_set_style_border_width(g_status_bar, 0, 0);
    lv_obj_set_style_pad_hor(g_status_bar, 18, 0);
    lv_obj_set_flex_flow(g_status_bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_status_bar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(g_status_bar, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* sbrand = lv_label_create(g_status_bar);
    lv_label_set_text(sbrand, "C_OS 25.10  •  LVGL v9.6.0 + PlutoVG 1.3.3  •  Bare-Metal x86");
    lv_obj_set_style_text_font(sbrand, f.med_13, 0);
    lv_obj_set_style_text_color(sbrand, lv_color_hex(0xF3EDF7), 0);

    g_clock_lbl = lv_label_create(g_status_bar);
    lv_label_set_text(g_clock_lbl, "12:00:00");
    lv_obj_set_style_text_font(g_clock_lbl, f.med_13, 0);
    lv_obj_set_style_text_color(g_clock_lbl, lv_color_hex(0xFFFFFF), 0);

    lv_obj_t* qs_btn = lv_button_create(g_status_bar);
    lv_obj_set_height(qs_btn, 26);
    lv_obj_set_style_radius(qs_btn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(qs_btn, lv_color_hex(0x6750A4), 0);
    lv_obj_set_style_shadow_width(qs_btn, 0, 0);
    lv_obj_set_style_pad_hor(qs_btn, 12, 0);
    lv_obj_add_event_cb(qs_btn, on_toggle_qs_cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t* qsl = lv_label_create(qs_btn);
    lv_label_set_text(qsl, LV_SYMBOL_WIFI "  " LV_SYMBOL_VOLUME_MAX "  " LV_SYMBOL_BATTERY_FULL "  Quick Settings");
    lv_obj_set_style_text_font(qsl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(qsl, lv_color_hex(0xFFFFFF), 0);

    /* 5. Floating Material You Capsule Taskbar / Dock */
    g_dock_pill = lv_obj_create(g_desk_scr);
    lv_obj_set_size(g_dock_pill, LV_SIZE_CONTENT, 68);
    lv_obj_align(g_dock_pill, LV_ALIGN_BOTTOM_MID, 0, -12);
    lv_obj_set_style_radius(g_dock_pill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(g_dock_pill, mcol(g_theme.md_surface_container_high()), 0);
    lv_obj_set_style_bg_opa(g_dock_pill, LV_OPA_90, 0);
    lv_obj_set_style_border_width(g_dock_pill, 1, 0);
    lv_obj_set_style_border_color(g_dock_pill, mcol(g_theme.md_outline_variant()), 0);
    lv_obj_set_style_shadow_width(g_dock_pill, 22, 0);
    lv_obj_set_style_shadow_opa(g_dock_pill, LV_OPA_30, 0);
    lv_obj_set_style_pad_hor(g_dock_pill, 18, 0);
    lv_obj_set_style_pad_ver(g_dock_pill, 6, 0);
    lv_obj_set_flex_flow(g_dock_pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_dock_pill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g_dock_pill, 10, 0);
    lv_obj_remove_flag(g_dock_pill, LV_OBJ_FLAG_SCROLLABLE);

    /* App Drawer Launcher Circle */
    lv_obj_t* drw_btn = lv_button_create(g_dock_pill);
    lv_obj_set_size(drw_btn, 46, 46);
    lv_obj_set_style_radius(drw_btn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(drw_btn, mcol(g_theme.md_primary_container()), 0);
    lv_obj_set_style_shadow_width(drw_btn, 0, 0);
    lv_obj_add_event_cb(drw_btn, on_toggle_drawer_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* drwl = lv_label_create(drw_btn);
    lv_label_set_text(drwl, LV_SYMBOL_LIST);
    lv_obj_set_style_text_font(drwl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(drwl, mcol(g_theme.md_on_primary_container()), 0);
    lv_obj_center(drwl);

    static const AppIconId dock_order[8] = {
        ICON_MATERIAL_YOU, ICON_BROWSER, ICON_FILES, ICON_TERMINAL,
        ICON_EDITOR, ICON_SYSMON, ICON_APPCENTER, ICON_SETTINGS
    };
    for (int i = 0; i < 8; i++) {
        AppIconId aid = dock_order[i];
        lv_obj_t* slot = lv_button_create(g_dock_pill);
        lv_obj_set_size(slot, 52, 54);
        lv_obj_set_style_radius(slot, 16, 0);
        lv_obj_set_style_bg_opa(slot, LV_OPA_TRANSP, 0);
        lv_obj_set_style_shadow_width(slot, 0, 0);
        lv_obj_set_style_pad_all(slot, 2, 0);
        lv_obj_set_flex_flow(slot, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(slot, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(slot, 3, 0);
        lv_obj_add_event_cb(slot, on_dock_app_cb, LV_EVENT_CLICKED, (void*)(intptr_t)aid);

        lv_obj_t* ic = lv_image_create(slot);
        lv_image_set_src(ic, cos_svg::app_icon_40(aid));

        lv_obj_t* dot = lv_obj_create(slot);
        lv_obj_set_size(dot, 14, 4);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(dot, mcol(g_theme.md_primary()), 0);
        lv_obj_set_style_border_width(dot, 0, 0);
        lv_obj_add_flag(dot, LV_OBJ_FLAG_HIDDEN);
        g_dock_dots[(int)aid] = dot;
    }

    /* 6. Quick Settings Shade (Hidden by default) */
    g_qs_panel = lv_obj_create(g_desk_scr);
    lv_obj_set_size(g_qs_panel, 340, LV_SIZE_CONTENT);
    lv_obj_align(g_qs_panel, LV_ALIGN_TOP_RIGHT, -16, 44);
    lv_obj_set_style_radius(g_qs_panel, 24, 0);
    lv_obj_set_style_bg_color(g_qs_panel, mcol(g_theme.md_surface_container_high()), 0);
    lv_obj_set_style_pad_all(g_qs_panel, 18, 0);
    lv_obj_set_flex_flow(g_qs_panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(g_qs_panel, 12, 0);
    lv_obj_add_flag(g_qs_panel, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t* qsh = lv_label_create(g_qs_panel);
    lv_label_set_text(qsh, "Quick Settings");
    lv_obj_set_style_text_font(qsh, f.med_18, 0);

    lv_obj_t* qdrow = lv_obj_create(g_qs_panel);
    lv_obj_set_size(qdrow, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(qdrow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(qdrow, 0, 0);
    lv_obj_set_style_pad_all(qdrow, 0, 0);
    lv_obj_set_flex_flow(qdrow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(qdrow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t* qdl = lv_label_create(qdrow);
    lv_label_set_text(qdl, "Dark Mode");
    lv_obj_set_style_text_font(qdl, f.reg_15, 0);
    lv_obj_t* qsw = lv_switch_create(qdrow);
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

    lv_obj_t* rb = lv_button_create(prow);
    lv_obj_set_style_radius(rb, LV_RADIUS_CIRCLE, 0);
    lv_obj_add_event_cb(rb, on_qs_reboot_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* rbl = lv_label_create(rb);
    lv_label_set_text(rbl, LV_SYMBOL_REFRESH " Reboot");
    lv_obj_set_style_text_font(rbl, &lv_font_montserrat_14, 0);

    lv_obj_t* pb = lv_button_create(prow);
    lv_obj_set_style_radius(pb, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(pb, lv_color_hex(0xB3261E), 0);
    lv_obj_add_event_cb(pb, on_qs_poweroff_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* pbl = lv_label_create(pb);
    lv_label_set_text(pbl, LV_SYMBOL_POWER " Shut Down");
    lv_obj_set_style_text_font(pbl, &lv_font_montserrat_14, 0);

    /* 7. All-Apps Launcher Drawer (Hidden by default) */
    g_drawer_panel = lv_obj_create(g_desk_scr);
    lv_obj_set_size(g_drawer_panel, 520, 360);
    lv_obj_align(g_drawer_panel, LV_ALIGN_BOTTOM_MID, 0, -92);
    lv_obj_set_style_radius(g_drawer_panel, 28, 0);
    lv_obj_set_style_bg_color(g_drawer_panel, mcol(g_theme.md_surface_container_high()), 0);
    lv_obj_set_style_pad_all(g_drawer_panel, 22, 0);
    lv_obj_set_flex_flow(g_drawer_panel, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(g_drawer_panel, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(g_drawer_panel, 14, 0);
    lv_obj_set_style_pad_column(g_drawer_panel, 14, 0);
    lv_obj_add_flag(g_drawer_panel, LV_OBJ_FLAG_HIDDEN);

    for (int i = 0; i < 9; i++) {
        lv_obj_t* cell = lv_button_create(g_drawer_panel);
        lv_obj_set_size(cell, 145, 92);
        lv_obj_set_style_radius(cell, 18, 0);
        lv_obj_set_style_bg_color(cell, mcol(g_theme.md_surface_container()), 0);
        lv_obj_set_style_shadow_width(cell, 0, 0);
        lv_obj_set_flex_flow(cell, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(cell, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(cell, 6, 0);
        lv_obj_add_event_cb(cell, on_dock_app_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);

        lv_obj_t* ic = lv_image_create(cell);
        lv_image_set_src(ic, cos_svg::app_icon_40((AppIconId)i));

        lv_obj_t* cl = lv_label_create(cell);
        lv_label_set_text(cl, app_title((AppIconId)i));
        lv_obj_set_style_text_font(cl, f.reg_12, 0);
        lv_obj_set_style_text_color(cl, mcol(g_theme.md_on_surface()), 0);
    }

    /* 8. Open Material You ("My App") + Built-in Mozilla Firefox side-by-side on boot! */
    int32_t left_x = 252;
    int32_t win_y  = 50;
    int32_t win_h  = sh - 144;
    int32_t my_w   = (sw - left_x - 36) * 38 / 100;
    int32_t ff_w   = (sw - left_x - 36) - my_w - 16;

    create_app_window(ICON_MATERIAL_YOU, left_x, win_y, my_w, win_h);
    create_app_window(ICON_BROWSER,      left_x + my_w + 16, win_y, ff_w, win_h);

    /* Activate Desktop Screen & start 1 Hz RTC Clock timer */
    lv_screen_load(g_desk_scr);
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
