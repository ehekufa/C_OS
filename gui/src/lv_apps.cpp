#include "cos_lvgl.hpp"
#include "desktop.hpp"
#include "vfs.h"
#include "storage.h"
#include "cxe_format.h"
#include "pmm.h"
#include "pci.h"
#include "vbe.h"
#include "rtc.h"
#include "pit.h"
#include "speaker.h"
#include "string.h"
#include "stdio.h"

namespace cos_apps {

static inline lv_color_t mcol(uint32_t c) {
    return lv_color_hex(c & 0xFFFFFFU);
}

static void on_focus_ta_cb(lv_event_t* e) {
    cos_lvgl::focus_textarea((lv_obj_t*)lv_event_get_target(e));
}

static lv_obj_t* make_c_os_card(lv_obj_t* parent) {
    lv_obj_t* c = lv_obj_create(parent);
    lv_obj_set_width(c, lv_pct(100));
    lv_obj_set_height(c, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(c, mcol(g_theme.surface_raised()), 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(c, 6, 0);
    lv_obj_set_style_border_width(c, 1, 0);
    lv_obj_set_style_border_color(c, mcol(g_theme.outline_soft()), 0);
    lv_obj_set_style_pad_all(c, 18, 0);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(c, 10, 0);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    return c;
}

static lv_obj_t* make_c_os_button(lv_obj_t* parent, const char* txt, int variant /*0=accent,1=selected,2=quiet*/,
                             lv_event_cb_t cb, void* ud) {
    const cos_lvgl::Fonts& f = cos_lvgl::fonts();
    lv_obj_t* b = lv_button_create(parent);
    lv_obj_set_style_radius(b, 5, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_pad_hor(b, 18, 0);
    lv_obj_set_style_pad_ver(b, 9, 0);

    uint32_t fg = g_theme.on_accent();
    if (variant == 0) {
        lv_obj_set_style_bg_color(b, mcol(g_theme.accent_color()), 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(b, 0, 0);
        fg = g_theme.on_accent();
    } else if (variant == 1) {
        lv_obj_set_style_bg_color(b, mcol(g_theme.selection()), 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(b, 0, 0);
        fg = g_theme.on_selection();
    } else {
        lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_border_color(b, mcol(g_theme.outline()), 0);
        fg = g_theme.accent_color();
    }
    if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, ud);

    lv_obj_t* l = lv_label_create(b);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_font(l, f.med_13, 0);
    lv_obj_set_style_text_color(l, mcol(fg), 0);
    return b;
}

/* =========================================================================
 * 1. C_OS WORKSPACE SHOWCASE (native C_OS visual language)
 * ========================================================================= */
struct MyAppState {
    lv_obj_t* root;
    bool      chips[3];
    bool      notif_on;
    int       progress;
    int       active_nav;
    int       contact_count;
    bool      dialog_open;
    char      snack_msg[96];
};
static MyAppState g_my = { nullptr, {true, false, true}, true, 72, 0, 3, false, "" };

static void render_my_app();

static void on_my_chip_cb(lv_event_t* e) {
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    g_my.chips[i] = !g_my.chips[i];
    render_my_app();
}

static void on_my_dark_sw_cb(lv_event_t* e) {
    lv_obj_t* sw = (lv_obj_t*)lv_event_get_target(e);
    g_theme.dark_mode = lv_obj_has_state(sw, LV_STATE_CHECKED);
    cos_desktop::refresh_theme();
}

static void on_my_notif_sw_cb(lv_event_t* e) {
    lv_obj_t* sw = (lv_obj_t*)lv_event_get_target(e);
    g_my.notif_on = lv_obj_has_state(sw, LV_STATE_CHECKED);
    snprintf(g_my.snack_msg, sizeof(g_my.snack_msg),
             g_my.notif_on ? "Notifications enabled" : "Notifications muted");
    render_my_app();
}

static void on_my_prog_step_cb(lv_event_t* e) {
    int delta = (int)(intptr_t)lv_event_get_user_data(e);
    if (delta == 0) g_my.progress = 20;
    else {
        g_my.progress += delta;
        if (g_my.progress > 100) g_my.progress = 15;
    }
    render_my_app();
}

static void on_my_dialog_cb(lv_event_t* e) {
    g_my.dialog_open = ((intptr_t)lv_event_get_user_data(e) != 0);
    render_my_app();
}

static void on_my_fab_cb(lv_event_t* e) {
    (void)e;
    if (g_my.contact_count < 6) g_my.contact_count++;
    snprintf(g_my.snack_msg, sizeof(g_my.snack_msg),
             "Added team member #%d to C_OS workspace", g_my.contact_count);
    render_my_app();
}

static void on_my_snack_cb(lv_event_t* e) {
    (void)e;
    snprintf(g_my.snack_msg, sizeof(g_my.snack_msg),
             "C_OS workspace controls rendered by LVGL v9.6.0 + PlutoVG!");
    render_my_app();
}

static void on_my_nav_cb(lv_event_t* e) {
    g_my.active_nav = (int)(intptr_t)lv_event_get_user_data(e);
    render_my_app();
}

static void on_my_open_ff_cb(lv_event_t* e) {
    (void)e;
    cos_desktop::open_or_focus_app(ICON_BROWSER);
}

static void render_my_app() {
    if (!g_my.root) return;
    lv_obj_clean(g_my.root);

    const cos_lvgl::Fonts& f = cos_lvgl::fonts();
    bool ru = g_theme.russian_ui;

    lv_obj_set_style_bg_color(g_my.root, mcol(g_theme.surface_color()), 0);
    lv_obj_set_style_bg_opa(g_my.root, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(g_my.root, 0, 0);
    lv_obj_set_style_pad_row(g_my.root, 0, 0);
    lv_obj_set_flex_flow(g_my.root, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(g_my.root, LV_OBJ_FLAG_SCROLLABLE);

    /* Top App Bar */
    lv_obj_t* top = lv_obj_create(g_my.root);
    lv_obj_set_size(top, lv_pct(100), 54);
    lv_obj_set_style_bg_color(top, mcol(g_theme.surface_raised()), 0);
    lv_obj_set_style_radius(top, 0, 0);
    lv_obj_set_style_border_width(top, 0, 0);
    lv_obj_set_style_pad_hor(top, 20, 0);
    lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(top, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* ttl = lv_label_create(top);
    lv_label_set_text(ttl, ru ? "Витрина C_OS" : "C_OS Showcase");
    lv_obj_set_style_text_font(ttl, f.med_18, 0);
    lv_obj_set_style_text_color(ttl, mcol(g_theme.text_color()), 0);

    lv_obj_t* av = lv_obj_create(top);
    lv_obj_set_size(av, 34, 34);
    lv_obj_set_style_radius(av, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(av, mcol(g_theme.accent_tint()), 0);
    lv_obj_set_style_border_width(av, 0, 0);
    lv_obj_remove_flag(av, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t* avl = lv_label_create(av);
    lv_label_set_text(avl, "A");
    lv_obj_set_style_text_font(avl, f.med_15, 0);
    lv_obj_set_style_text_color(avl, mcol(g_theme.on_accent_tint()), 0);
    lv_obj_center(avl);

    /* Scrollable Body */
    lv_obj_t* body = lv_obj_create(g_my.root);
    lv_obj_set_width(body, lv_pct(100));
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_style_bg_opa(body, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(body, 0, 0);
    lv_obj_set_style_pad_all(body, 18, 0);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(body, 14, 0);

    /* Search Pill */
    lv_obj_t* sbar = lv_textarea_create(body);
    lv_textarea_set_one_line(sbar, true);
    lv_textarea_set_placeholder_text(sbar, ru ? "Поиск элементов C_OS..." : "Search C_OS components...");
    lv_obj_set_width(sbar, lv_pct(100));
    lv_obj_set_style_radius(sbar, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(sbar, mcol(g_theme.surface_high()), 0);
    lv_obj_set_style_border_width(sbar, 0, 0);
    lv_obj_set_style_pad_hor(sbar, 18, 0);
    lv_obj_set_style_pad_ver(sbar, 10, 0);
    lv_obj_set_style_text_font(sbar, f.reg_14, 0);
    lv_obj_set_style_text_color(sbar, mcol(g_theme.text_color()), 0);
    lv_obj_add_event_cb(sbar, on_focus_ta_cb, LV_EVENT_CLICKED, nullptr);

    /* Filter Chips Row */
    lv_obj_t* crow = lv_obj_create(body);
    lv_obj_set_size(crow, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(crow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(crow, 0, 0);
    lv_obj_set_style_pad_all(crow, 0, 0);
    lv_obj_set_flex_flow(crow, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(crow, 10, 0);
    lv_obj_remove_flag(crow, LV_OBJ_FLAG_SCROLLABLE);

    static const char* chip_en[3] = {"Design", "LVGL 9.6", "PlutoVG"};
    static const char* chip_ru[3] = {"Дизайн", "LVGL 9.6", "PlutoVG"};
    for (int i = 0; i < 3; i++) {
        bool sel = g_my.chips[i];
        char lbl_buf[40];
        snprintf(lbl_buf, sizeof(lbl_buf), "%s%s", sel ? LV_SYMBOL_OK " " : "", ru ? chip_ru[i] : chip_en[i]);
        make_c_os_button(crow, lbl_buf, sel ? 1 : 2, on_my_chip_cb, (void*)(intptr_t)i);
    }

    /* Hero Featured Card */
    lv_obj_t* hero = make_c_os_card(body);
    lv_obj_set_style_bg_color(hero, mcol(g_theme.accent_tint()), 0);
    lv_obj_set_style_border_width(hero, 0, 0);

    lv_obj_t* hh = lv_label_create(hero);
    lv_label_set_text(hh, ru ? "Система C_OS" : "C_OS  •  Palette and controls");
    lv_obj_set_style_text_font(hh, f.med_22, 0);
    lv_obj_set_style_text_color(hh, mcol(g_theme.on_accent_tint()), 0);

    lv_obj_t* hp = lv_label_create(hero);
    lv_obj_set_width(hp, lv_pct(100));
    lv_label_set_long_mode(hp, LV_LABEL_LONG_WRAP);
    lv_label_set_text(hp, ru
        ? "Настоящие векторные кнопки, переключатели, прогресс-бары и шрифты Ubuntu TTF на базе готовой библиотеки LVGL 9.6 + PlutoVG."
        : "True anti-aliased vector buttons, switches, progress indicators, and Ubuntu TrueType typography powered by LVGL v9.6.0 + PlutoVG.");
    lv_obj_set_style_text_font(hp, f.reg_14, 0);
    lv_obj_set_style_text_color(hp, mcol(g_theme.on_accent_tint()), 0);

    lv_obj_t* hbtns = lv_obj_create(hero);
    lv_obj_set_size(hbtns, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(hbtns, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(hbtns, 0, 0);
    lv_obj_set_style_pad_all(hbtns, 0, 0);
    lv_obj_set_flex_flow(hbtns, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(hbtns, 10, 0);
    make_c_os_button(hbtns, ru ? "Диалог" : "Open Dialog", 0, on_my_dialog_cb, (void*)1);
    make_c_os_button(hbtns, "Mozilla Firefox", 1, on_my_open_ff_cb, nullptr);
    make_c_os_button(hbtns, "System notice", 2, on_my_snack_cb, nullptr);

    /* Controls Card: Dark Mode Switch + Notifications Switch + Linear Progress */
    lv_obj_t* ctrl = make_c_os_card(body);

    /* Row 1: Dark Theme Switch */
    lv_obj_t* r1 = lv_obj_create(ctrl);
    lv_obj_set_size(r1, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(r1, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(r1, 0, 0);
    lv_obj_set_style_pad_all(r1, 0, 0);
    lv_obj_set_flex_flow(r1, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r1, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* r1l = lv_label_create(r1);
    lv_label_set_text(r1l, ru ? "Тёмная тема ОС (Dark Mode)" : "System Dark Theme");
    lv_obj_set_style_text_font(r1l, f.med_15, 0);
    lv_obj_set_style_text_color(r1l, mcol(g_theme.text_color()), 0);

    lv_obj_t* sw_dark = lv_switch_create(r1);
    lv_obj_set_size(sw_dark, 50, 28);
    if (g_theme.dark_mode) lv_obj_add_state(sw_dark, LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(sw_dark, mcol(g_theme.accent_color()), (int)LV_PART_INDICATOR | (int)LV_STATE_CHECKED);
    lv_obj_add_event_cb(sw_dark, on_my_dark_sw_cb, LV_EVENT_VALUE_CHANGED, nullptr);

    /* Row 2: Notifications Switch */
    lv_obj_t* r2 = lv_obj_create(ctrl);
    lv_obj_set_size(r2, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(r2, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(r2, 0, 0);
    lv_obj_set_style_pad_all(r2, 0, 0);
    lv_obj_set_flex_flow(r2, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r2, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* r2l = lv_label_create(r2);
    lv_label_set_text(r2l, ru ? "Мгновенные уведомления" : "Push Notifications");
    lv_obj_set_style_text_font(r2l, f.med_15, 0);
    lv_obj_set_style_text_color(r2l, mcol(g_theme.text_color()), 0);

    lv_obj_t* sw_ntf = lv_switch_create(r2);
    lv_obj_set_size(sw_ntf, 50, 28);
    if (g_my.notif_on) lv_obj_add_state(sw_ntf, LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(sw_ntf, mcol(g_theme.accent_color()), (int)LV_PART_INDICATOR | (int)LV_STATE_CHECKED);
    lv_obj_add_event_cb(sw_ntf, on_my_notif_sw_cb, LV_EVENT_VALUE_CHANGED, nullptr);

    /* Row 3: Progress Bar */
    char ptxt[64];
    snprintf(ptxt, sizeof(ptxt), "%s: %d%%", ru ? "Синхронизация облака" : "Project Sync Progress", g_my.progress);
    lv_obj_t* plbl = lv_label_create(ctrl);
    lv_label_set_text(plbl, ptxt);
    lv_obj_set_style_text_font(plbl, f.reg_14, 0);
    lv_obj_set_style_text_color(plbl, mcol(g_theme.muted_text()), 0);

    lv_obj_t* pbar = lv_bar_create(ctrl);
    lv_obj_set_size(pbar, lv_pct(100), 8);
    lv_bar_set_range(pbar, 0, 100);
    lv_bar_set_value(pbar, g_my.progress, LV_ANIM_OFF);
    lv_obj_set_style_radius(pbar, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_radius(pbar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(pbar, mcol(g_theme.surface_highest()), 0);
    lv_obj_set_style_bg_color(pbar, mcol(g_theme.accent_color()), LV_PART_INDICATOR);

    lv_obj_t* pbtns = lv_obj_create(ctrl);
    lv_obj_set_size(pbtns, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(pbtns, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(pbtns, 0, 0);
    lv_obj_set_style_pad_all(pbtns, 0, 0);
    lv_obj_set_flex_flow(pbtns, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(pbtns, 8, 0);
    make_c_os_button(pbtns, "+15%", 1, on_my_prog_step_cb, (void*)15);
    make_c_os_button(pbtns, "Reset", 2, on_my_prog_step_cb, (void*)0);

    /* Team Contacts List + FAB */
    lv_obj_t* clist = make_c_os_card(body);
    lv_obj_t* chdr = lv_obj_create(clist);
    lv_obj_set_size(chdr, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(chdr, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(chdr, 0, 0);
    lv_obj_set_style_pad_all(chdr, 0, 0);
    lv_obj_set_flex_flow(chdr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(chdr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* ctl = lv_label_create(chdr);
    lv_label_set_text(ctl, ru ? "Команда C_OS" : "Workspace Collaborators");
    lv_obj_set_style_text_font(ctl, f.med_18, 0);
    lv_obj_set_style_text_color(ctl, mcol(g_theme.text_color()), 0);

    make_c_os_button(chdr, "+ Add Member", 0, on_my_fab_cb, nullptr);

    static const char* names[6] = {
        "Alex Morgan  —  C_OS UI Contributor",
        "Maria Ivanova  —  Bare-Metal x86 Kernel Architect",
        "Dmitry Volkov  —  LVGL 9.6 & PlutoVG Graphics Engineer",
        "Elena Smirnova  —  Mozilla Firefox Embedded Port",
        "Liam Chen  —  TrueType Typography & Localization",
        "Sofia Petrova  —  GitHub Actions CI Release"
    };
    for (int i = 0; i < g_my.contact_count && i < 6; i++) {
        lv_obj_t* item = lv_label_create(clist);
        lv_label_set_text(item, names[i]);
        lv_obj_set_style_text_font(item, f.reg_14, 0);
        lv_obj_set_style_text_color(item, mcol(g_theme.muted_text()), 0);
    }

    if (g_my.dialog_open) {
        lv_obj_t* dlg = make_c_os_card(body);
        lv_obj_set_style_bg_color(dlg, mcol(g_theme.surface_highest()), 0);
        lv_obj_t* dh = lv_label_create(dlg);
        lv_label_set_text(dh, "C_OS Dialog  •  LVGL v9.6.0");
        lv_obj_set_style_text_font(dh, f.med_18, 0);
        lv_obj_set_style_text_color(dh, mcol(g_theme.text_color()), 0);

        lv_obj_t* dp = lv_label_create(dlg);
        lv_obj_set_width(dp, lv_pct(100));
        lv_label_set_long_mode(dp, LV_LABEL_LONG_WRAP);
        lv_label_set_text(dp, "All rounded corners, pills, switches, and glyphs are rendered natively by LVGL 9.6 software AA!");
        lv_obj_set_style_text_font(dp, f.reg_14, 0);
        lv_obj_set_style_text_color(dp, mcol(g_theme.muted_text()), 0);

        make_c_os_button(dlg, "Close Dialog", 0, on_my_dialog_cb, (void*)0);
    }

    if (g_my.snack_msg[0]) {
        lv_obj_t* sn = make_c_os_card(body);
        lv_obj_set_style_bg_color(sn, lv_color_hex(0x322F35), 0);
        lv_obj_set_style_pad_all(sn, 12, 0);
        lv_obj_t* sl = lv_label_create(sn);
        lv_label_set_text(sl, g_my.snack_msg);
        lv_obj_set_style_text_font(sl, f.reg_14, 0);
        lv_obj_set_style_text_color(sl, lv_color_hex(0xF5EFF7), 0);
    }

    /* Bottom Navigation Bar (Home / Explore / Profile) */
    lv_obj_t* bnav = lv_obj_create(g_my.root);
    lv_obj_set_size(bnav, lv_pct(100), 58);
    lv_obj_set_style_bg_color(bnav, mcol(g_theme.surface_raised()), 0);
    lv_obj_set_style_radius(bnav, 0, 0);
    lv_obj_set_style_border_width(bnav, 0, 0);
    lv_obj_set_flex_flow(bnav, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bnav, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(bnav, LV_OBJ_FLAG_SCROLLABLE);

    static const char* nav_en[3] = {LV_SYMBOL_HOME "  Home", LV_SYMBOL_EYE_OPEN "  Explore", LV_SYMBOL_SETTINGS "  Profile"};
    for (int i = 0; i < 3; i++) {
        make_c_os_button(bnav, nav_en[i], (g_my.active_nav == i) ? 1 : 2, on_my_nav_cb, (void*)(intptr_t)i);
    }
}

void build_showcase(lv_obj_t* content_root) {
    g_my.root = content_root;
    render_my_app();
}

void restyle_showcase() {
    render_my_app();
}

/* =========================================================================
 * 2. SETTINGS APP (C_OS Palette, Dark Mode, Wallpaper, Language)
 * ========================================================================= */
static lv_obj_t* g_settings_root = nullptr;
static void render_settings();

static void on_set_accent_cb(lv_event_t* e) {
    g_theme.accent_idx = (int)(intptr_t)lv_event_get_user_data(e);
    cos_desktop::refresh_theme();
}

static void on_set_wp_cb(lv_event_t* e) {
    g_theme.wallpaper_idx = (int)(intptr_t)lv_event_get_user_data(e);
    cos_desktop::refresh_theme();
}

static void on_set_lang_cb(lv_event_t* e) {
    g_theme.russian_ui = ((intptr_t)lv_event_get_user_data(e) != 0);
    cos_desktop::refresh_theme();
    cos_desktop::save_language_preference();
}

static void render_settings() {
    if (!g_settings_root) return;
    lv_obj_clean(g_settings_root);

    const cos_lvgl::Fonts& f = cos_lvgl::fonts();
    bool ru = g_theme.russian_ui;

    lv_obj_set_style_bg_color(g_settings_root, mcol(g_theme.surface_color()), 0);
    lv_obj_set_style_pad_all(g_settings_root, 18, 0);
    lv_obj_set_flex_flow(g_settings_root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(g_settings_root, 14, 0);

    /* Card 1: Appearance & Dark Mode */
    lv_obj_t* c1 = make_c_os_card(g_settings_root);
    lv_obj_t* c1h = lv_label_create(c1);
    lv_label_set_text(c1h, ru ? "Оформление C_OS" : "Wallpaper & Style");
    lv_obj_set_style_text_font(c1h, f.med_18, 0);
    lv_obj_set_style_text_color(c1h, mcol(g_theme.text_color()), 0);

    lv_obj_t* drow = lv_obj_create(c1);
    lv_obj_set_size(drow, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(drow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(drow, 0, 0);
    lv_obj_set_style_pad_all(drow, 0, 0);
    lv_obj_set_flex_flow(drow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(drow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* dl = lv_label_create(drow);
    lv_label_set_text(dl, ru ? "Тёмный режим (Dark Theme)" : "Dark Theme");
    lv_obj_set_style_text_font(dl, f.reg_15, 0);
    lv_obj_set_style_text_color(dl, mcol(g_theme.text_color()), 0);

    lv_obj_t* sw = lv_switch_create(drow);
    lv_obj_set_size(sw, 50, 28);
    if (g_theme.dark_mode) lv_obj_add_state(sw, LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(sw, mcol(g_theme.accent_color()), (int)LV_PART_INDICATOR | (int)LV_STATE_CHECKED);
    lv_obj_add_event_cb(sw, on_my_dark_sw_cb, LV_EVENT_VALUE_CHANGED, nullptr);

    /* Eight C_OS accent swatches */
    lv_obj_t* sw_row = lv_obj_create(c1);
    lv_obj_set_size(sw_row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(sw_row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(sw_row, 0, 0);
    lv_obj_set_style_pad_all(sw_row, 0, 0);
    lv_obj_set_flex_flow(sw_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(sw_row, 12, 0);
    lv_obj_remove_flag(sw_row, LV_OBJ_FLAG_SCROLLABLE);

    for (int i = 0; i < ACCENT_COUNT; i++) {
        lv_obj_t* dot = lv_button_create(sw_row);
        lv_obj_set_size(dot, 38, 38);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(dot, mcol(g_theme.accent_swatch(i)), 0);
        lv_obj_set_style_border_width(dot, (g_theme.accent_idx == i) ? 3 : 0, 0);
        lv_obj_set_style_border_color(dot, mcol(g_theme.text_color()), 0);
        lv_obj_set_style_shadow_width(dot, 0, 0);
        lv_obj_add_event_cb(dot, on_set_accent_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);
    }

    /* Wallpaper Presets */
    lv_obj_t* wprow = lv_obj_create(c1);
    lv_obj_set_size(wprow, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(wprow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(wprow, 0, 0);
    lv_obj_set_style_pad_all(wprow, 0, 0);
    lv_obj_set_flex_flow(wprow, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(wprow, 10, 0);
    lv_obj_set_style_pad_row(wprow, 8, 0);

    static const char* wp_names[5] = {"C_OS Prism", "Pink Orbit", "Violet Lift", "C_OS Orbit", "C_OS Gradient"};
    for (int i = 0; i < 5; i++) {
        make_c_os_button(wprow, wp_names[i], (g_theme.wallpaper_idx == i) ? 0 : 1, on_set_wp_cb, (void*)(intptr_t)i);
    }

    /* Card 2: Language (English / Русский) */
    lv_obj_t* c2 = make_c_os_card(g_settings_root);
    lv_obj_t* c2h = lv_label_create(c2);
    lv_label_set_text(c2h, ru ? "Язык интерфейса (Ubuntu TrueType UTF-8)" : "System Language (Ubuntu TrueType UTF-8)");
    lv_obj_set_style_text_font(c2h, f.med_18, 0);
    lv_obj_set_style_text_color(c2h, mcol(g_theme.text_color()), 0);

    lv_obj_t* lrow = lv_obj_create(c2);
    lv_obj_set_size(lrow, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(lrow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(lrow, 0, 0);
    lv_obj_set_style_pad_all(lrow, 0, 0);
    lv_obj_set_flex_flow(lrow, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(lrow, 10, 0);
    make_c_os_button(lrow, "English", !ru ? 0 : 2, on_set_lang_cb, (void*)0);
    make_c_os_button(lrow, "Русский", ru ? 0 : 2, on_set_lang_cb, (void*)1);

    /* Card 3: System Info */
    const vbe_mode_t* vm = vbe_get_mode();
    lv_obj_t* c3 = make_c_os_card(g_settings_root);
    char abt[320];
    snprintf(abt, sizeof(abt),
        "C_OS 1.0 (Bare-Metal x86, No Linux Kernel)\n"
        "GUI Engine:  LVGL v9.6.0 + TinyTTF + PlutoVG v1.3.3 SVG\n"
        "Display:     %ux%ux%u Linear Framebuffer\n"
        "Browser:     Mozilla Firefox Built-In",
        vm ? vm->width : 0, vm ? vm->height : 0, vm ? vm->bpp : 0);
    lv_obj_t* al = lv_label_create(c3);
    lv_label_set_text(al, abt);
    lv_obj_set_style_text_font(al, f.mono_14, 0);
    lv_obj_set_style_text_color(al, mcol(g_theme.muted_text()), 0);

    const ata_drive_t* storage_drive = storage_get_drive();
    char storage_line[192];
    snprintf(storage_line, sizeof(storage_line), "%s: %s | %s | generation %u",
             ru ? "Хранилище" : "Storage",
             storage_state_string(storage_get_state()),
             storage_drive && storage_drive->model[0] ? storage_drive->model
                 : (ru ? "нет ATA-диска" : "no ATA drive"),
             storage_get_generation());
    lv_obj_t* storage_label = lv_label_create(c3);
    lv_label_set_text(storage_label, storage_line);
    lv_label_set_long_mode(storage_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(storage_label, f.reg_14, 0);
    lv_obj_set_style_text_color(storage_label, mcol(g_theme.muted_text()), 0);
}

void build_settings(lv_obj_t* content_root) { g_settings_root = content_root; render_settings(); }
void restyle_settings()                     { render_settings(); }

/* =========================================================================
 * 3. FILES APP (RAMFS Explorer)
 * ========================================================================= */
static lv_obj_t* g_files_root = nullptr;
static int       g_files_cwd  = 0;
static void render_files();

static void show_binary_file_info(const vfs_node_t* node) {
    char message[256];
    const bool russian = g_theme.russian_ui;
    const uint8_t* bytes = (const uint8_t*)node->data;
    const bool has_cxe_magic = node->size >= 4 && bytes &&
        bytes[0] == CXE_MAGIC_0 && bytes[1] == CXE_MAGIC_1 &&
        bytes[2] == CXE_MAGIC_2 && bytes[3] == CXE_MAGIC_3;

    if (has_cxe_magic) {
        cxe_package_view_t package;
        cxe_status_t status = cxe_open(node->data, node->size, &package);
        if (status == CXE_STATUS_OK) {
            cxe_execution_target_t target = CXE_TARGET_UNKNOWN;
            status = cxe_manifest_target(&package, &target);
            if (status != CXE_STATUS_OK) {
                snprintf(message, sizeof(message),
                         russian ? "Манифест CXE некорректен или target не поддерживается (код %u)."
                                 : "CXE manifest is invalid or its target is unsupported (code %u).",
                         (unsigned)status);
            } else if (target == CXE_TARGET_NATIVE_I386) {
                snprintf(message, sizeof(message),
                         russian
                            ? "CXE v%u: native-i386; целостность и манифест проверены. Для явного запуска используйте Terminal: run-cxe <file.cxe>. SHA-256 не является подписью издателя."
                            : "CXE v%u: native-i386; integrity and manifest verified. To launch explicitly, use Terminal: run-cxe <file.cxe>. SHA-256 is not a publisher signature.",
                         (unsigned)package.version);
            } else {
                snprintf(message, sizeof(message),
                         russian
                            ? "CXE v%u проверен. APK/EXE остаются wrapped-only; автоматический запуск не выполняется."
                            : "CXE v%u verified. APK/EXE remain wrapped-only; files are never auto-launched.",
                         (unsigned)package.version);
            }
        } else {
            snprintf(message, sizeof(message),
                     russian ? "Пакет CXE не прошёл проверку заголовка/длин/SHA-256 (код %u)."
                             : "CXE header/length/SHA-256 validation failed (code %u).",
                     (unsigned)status);
        }
    } else {
        snprintf(message, sizeof(message),
                 russian ? "Это бинарный файл. Текстовый редактор его не открывает."
                         : "This is a binary file; the text editor will not open it.");
    }

    lv_obj_t* box = lv_msgbox_create(nullptr);
    lv_msgbox_add_title(box, russian ? "Бинарный файл" : "Binary file");
    lv_msgbox_add_text(box, message);
    lv_msgbox_add_close_button(box);
    lv_obj_center(box);
}

static void on_files_nav_cb(lv_event_t* e) {
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    const vfs_node_t* n = vfs_get_node(idx);
    if (!n) return;
    if (n->type == VFS_TYPE_DIR) {
        g_files_cwd = idx;
        render_files();
    } else if (n->type == VFS_TYPE_FILE) {
        if (n->flags & VFS_NODE_FLAG_BINARY) {
            show_binary_file_info(n);
            return;
        }
        char full[128];
        vfs_get_path(idx, full, sizeof(full));
        if (strstr(n->name, ".html")) {
            char url[160];
            snprintf(url, sizeof(url), "file://%s", full);
            cos_desktop::open_or_focus_app(ICON_BROWSER);
            firefox_navigate(url);
        } else {
            cos_desktop::open_or_focus_app(ICON_EDITOR);
            editor_open_file(full);
        }
    }
}

static void on_files_new_cb(lv_event_t* e) {
    (void)e;
    vfs_create_file(g_files_cwd, "note_lvgl.txt",
                    "Created inside C_OS LVGL v9.6 Files App!\nSmooth vector UI on bare-metal x86.\n");
    render_files();
}

static void render_files() {
    if (!g_files_root) return;
    lv_obj_clean(g_files_root);
    const cos_lvgl::Fonts& f = cos_lvgl::fonts();

    if (g_files_cwd == 0) {
        int home = vfs_resolve("/home/user", 0);
        if (home > 0) g_files_cwd = home;
    }

    lv_obj_set_style_bg_color(g_files_root, mcol(g_theme.surface_color()), 0);
    lv_obj_set_style_pad_all(g_files_root, 16, 0);
    lv_obj_set_flex_flow(g_files_root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(g_files_root, 12, 0);

    char path_buf[128];
    vfs_get_path(g_files_cwd, path_buf, sizeof(path_buf));

    lv_obj_t* bar = make_c_os_card(g_files_root);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(bar, 12, 0);

    const vfs_node_t* cur = vfs_get_node(g_files_cwd);
    if (cur && cur->parent >= 0 && g_files_cwd != 0) {
        make_c_os_button(bar, LV_SYMBOL_UP " Up", 1, on_files_nav_cb, (void*)(intptr_t)cur->parent);
    }

    lv_obj_t* pl = lv_label_create(bar);
    lv_label_set_text(pl, path_buf);
    lv_obj_set_style_text_font(pl, f.mono_14, 0);
    lv_obj_set_style_text_color(pl, mcol(g_theme.text_color()), 0);

    make_c_os_button(bar, "+ New File", 0, on_files_new_cb, nullptr);

    int children[64];
    int cnt = vfs_list_children(g_files_cwd, children, 64);
    for (int i = 0; i < cnt; i++) {
        const vfs_node_t* ch = vfs_get_node(children[i]);
        if (!ch) continue;
        lv_obj_t* row = lv_button_create(g_files_root);
        lv_obj_set_size(row, lv_pct(100), 48);
        lv_obj_set_style_radius(row, 14, 0);
        lv_obj_set_style_bg_color(row, mcol(g_theme.surface_raised()), 0);
        lv_obj_set_style_shadow_width(row, 0, 0);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_hor(row, 16, 0);
        lv_obj_add_event_cb(row, on_files_nav_cb, LV_EVENT_CLICKED, (void*)(intptr_t)children[i]);

        char name_line[96];
        snprintf(name_line, sizeof(name_line), "%s  %s",
                 (ch->type == VFS_TYPE_DIR) ? LV_SYMBOL_DIRECTORY : LV_SYMBOL_FILE, ch->name);
        lv_obj_t* nl = lv_label_create(row);
        lv_label_set_text(nl, name_line);
        lv_obj_set_style_text_font(nl, f.med_15, 0);
        lv_obj_set_style_text_color(nl, mcol(g_theme.text_color()), 0);

        char sz_line[64];
        if (ch->type == VFS_TYPE_DIR) {
            snprintf(sz_line, sizeof(sz_line), "Directory");
        } else if (ch->flags & VFS_NODE_FLAG_BINARY) {
            snprintf(sz_line, sizeof(sz_line),
                     g_theme.russian_ui ? "Бинарный файл · %u Б" : "Binary · %u B", ch->size);
        } else {
            snprintf(sz_line, sizeof(sz_line), "%u B", ch->size);
        }
        lv_obj_t* sl = lv_label_create(row);
        lv_label_set_text(sl, sz_line);
        lv_obj_set_style_text_font(sl, f.reg_12, 0);
        lv_obj_set_style_text_color(sl, mcol(g_theme.muted_text()), 0);
    }
}

void build_files(lv_obj_t* content_root) { g_files_root = content_root; render_files(); }
void restyle_files()                     { render_files(); }

/* =========================================================================
 * 4. TERMINAL APP (Interactive Bare-Metal Shell)
 * ========================================================================= */
static lv_obj_t* g_term_log = nullptr;
static lv_obj_t* g_term_in  = nullptr;

static void term_append(const char* s) {
    if (g_term_log) lv_textarea_add_text(g_term_log, s);
}

static void on_term_cmd_cb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_READY) return;
    const char* cmd = lv_textarea_get_text(g_term_in);
    while (*cmd == ' ') cmd++;

    char echo_line[160];
    snprintf(echo_line, sizeof(echo_line), "user@c-os:~$ %s\n", cmd);
    term_append(echo_line);

    if (strcmp(cmd, "help") == 0) {
        term_append("Commands: help, uname, lvgl, free, ls, lspci, storage, firefox, clear\n");
    } else if (strncmp(cmd, "uname", 5) == 0) {
        term_append("C_OS 1.0 x86_32 Bare-Metal (LVGL v9.6.0 + PlutoVG 1.3.3, No Linux)\n");
    } else if (strcmp(cmd, "lvgl") == 0) {
        term_append("LVGL v9.6.0 active | LV_USE_DRAW_SW=1 | LV_USE_TINY_TTF=1 | PlutoVG=1.3.3\n");
    } else if (strcmp(cmd, "free") == 0) {
        char mbuf[128];
        snprintf(mbuf, sizeof(mbuf), "Heap used: %u KB / %u KB\n",
                 memory_get_used_bytes() / 1024U, memory_get_heap_size_bytes() / 1024U);
        term_append(mbuf);
    } else if (strcmp(cmd, "storage") == 0) {
        const ata_drive_t* drive = storage_get_drive();
        char status[192];
        snprintf(status, sizeof(status), "Storage: %s | ATA: %s | %s | C_OSFS generation %u\n",
                 storage_state_string(storage_get_state()),
                 drive && drive->model[0] ? drive->model : "no ATA drive",
                 storage_can_persist() ? "write path available" : "RAM only",
                 storage_get_generation());
        term_append(status);
    } else if (strcmp(cmd, "ls") == 0) {
        int dir = vfs_resolve("/home/user", 0);
        int ch[32];
        int n = vfs_list_children(dir, ch, 32);
        for (int i = 0; i < n; i++) {
            const vfs_node_t* nd = vfs_get_node(ch[i]);
            if (nd) { term_append(nd->name); term_append("  "); }
        }
        term_append("\n");
    } else if (strcmp(cmd, "lspci") == 0) {
        int cnt = pci_get_device_count();
        for (int i = 0; i < cnt; i++) {
            const pci_device_t* d = pci_get_device(i);
            if (!d) continue;
            char pl[128];
            snprintf(pl, sizeof(pl), "%02x:%02x.%x [%04x:%04x] %s\n",
                     d->bus, d->slot, d->func, d->vendor_id, d->device_id,
                     pci_class_name(d->class_code, d->subclass));
            term_append(pl);
        }
    } else if (strncmp(cmd, "firefox", 7) == 0) {
        cos_desktop::open_or_focus_app(ICON_BROWSER);
        term_append("Launched Mozilla Firefox.\n");
    } else if (strcmp(cmd, "clear") == 0) {
        lv_textarea_set_text(g_term_log, "");
    } else if (cmd[0] != '\0') {
        term_append("Unknown command. Type 'help'.\n");
    }

    lv_textarea_set_text(g_term_in, "");
}

void build_terminal(lv_obj_t* content_root) {
    const cos_lvgl::Fonts& f = cos_lvgl::fonts();
    lv_obj_set_style_bg_color(content_root, lv_color_hex(0x13111C), 0);
    lv_obj_set_style_pad_all(content_root, 12, 0);
    lv_obj_set_flex_flow(content_root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(content_root, 8, 0);
    lv_obj_remove_flag(content_root, LV_OBJ_FLAG_SCROLLABLE);

    g_term_log = lv_textarea_create(content_root);
    lv_obj_set_width(g_term_log, lv_pct(100));
    lv_obj_set_flex_grow(g_term_log, 1);
    lv_obj_set_style_bg_color(g_term_log, lv_color_hex(0x191624), 0);
    lv_obj_set_style_border_width(g_term_log, 1, 0);
    lv_obj_set_style_border_color(g_term_log, lv_color_hex(0x36304A), 0);
    lv_obj_set_style_radius(g_term_log, 12, 0);
    lv_obj_set_style_text_font(g_term_log, f.mono_14, 0);
    lv_obj_set_style_text_color(g_term_log, lv_color_hex(0xE6E0F8), 0);
    lv_textarea_set_text(g_term_log,
        "C_OS 1.0 Bare-Metal Shell (LVGL v9.6.0 + TinyTTF Ubuntu Mono)\n"
        "Type 'help', 'lvgl', 'lspci', 'ls', 'free', or 'firefox' and press Enter.\n\n");

    g_term_in = lv_textarea_create(content_root);
    lv_textarea_set_one_line(g_term_in, true);
    lv_textarea_set_placeholder_text(g_term_in, "user@c-os:~$ enter command...");
    lv_obj_set_width(g_term_in, lv_pct(100));
    lv_obj_set_style_bg_color(g_term_in, lv_color_hex(0x221E30), 0);
    lv_obj_set_style_border_color(g_term_in, lv_color_hex(0x7542E5), 0);
    lv_obj_set_style_radius(g_term_in, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_text_font(g_term_in, f.mono_14, 0);
    lv_obj_set_style_text_color(g_term_in, lv_color_hex(0x7EE787), 0);
    lv_obj_add_event_cb(g_term_in, on_focus_ta_cb, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(g_term_in, on_term_cmd_cb, LV_EVENT_READY, nullptr);
}

void restyle_terminal() {}

/* =========================================================================
 * 5. TEXT EDITOR APP (Reads & Saves RAMFS + Live Preview in Firefox)
 * ========================================================================= */
static lv_obj_t* g_ed_ta     = nullptr;
static lv_obj_t* g_ed_status = nullptr;
static char      g_ed_path[128] = "/home/user/index.html";

static void set_editor_status(const char* english, const char* russian) {
    if (g_ed_status) lv_label_set_text(g_ed_status, g_theme.russian_ui ? russian : english);
}

static void on_ed_save_cb(lv_event_t* e) {
    (void)e;
    if (!g_ed_ta) return;
    const char* txt = lv_textarea_get_text(g_ed_ta);
    int idx = vfs_resolve(g_ed_path, 0);
    const vfs_node_t* node = vfs_get_node(idx);
    if (!node || node->type != VFS_TYPE_FILE) {
        set_editor_status("File not found", "Файл не найден");
        return;
    }
    if (node->flags & VFS_NODE_FLAG_BINARY) {
        set_editor_status("Binary files cannot be saved as text", "Бинарный файл нельзя сохранить как текст");
        return;
    }
    if (!vfs_write_file(idx, txt, (uint32_t)strlen(txt))) {
        set_editor_status("Save failed", "Не удалось сохранить");
    } else if (storage_can_persist() && vfs_sync()) {
        set_editor_status("Saved to persistent C_OSFS disk", "Сохранено на постоянный диск C_OSFS");
    } else if (storage_can_persist()) {
        set_editor_status("Saved in RAM; disk write failed", "Сохранено в ОЗУ; запись на диск не удалась");
    } else {
        (void)vfs_sync();
        set_editor_status("Saved to RAM only; no writable ATA disk", "Только ОЗУ: нет доступного диска ATA");
    }
}

static void on_ed_preview_ff_cb(lv_event_t* e) {
    on_ed_save_cb(e);
    char url[160];
    snprintf(url, sizeof(url), "file://%s", g_ed_path);
    cos_desktop::open_or_focus_app(ICON_BROWSER);
    firefox_navigate(url);
}

void editor_open_file(const char* path) {
    if (!path) return;
    strncpy(g_ed_path, path, sizeof(g_ed_path) - 1);
    g_ed_path[sizeof(g_ed_path) - 1] = '\0';
    int idx = vfs_resolve(g_ed_path, 0);
    const vfs_node_t* n = vfs_get_node(idx);
    const bool text_file = n && n->type == VFS_TYPE_FILE && n->data &&
        !(n->flags & VFS_NODE_FLAG_BINARY);

    if (g_ed_ta) lv_textarea_set_text(g_ed_ta, text_file ? n->data : "");
    if (n && (n->flags & VFS_NODE_FLAG_BINARY)) {
        set_editor_status("Binary files are not editable as text", "Бинарные файлы нельзя редактировать как текст");
    } else if (g_ed_status) {
        lv_label_set_text(g_ed_status, g_ed_path);
    }
}

void build_editor(lv_obj_t* content_root) {
    const cos_lvgl::Fonts& f = cos_lvgl::fonts();
    lv_obj_set_style_bg_color(content_root, mcol(g_theme.surface_color()), 0);
    lv_obj_set_style_pad_all(content_root, 14, 0);
    lv_obj_set_flex_flow(content_root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(content_root, 10, 0);
    lv_obj_remove_flag(content_root, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* tbar = lv_obj_create(content_root);
    lv_obj_set_size(tbar, lv_pct(100), 46);
    lv_obj_set_style_bg_color(tbar, mcol(g_theme.surface_raised()), 0);
    lv_obj_set_style_radius(tbar, 14, 0);
    lv_obj_set_style_border_width(tbar, 0, 0);
    lv_obj_set_style_pad_hor(tbar, 14, 0);
    lv_obj_set_flex_flow(tbar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tbar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(tbar, LV_OBJ_FLAG_SCROLLABLE);

    g_ed_status = lv_label_create(tbar);
    lv_label_set_text(g_ed_status, g_ed_path);
    lv_obj_set_style_text_font(g_ed_status, f.mono_14, 0);
    lv_obj_set_style_text_color(g_ed_status, mcol(g_theme.text_color()), 0);

    lv_obj_t* acts = lv_obj_create(tbar);
    lv_obj_set_size(acts, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(acts, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(acts, 0, 0);
    lv_obj_set_style_pad_all(acts, 0, 0);
    lv_obj_set_flex_flow(acts, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(acts, 8, 0);
    make_c_os_button(acts, LV_SYMBOL_SAVE " Save", 0, on_ed_save_cb, nullptr);
    make_c_os_button(acts, "Open in Firefox", 1, on_ed_preview_ff_cb, nullptr);

    g_ed_ta = lv_textarea_create(content_root);
    lv_obj_set_width(g_ed_ta, lv_pct(100));
    lv_obj_set_flex_grow(g_ed_ta, 1);
    lv_obj_set_style_bg_color(g_ed_ta, mcol(g_theme.surface_high()), 0);
    lv_obj_set_style_radius(g_ed_ta, 14, 0);
    lv_obj_set_style_text_font(g_ed_ta, f.mono_14, 0);
    lv_obj_set_style_text_color(g_ed_ta, mcol(g_theme.text_color()), 0);
    lv_obj_add_event_cb(g_ed_ta, on_focus_ta_cb, LV_EVENT_CLICKED, nullptr);

    editor_open_file(g_ed_path);
}

void restyle_editor() {}

/* =========================================================================
 * 6. SYSTEM MONITOR APP (Real LVGL lv_chart + Heap Bar + PCI Table)
 * ========================================================================= */
static lv_obj_t*          g_mon_chart = nullptr;
static lv_chart_series_t* g_mon_ser   = nullptr;
static lv_timer_t*        g_mon_tmr   = nullptr;

static void sysmon_timer_cb(lv_timer_t* t) {
    (void)t;
    if (!g_mon_chart || !g_mon_ser) return;
    uint32_t tk = pit_get_ticks();
    int32_t load = 14 + (int32_t)((tk / 137U) % 24U);
    lv_chart_set_next_value(g_mon_chart, g_mon_ser, load);
}

void build_sysmon(lv_obj_t* content_root) {
    const cos_lvgl::Fonts& f = cos_lvgl::fonts();
    lv_obj_set_style_bg_color(content_root, mcol(g_theme.surface_color()), 0);
    lv_obj_set_style_pad_all(content_root, 16, 0);
    lv_obj_set_flex_flow(content_root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(content_root, 14, 0);

    lv_obj_t* c1 = make_c_os_card(content_root);
    lv_obj_t* ch = lv_label_create(c1);
    lv_label_set_text(ch, "CPU & LVGL Render Telemetry (lv_chart)");
    lv_obj_set_style_text_font(ch, f.med_18, 0);
    lv_obj_set_style_text_color(ch, mcol(g_theme.text_color()), 0);

    g_mon_chart = lv_chart_create(c1);
    lv_obj_set_size(g_mon_chart, lv_pct(100), 130);
    lv_chart_set_type(g_mon_chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(g_mon_chart, 28);
    lv_chart_set_range(g_mon_chart, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
    lv_obj_set_style_bg_color(g_mon_chart, mcol(g_theme.surface_high()), 0);
    lv_obj_set_style_radius(g_mon_chart, 12, 0);
    g_mon_ser = lv_chart_add_series(g_mon_chart, mcol(g_theme.accent_color()), LV_CHART_AXIS_PRIMARY_Y);
    for (int i = 0; i < 28; i++) {
        lv_chart_set_next_value(g_mon_chart, g_mon_ser, 16 + (i * 5) % 22);
    }
    if (!g_mon_tmr) g_mon_tmr = lv_timer_create(sysmon_timer_cb, 500, nullptr);

    /* Kernel Heap Bar */
    lv_obj_t* c2 = make_c_os_card(content_root);
    uint32_t used_kb = memory_get_used_bytes() / 1024U;
    uint32_t tot_kb  = memory_get_heap_size_bytes() / 1024U;
    char mbuf[96];
    snprintf(mbuf, sizeof(mbuf), "Bare-Metal Kernel Heap: %u KB / %u KB", used_kb, tot_kb);
    lv_obj_t* ml = lv_label_create(c2);
    lv_label_set_text(ml, mbuf);
    lv_obj_set_style_text_font(ml, f.med_15, 0);
    lv_obj_set_style_text_color(ml, mcol(g_theme.text_color()), 0);

    lv_obj_t* mbar = lv_bar_create(c2);
    lv_obj_set_size(mbar, lv_pct(100), 10);
    lv_bar_set_range(mbar, 0, (int32_t)(tot_kb ? tot_kb : 1));
    lv_bar_set_value(mbar, (int32_t)used_kb, LV_ANIM_OFF);
    lv_obj_set_style_radius(mbar, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_radius(mbar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(mbar, mcol(g_theme.accent_color()), LV_PART_INDICATOR);

    /* PCI Devices */
    lv_obj_t* c3 = make_c_os_card(content_root);
    lv_obj_t* ph = lv_label_create(c3);
    lv_label_set_text(ph, "Hardware PCI Bus Devices");
    lv_obj_set_style_text_font(ph, f.med_18, 0);
    lv_obj_set_style_text_color(ph, mcol(g_theme.text_color()), 0);

    int pcnt = pci_get_device_count();
    for (int i = 0; i < pcnt; i++) {
        const pci_device_t* d = pci_get_device(i);
        if (!d) continue;
        char pl[128];
        snprintf(pl, sizeof(pl), "%02x:%02x.%x  [%04x:%04x]  %s",
                 d->bus, d->slot, d->func, d->vendor_id, d->device_id,
                 pci_class_name(d->class_code, d->subclass));
        lv_obj_t* l = lv_label_create(c3);
        lv_label_set_text(l, pl);
        lv_obj_set_style_text_font(l, f.mono_14, 0);
        lv_obj_set_style_text_color(l, mcol(g_theme.muted_text()), 0);
    }
}

void restyle_sysmon() {}

/* =========================================================================
 * 7. APP STORE & 8. MUSIC SYNTH
 * ========================================================================= */
static void on_store_launch_cb(lv_event_t* e) {
    AppIconId id = (AppIconId)(intptr_t)lv_event_get_user_data(e);
    cos_desktop::open_or_focus_app(id);
}

void build_appcenter(lv_obj_t* content_root) {
    const cos_lvgl::Fonts& f = cos_lvgl::fonts();
    lv_obj_set_style_bg_color(content_root, mcol(g_theme.surface_color()), 0);
    lv_obj_set_style_pad_all(content_root, 16, 0);
    lv_obj_set_flex_flow(content_root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(content_root, 12, 0);

    struct StoreEntry { AppIconId id; const char* name; const char* desc; };
    static const StoreEntry items[6] = {
        {ICON_BROWSER,      "Mozilla Firefox",   "Built-in Quantum web browser with tabs, AwesomeBar & VFS HTML"},
        {ICON_SHOWCASE, "C_OS Showcase",      "C_OS palette, workspace controls and native interaction showcase"},
        {ICON_FILES,        "Files Explorer",    "Browse bare-metal RAMFS directories, HTML pages & notes"},
        {ICON_TERMINAL,     "Terminal",          "Interactive bare-metal x86 system shell"},
        {ICON_EDITOR,       "Text & HTML Editor","Edit RAMFS files live and preview in Mozilla Firefox"},
        {ICON_SYSMON,       "System Monitor",    "Real-time LVGL lv_chart telemetry, heap gauge & PCI bus"}
    };
    for (int i = 0; i < 6; i++) {
        lv_obj_t* row = make_c_os_card(content_root);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

        lv_obj_t* left = lv_obj_create(row);
        lv_obj_set_size(left, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(left, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(left, 0, 0);
        lv_obj_set_style_pad_all(left, 0, 0);
        lv_obj_set_flex_flow(left, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(left, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(left, 14, 0);

        lv_obj_t* ic = lv_image_create(left);
        lv_image_set_src(ic, cos_svg::app_icon_40(items[i].id));

        lv_obj_t* tc = lv_obj_create(left);
        lv_obj_set_size(tc, 340, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(tc, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(tc, 0, 0);
        lv_obj_set_style_pad_all(tc, 0, 0);
        lv_obj_set_flex_flow(tc, LV_FLEX_FLOW_COLUMN);

        lv_obj_t* nl = lv_label_create(tc);
        lv_label_set_text(nl, items[i].name);
        lv_obj_set_style_text_font(nl, f.med_15, 0);
        lv_obj_set_style_text_color(nl, mcol(g_theme.text_color()), 0);

        lv_obj_t* dl = lv_label_create(tc);
        lv_label_set_text(dl, items[i].desc);
        lv_obj_set_style_text_font(dl, f.reg_12, 0);
        lv_obj_set_style_text_color(dl, mcol(g_theme.muted_text()), 0);

        make_c_os_button(row, "Open", 0, on_store_launch_cb, (void*)(intptr_t)items[i].id);
    }
}

void restyle_appcenter() {}

static void on_synth_note_cb(lv_event_t* e) {
    uint32_t hz = (uint32_t)(uintptr_t)lv_event_get_user_data(e);
    speaker_beep_ms(hz, 110);
}

void build_music(lv_obj_t* content_root) {
    const cos_lvgl::Fonts& f = cos_lvgl::fonts();
    lv_obj_set_style_bg_color(content_root, mcol(g_theme.surface_color()), 0);
    lv_obj_set_style_pad_all(content_root, 18, 0);
    lv_obj_set_flex_flow(content_root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(content_root, 14, 0);

    lv_obj_t* card = make_c_os_card(content_root);
    lv_obj_t* h = lv_label_create(card);
    lv_label_set_text(h, "C_OS Bare-Metal PIT Synthesizer");
    lv_obj_set_style_text_font(h, f.med_22, 0);
    lv_obj_set_style_text_color(h, mcol(g_theme.text_color()), 0);

    lv_obj_t* krow = lv_obj_create(card);
    lv_obj_set_size(krow, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(krow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(krow, 0, 0);
    lv_obj_set_style_pad_all(krow, 0, 0);
    lv_obj_set_flex_flow(krow, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(krow, 8, 0);
    lv_obj_set_style_pad_row(krow, 8, 0);

    struct Note { const char* name; uint32_t hz; };
    static const Note notes[8] = {
        {"C4", 262}, {"D4", 294}, {"E4", 330}, {"F4", 349},
        {"G4", 392}, {"A4", 440}, {"B4", 494}, {"C5", 523}
    };
    for (int i = 0; i < 8; i++) {
        make_c_os_button(krow, notes[i].name, (i % 2 == 0) ? 0 : 1, on_synth_note_cb, (void*)(uintptr_t)notes[i].hz);
    }
}

void restyle_music() {}

} // namespace cos_apps
