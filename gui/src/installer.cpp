#include "installer.hpp"
#include "cos_lvgl.hpp"
#include "theme.hpp"
#include "network.h"
#include "pit.h"
#include "vfs.h"
#include "string.h"
#include "stdio.h"

namespace cos_installer {

namespace {

enum SetupFlow {
    FLOW_INSTALLER,
    FLOW_OOBE
};

static SetupFlow g_flow = FLOW_INSTALLER;
static int g_page = 0;
static int g_screen_w = 0;
static int g_screen_h = 0;
static bool g_install_done = false;
static bool g_oobe_done = false;
static bool g_rebuild_pending = false;
static bool g_start_live_setup = false;
static bool g_finish_oobe_pending = false;
static bool g_close_keyboard_pending = false;
static bool g_license_accepted = false;
static bool g_live_selected = true;
static bool g_keyboard_visible = false;
static bool g_language_is_russian = true;
static int g_region_index = 0;
static int g_keyboard_index = 0;

static lv_obj_t* g_screen = nullptr;
static lv_obj_t* g_back_button = nullptr;
static lv_obj_t* g_next_button = nullptr;
static lv_obj_t* g_validation_label = nullptr;
static lv_obj_t* g_license_button = nullptr;
static lv_obj_t* g_live_card = nullptr;
static lv_obj_t* g_choice_cards[2] = {nullptr, nullptr};
static lv_obj_t* g_region_dropdown = nullptr;
static lv_obj_t* g_user_textarea = nullptr;
static lv_obj_t* g_soft_keyboard = nullptr;
static lv_obj_t* g_keyboard_done = nullptr;
static int g_content_w = 0;
static int g_content_h = 0;

static const char* tr(const char* ru, const char* en) {
    return g_theme.russian_ui ? ru : en;
}

static lv_color_t color(uint32_t rgb) {
    return lv_color_hex(rgb & 0xFFFFFFU);
}

static int min_i(int a, int b) { return a < b ? a : b; }
static int max_i(int a, int b) { return a > b ? a : b; }

static lv_obj_t* make_label(lv_obj_t* parent, const char* text,
                            int x, int y, int width, int height,
                            lv_font_t* font, uint32_t text_color,
                            lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
    lv_obj_t* label = lv_label_create(parent);
    lv_label_set_text(label, text ? text : "");
    lv_obj_set_pos(label, x, y);
    lv_obj_set_width(label, width);
    if (height > 0) lv_obj_set_height(label, height);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, color(text_color), 0);
    lv_obj_set_style_text_align(label, align, 0);
    return label;
}

static void set_choice_style(lv_obj_t* obj, bool selected) {
    if (!obj) return;
    lv_obj_set_style_bg_color(obj, color(selected ? 0xE8F1FF : 0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(obj, selected ? 2 : 1, 0);
    lv_obj_set_style_border_color(obj, color(selected ? 0x1673E6 : 0xD7DEE8), 0);
    lv_obj_set_style_shadow_width(obj, selected ? 8 : 0, 0);
    lv_obj_set_style_shadow_opa(obj, LV_OPA_10, 0);
}

static lv_obj_t* make_button(lv_obj_t* parent, int x, int y, int width, int height,
                             const char* text, bool primary) {
    const cos_lvgl::Fonts& f = cos_lvgl::fonts();
    lv_obj_t* button = lv_button_create(parent);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, width, height);
    lv_obj_set_style_radius(button, 10, 0);
    lv_obj_set_style_bg_color(button, color(primary ? 0x176FE5 : 0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(button, primary ? 0 : 1, 0);
    lv_obj_set_style_border_color(button, color(0xC7D1DE), 0);
    lv_obj_set_style_shadow_width(button, primary ? 10 : 0, 0);
    lv_obj_set_style_shadow_opa(button, LV_OPA_20, 0);
    lv_obj_set_style_pad_hor(button, 14, 0);
    lv_obj_set_style_pad_ver(button, 8, 0);

    lv_obj_t* label = lv_label_create(button);
    lv_label_set_text(label, text ? text : "");
    lv_obj_set_style_text_font(label, primary ? f.med_15 : f.reg_14, 0);
    lv_obj_set_style_text_color(label, color(primary ? 0xFFFFFF : 0x26364A), 0);
    lv_obj_center(label);
    return button;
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

    int gap = max_i(2, size / 10);
    int pane = (size - gap) / 2;
    for (int i = 0; i < 4; i++) {
        lv_obj_t* square = lv_obj_create(mark);
        int sx = (i & 1) ? pane + gap : 0;
        int sy = (i & 2) ? pane + gap : 0;
        lv_obj_set_pos(square, sx, sy);
        lv_obj_set_size(square, pane, pane);
        lv_obj_set_style_bg_color(square, color(rgb), 0);
        lv_obj_set_style_bg_opa(square, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(square, 0, 0);
        lv_obj_set_style_radius(square, 1, 0);
        lv_obj_set_style_pad_all(square, 0, 0);
        lv_obj_remove_flag(square, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_remove_flag(square, LV_OBJ_FLAG_SCROLLABLE);
    }
}

static const char* installer_step_label(int step) {
    if (g_flow == FLOW_INSTALLER) {
        if (step == 0) return tr("Язык", "Language");
        if (step == 1) return tr("Условия", "License");
        return tr("Накопитель", "Storage");
    }
    if (step == 0) return tr("Регион", "Region");
    if (step == 1) return tr("Клавиатура", "Keyboard");
    return tr("Учетная запись", "Account");
}

static void on_back_clicked(lv_event_t* e);
static void on_next_clicked(lv_event_t* e);
static void on_choice_clicked(lv_event_t* e);
static void on_license_clicked(lv_event_t* e);
static void on_live_clicked(lv_event_t* e);
static void on_region_changed(lv_event_t* e);
static void on_user_focus(lv_event_t* e);
static void on_keyboard_toggle(lv_event_t* e);
static void on_keyboard_done(lv_event_t* e);
static void on_keyboard_event(lv_event_t* e);

static lv_obj_t* make_choice_card(lv_obj_t* parent, int x, int y, int width, int height,
                                  const char* title, const char* subtitle,
                                  bool selected, int choice_index) {
    const cos_lvgl::Fonts& f = cos_lvgl::fonts();
    lv_obj_t* card = lv_button_create(parent);
    lv_obj_set_pos(card, x, y);
    lv_obj_set_size(card, width, height);
    lv_obj_set_style_radius(card, 14, 0);
    lv_obj_set_style_pad_all(card, 14, 0);
    lv_obj_set_style_shadow_width(card, 0, 0);
    set_choice_style(card, selected);
    lv_obj_add_event_cb(card, on_choice_clicked, LV_EVENT_CLICKED,
                        (void*)(intptr_t)choice_index);

    make_label(card, title, 16, 16, width - 32, 30, f.med_18, 0x17283D);
    make_label(card, subtitle, 16, 52, width - 32, height - 58,
               f.reg_14, 0x58687C);
    return card;
}

static void show_setup_screen(void) {
    const cos_lvgl::Fonts& f = cos_lvgl::fonts();
    const bool install_flow = g_flow == FLOW_INSTALLER;
    const int card_w = min_i(g_screen_w - 40, 1120);
    const int card_h = min_i(g_screen_h - 36, 720);
    const int side_w = card_w >= 900 ? 292 : (card_w >= 740 ? 238 : 184);
    const int right_w = card_w - side_w;
    const int right_x = side_w - 18;
    const int right_inner_w = right_w + 18;
    const int content_x = 34;
    const int content_y = 140;
    const int footer_h = 64;

    g_back_button = nullptr;
    g_next_button = nullptr;
    g_validation_label = nullptr;
    g_license_button = nullptr;
    g_live_card = nullptr;
    g_choice_cards[0] = g_choice_cards[1] = nullptr;
    g_region_dropdown = nullptr;
    g_user_textarea = nullptr;
    g_soft_keyboard = nullptr;
    g_keyboard_done = nullptr;
    g_keyboard_visible = false;

    lv_obj_t* screen = lv_obj_create(nullptr);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen, color(0xEAF1F9), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(screen, 0, 0);

    /* Soft blue ambient shapes behind the setup card. */
    lv_obj_t* orb1 = lv_obj_create(screen);
    lv_obj_set_size(orb1, max_i(120, g_screen_h / 3), max_i(120, g_screen_h / 3));
    lv_obj_set_pos(orb1, g_screen_w - g_screen_h / 3, -g_screen_h / 10);
    lv_obj_set_style_radius(orb1, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(orb1, color(0xD5E7FC), 0);
    lv_obj_set_style_bg_opa(orb1, LV_OPA_60, 0);
    lv_obj_set_style_border_width(orb1, 0, 0);
    lv_obj_remove_flag(orb1, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(orb1, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* orb2 = lv_obj_create(screen);
    lv_obj_set_size(orb2, max_i(90, g_screen_h / 4), max_i(90, g_screen_h / 4));
    lv_obj_set_pos(orb2, -g_screen_h / 12, g_screen_h * 2 / 3);
    lv_obj_set_style_radius(orb2, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(orb2, color(0xDCEBFA), 0);
    lv_obj_set_style_bg_opa(orb2, LV_OPA_70, 0);
    lv_obj_set_style_border_width(orb2, 0, 0);
    lv_obj_remove_flag(orb2, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(orb2, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* frame = lv_obj_create(screen);
    lv_obj_set_size(frame, card_w, card_h);
    lv_obj_center(frame);
    lv_obj_set_style_bg_color(frame, color(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(frame, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(frame, 1, 0);
    lv_obj_set_style_border_color(frame, color(0xD7E0EA), 0);
    lv_obj_set_style_radius(frame, 22, 0);
    lv_obj_set_style_shadow_width(frame, 30, 0);
    lv_obj_set_style_shadow_opa(frame, LV_OPA_20, 0);
    lv_obj_set_style_shadow_color(frame, color(0x25415F), 0);
    lv_obj_set_style_pad_all(frame, 0, 0);
    lv_obj_remove_flag(frame, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* sidebar = lv_obj_create(frame);
    lv_obj_set_pos(sidebar, 0, 0);
    lv_obj_set_size(sidebar, side_w, card_h);
    lv_obj_set_style_bg_color(sidebar, color(0x0C1C35), 0);
    lv_obj_set_style_bg_opa(sidebar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(sidebar, 0, 0);
    lv_obj_set_style_radius(sidebar, 22, 0);
    lv_obj_set_style_pad_all(sidebar, 0, 0);
    lv_obj_remove_flag(sidebar, LV_OBJ_FLAG_SCROLLABLE);

    /* Cover the rounded right edge of the sidebar so the content split is crisp. */
    lv_obj_t* body = lv_obj_create(frame);
    lv_obj_set_pos(body, right_x, 0);
    lv_obj_set_size(body, right_inner_w, card_h);
    lv_obj_set_style_bg_color(body, color(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(body, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(body, 0, 0);
    lv_obj_set_style_radius(body, 22, 0);
    lv_obj_set_style_pad_all(body, 0, 0);
    lv_obj_remove_flag(body, LV_OBJ_FLAG_SCROLLABLE);

    add_windows_mark(sidebar, 28, 27, 31, 0x5AA9FF);
    make_label(sidebar, "C_OS", 70, 28, side_w - 94, 28, f.med_22, 0xFFFFFF);
    make_label(sidebar, tr("ПЕРВЫЙ ЗАПУСК", "FIRST-RUN SETUP"),
               28, 72, side_w - 48, 22, f.med_13, 0xAFC5E1);

    for (int i = 0; i < 3; i++) {
        const int row_y = 144 + i * 66;
        const bool active = i == g_page;
        const bool complete = i < g_page;

        if (i < 2) {
            lv_obj_t* line = lv_obj_create(sidebar);
            lv_obj_set_pos(line, 42, row_y + 35);
            lv_obj_set_size(line, 2, 32);
            lv_obj_set_style_bg_color(line, color(complete ? 0x4CA2FF : 0x27405F), 0);
            lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(line, 0, 0);
            lv_obj_remove_flag(line, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_remove_flag(line, LV_OBJ_FLAG_SCROLLABLE);
        }

        lv_obj_t* badge = lv_obj_create(sidebar);
        lv_obj_set_pos(badge, 28, row_y);
        lv_obj_set_size(badge, 30, 30);
        lv_obj_set_style_radius(badge, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(badge, color(active ? 0x1673E6 : (complete ? 0x2D8AEF : 0x1B304B)), 0);
        lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(badge, active ? 0 : 1, 0);
        lv_obj_set_style_border_color(badge, color(0x365171), 0);
        lv_obj_set_style_pad_all(badge, 0, 0);
        lv_obj_remove_flag(badge, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_remove_flag(badge, LV_OBJ_FLAG_SCROLLABLE);
        char number[4] = { (char)('1' + i), '\0', '\0', '\0' };
        lv_obj_t* num = lv_label_create(badge);
        lv_label_set_text(num, complete ? LV_SYMBOL_OK : number);
        lv_obj_set_style_text_font(num, complete ? &lv_font_montserrat_14 : f.med_13, 0);
        lv_obj_set_style_text_color(num, color(0xFFFFFF), 0);
        lv_obj_center(num);

        make_label(sidebar, installer_step_label(i), 70, row_y + 2,
                   side_w - 88, 28, active ? f.med_15 : f.reg_14,
                   active ? 0xFFFFFF : (complete ? 0xB9D8F8 : 0x8399B5));
    }

    make_label(sidebar,
               tr("Установка выполняется в Live-режиме. Поддержка записи на диск появится в следующей версии.",
                  "This image currently runs as a live session. Persistent disk installation is not available yet."),
               28, card_h - 126, side_w - 48, 78, f.reg_12, 0x9BB0C9);
    make_label(sidebar, "C_OS 25.10  •  x86", 28, card_h - 36,
               side_w - 48, 20, f.reg_12, 0x7891AE);

    const char* eyebrow = install_flow
        ? tr("УСТАНОВКА C_OS", "C_OS SETUP")
        : tr("ПЕРВОНАЧАЛЬНАЯ НАСТРОЙКА", "OUT-OF-BOX EXPERIENCE");
    make_label(body, eyebrow, content_x, 28, right_w - 68, 20, f.med_13, 0x2876CF);

    const char* title = "";
    const char* subtitle = "";
    if (install_flow) {
        if (g_page == 0) {
            title = tr("Выберите язык", "Choose your language");
            subtitle = tr("Язык будет использоваться в установщике и интерфейсе C_OS.",
                          "Choose the language for setup and the C_OS interface.");
        } else if (g_page == 1) {
            title = tr("Условия предварительной версии", "Preview build terms");
            subtitle = tr("Перед продолжением ознакомьтесь с важной информацией.",
                          "Please review this information before continuing.");
        } else {
            title = tr("Куда установить C_OS?", "Where would you like to install C_OS?");
            subtitle = tr("Выберите доступный режим хранения для этого запуска.",
                          "Choose a storage mode for this session.");
        }
    } else {
        if (g_page == 0) {
            title = tr("Выберите регион", "Choose your region");
            subtitle = tr("Мы настроим начальные параметры для вашего региона.",
                          "This helps set up regional defaults for your device.");
        } else if (g_page == 1) {
            title = tr("Выберите раскладку клавиатуры", "Choose a keyboard layout");
            subtitle = tr("Укажите предпочитаемую раскладку ввода.",
                          "Choose your preferred input layout.");
        } else {
            title = tr("Создайте учетную запись", "Create an account");
            subtitle = tr("Укажите имя для локального профиля этого сеанса.",
                          "Enter a name for the local profile in this session.");
        }
    }
    make_label(body, title, content_x, 55, right_w - 68, 42, f.med_28, 0x17283D);
    make_label(body, subtitle, content_x, 103, right_w - 68, 34, f.reg_14, 0x637286);

    g_content_w = right_w - 68;
    g_content_h = card_h - content_y - footer_h - 28;
    lv_obj_t* content = lv_obj_create(body);
    lv_obj_set_pos(content, content_x, content_y);
    lv_obj_set_size(content, g_content_w, g_content_h);
    lv_obj_set_style_bg_opa(content, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(content, 0, 0);
    lv_obj_set_style_pad_all(content, 0, 0);
    lv_obj_remove_flag(content, LV_OBJ_FLAG_SCROLLABLE);

    if (install_flow && g_page == 0) {
        make_label(content, tr("Доступные языки", "Available languages"),
                   0, 14, g_content_w, 28, f.med_15, 0x26374D);
        const int gap = 14;
        const int card_w_choice = (g_content_w - gap) / 2;
        g_choice_cards[0] = make_choice_card(content, 0, 56, card_w_choice, 136,
            "Русский", tr("Установка и интерфейс на русском языке", "Setup and system interface in Russian"),
            g_language_is_russian, 0);
        g_choice_cards[1] = make_choice_card(content, card_w_choice + gap, 56, card_w_choice, 136,
            "English", tr("Установка и системный интерфейс на английском", "Setup and system interface in English"),
            !g_language_is_russian, 1);
        make_label(content,
                   tr("Вы сможете изменить язык интерфейса позже в настройках.",
                      "You can change the interface language later in Settings."),
                   0, 216, g_content_w, 42, f.reg_14, 0x637286);
    } else if (install_flow && g_page == 1) {
        lv_obj_t* terms = lv_obj_create(content);
        lv_obj_set_pos(terms, 0, 16);
        lv_obj_set_size(terms, g_content_w, min_i(238, g_content_h - 128));
        lv_obj_set_style_bg_color(terms, color(0xF4F7FA), 0);
        lv_obj_set_style_bg_opa(terms, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(terms, 1, 0);
        lv_obj_set_style_border_color(terms, color(0xE0E6ED), 0);
        lv_obj_set_style_radius(terms, 12, 0);
        lv_obj_set_style_pad_all(terms, 18, 0);
        lv_obj_remove_flag(terms, LV_OBJ_FLAG_SCROLLABLE);
        const char* terms_text = tr(
            "Это предварительный тестовый образ C_OS. Он запускается в Live-режиме; изменения и файлы хранятся только в оперативной памяти и будут потеряны после выключения. Используйте эту сборку на свой риск.\n\nСторонние компоненты, включая LVGL, lwIP, Mbed TLS и PlutoVG, распространяются на условиях их собственных лицензий.",
            "This is a preview build of C_OS. It runs as a live session; changes and files are held in RAM and will be lost when the system is powered off. Use this build at your own risk.\n\nThird-party components, including LVGL, lwIP, Mbed TLS, and PlutoVG, are distributed under their respective licenses.");
        make_label(terms, terms_text, 0, 0, g_content_w - 36, 190, f.reg_14, 0x45566B);
        g_license_button = make_button(content, 0, min_i(270, g_content_h - 98),
                                       g_content_w, 52,
            tr("□  Я ознакомился с условиями", "□  I have read and accept these terms"), false);
        lv_obj_add_event_cb(g_license_button, on_license_clicked, LV_EVENT_CLICKED, nullptr);
    } else if (install_flow && g_page == 2) {
        make_label(content, tr("Обнаруженные накопители", "Detected storage"),
                   0, 4, g_content_w, 28, f.med_15, 0x26374D);
        make_label(content, tr("Физические диски не обнаружены в этой сборке.",
                               "No physical disks are available in this build."),
                   0, 36, g_content_w, 30, f.reg_14, 0x637286);
        g_live_card = lv_button_create(content);
        lv_obj_set_pos(g_live_card, 0, 78);
        lv_obj_set_size(g_live_card, g_content_w, 126);
        lv_obj_set_style_radius(g_live_card, 14, 0);
        lv_obj_set_style_pad_all(g_live_card, 14, 0);
        lv_obj_set_style_shadow_width(g_live_card, 0, 0);
        set_choice_style(g_live_card, g_live_selected);
        lv_obj_add_event_cb(g_live_card, on_live_clicked, LV_EVENT_CLICKED, nullptr);
        make_label(g_live_card, LV_SYMBOL_DRIVE, 14, 18, 38, 38,
                   f.med_18, 0x176FE5);
        make_label(g_live_card, tr("Продолжить в Live-режиме (RAM)", "Continue in Live mode (RAM)"),
                   62, 15, g_content_w - 90, 32, f.med_18, 0x17283D);
        make_label(g_live_card,
                   tr("В этом образе пока нет драйвера ATA/SATA. Система запустится во временной файловой системе; запись на диск и сохранение после перезагрузки не выполняются.",
                      "This image does not yet include an ATA/SATA disk driver. C_OS will use a temporary RAM filesystem; no disk is written and changes do not survive reboot."),
                   62, 51, g_content_w - 90, 62, f.reg_12, 0x637286);
        make_label(content,
                   tr("Продолжение подготовит рабочий стол и затем откроет первоначальную настройку.",
                      "Continue to prepare the live desktop and open the first-run setup."),
                   0, 222, g_content_w, 42, f.reg_14, 0x637286);
    } else if (!install_flow && g_page == 0) {
        make_label(content, tr("Страна или регион", "Country or region"),
                   0, 18, g_content_w, 28, f.med_15, 0x26374D);
        g_region_dropdown = lv_dropdown_create(content);
        lv_obj_set_pos(g_region_dropdown, 0, 56);
        lv_obj_set_size(g_region_dropdown, min_i(g_content_w, 480), 52);
        lv_obj_set_style_text_font(g_region_dropdown, f.reg_15, 0);
        lv_obj_set_style_bg_color(g_region_dropdown, color(0xFFFFFF), 0);
        lv_obj_set_style_border_color(g_region_dropdown, color(0xCAD4E0), 0);
        lv_obj_set_style_radius(g_region_dropdown, 10, 0);
        lv_obj_add_event_cb(g_region_dropdown, on_region_changed, LV_EVENT_VALUE_CHANGED, nullptr);
        if (g_theme.russian_ui) {
            lv_dropdown_set_options_static(g_region_dropdown,
                "Россия\nКазахстан\nБеларусь\nСША\nДругой регион");
            lv_dropdown_set_selected(g_region_dropdown, g_region_index);
        } else {
            lv_dropdown_set_options_static(g_region_dropdown,
                "United States\nRussian Federation\nKazakhstan\nBelarus\nOther region");
            static const uint32_t visible_region[5] = {1, 2, 3, 0, 4};
            lv_dropdown_set_selected(g_region_dropdown,
                visible_region[g_region_index >= 0 && g_region_index < 5 ? g_region_index : 4]);
        }
        make_label(content,
                   tr("Регион используется только как предпочтение для этого сеанса.",
                      "The selected region is saved as a preference for this session."),
                   0, 130, g_content_w, 42, f.reg_14, 0x637286);
    } else if (!install_flow && g_page == 1) {
        make_label(content, tr("Предпочитаемая раскладка", "Preferred layout"),
                   0, 8, g_content_w, 28, f.med_15, 0x26374D);
        const int gap = 14;
        const int card_w_choice = (g_content_w - gap) / 2;
        g_choice_cards[0] = make_choice_card(content, 0, 50, card_w_choice, 126,
            tr("Русская", "Russian"), "ЙЦУКЕН  •  RU",
            g_keyboard_index == 0, 0);
        g_choice_cards[1] = make_choice_card(content, card_w_choice + gap, 50, card_w_choice, 126,
            tr("Английская (US)", "English (US)"), "QWERTY  •  US",
            g_keyboard_index == 1, 1);
        make_label(content,
                   tr("В этой версии выбор сохраняется как настройка профиля; переключение раскладки ввода пока не реализовано.",
                      "This version saves your preference, but live input-layout switching is not implemented yet."),
                   0, 194, g_content_w, 56, f.reg_14, 0x637286);
    } else {
        make_label(content, tr("Имя профиля", "Profile name"),
                   0, 8, g_content_w, 28, f.med_15, 0x26374D);
        g_user_textarea = lv_textarea_create(content);
        lv_obj_set_pos(g_user_textarea, 0, 42);
        lv_obj_set_size(g_user_textarea, min_i(g_content_w, 560), 54);
        lv_textarea_set_one_line(g_user_textarea, true);
        lv_textarea_set_max_length(g_user_textarea, 40);
        lv_textarea_set_placeholder_text(g_user_textarea,
                                          tr("Введите имя", "Enter a name"));
        lv_textarea_set_text(g_user_textarea, "User");
        lv_obj_set_style_text_font(g_user_textarea, f.reg_15, 0);
        lv_obj_set_style_bg_color(g_user_textarea, color(0xFFFFFF), 0);
        lv_obj_set_style_border_color(g_user_textarea, color(0xCAD4E0), 0);
        lv_obj_set_style_border_width(g_user_textarea, 1, 0);
        lv_obj_set_style_radius(g_user_textarea, 10, 0);
        lv_obj_add_event_cb(g_user_textarea, on_user_focus, LV_EVENT_CLICKED, nullptr);
        cos_lvgl::focus_textarea(g_user_textarea);

        lv_obj_t* keyboard_button = make_button(content, 0, 116, 246, 44,
            tr(LV_SYMBOL_KEYBOARD "  Экранная клавиатура",
               LV_SYMBOL_KEYBOARD "  On-screen keyboard"), false);
        lv_obj_add_event_cb(keyboard_button, on_keyboard_toggle, LV_EVENT_CLICKED, nullptr);
        make_label(content,
                   tr("Имя хранится только в оперативной памяти этого запуска. Для ввода можно использовать физическую или экранную клавиатуру.",
                      "The profile name is stored only in RAM for this run. Use a physical or on-screen keyboard to edit it."),
                   0, 176, g_content_w, 56, f.reg_14, 0x637286);

        g_soft_keyboard = lv_keyboard_create(screen);
        const int keyboard_w = min_i(g_screen_w - 32, 900);
        const int keyboard_h = min_i(214, max_i(168, g_screen_h / 4));
        lv_obj_set_size(g_soft_keyboard, keyboard_w, keyboard_h);
        lv_obj_set_pos(g_soft_keyboard, (g_screen_w - keyboard_w) / 2,
                       g_screen_h - keyboard_h - 12);
        lv_keyboard_set_textarea(g_soft_keyboard, g_user_textarea);
        lv_keyboard_set_popovers(g_soft_keyboard, true);
        lv_obj_add_event_cb(g_soft_keyboard, on_keyboard_event, LV_EVENT_READY, nullptr);
        lv_obj_add_event_cb(g_soft_keyboard, on_keyboard_event, LV_EVENT_CANCEL, nullptr);
        lv_obj_add_flag(g_soft_keyboard, LV_OBJ_FLAG_HIDDEN);

        g_keyboard_done = make_button(screen,
            (g_screen_w + keyboard_w) / 2 - 96,
            g_screen_h - keyboard_h - 52,
            84, 34, tr("Готово", "Done"), true);
        lv_obj_add_event_cb(g_keyboard_done, on_keyboard_done, LV_EVENT_CLICKED, nullptr);
        lv_obj_add_flag(g_keyboard_done, LV_OBJ_FLAG_HIDDEN);
    }

    g_validation_label = make_label(body, "", content_x, card_h - 108,
                                    right_w - 68, 26, f.reg_12, 0xB3261E);
    lv_obj_add_flag(g_validation_label, LV_OBJ_FLAG_HIDDEN);

    const bool show_back = (g_page > 0);
    if (show_back) {
        g_back_button = make_button(body, right_w - 316, card_h - 62,
            126, 42, tr("Назад", "Back"), false);
        lv_obj_add_event_cb(g_back_button, on_back_clicked, LV_EVENT_CLICKED, nullptr);
    }
    const char* next_text;
    if (install_flow && g_page == 2) {
        next_text = tr("Продолжить в Live-режиме", "Continue in Live mode");
    } else if (!install_flow && g_page == 2) {
        next_text = tr("Завершить настройку", "Finish setup");
    } else {
        next_text = tr("Далее", "Next");
    }
    g_next_button = make_button(body, right_w - 180, card_h - 62,
        148, 42, next_text, true);
    lv_obj_add_event_cb(g_next_button, on_next_clicked, LV_EVENT_CLICKED, nullptr);

    g_screen = screen;
    lv_screen_load_anim(screen, LV_SCREEN_LOAD_ANIM_NONE, 0, 0, true);
}

static void update_choice_cards(int selected) {
    for (int i = 0; i < 2; i++) {
        set_choice_style(g_choice_cards[i], i == selected);
    }
}

static void on_back_clicked(lv_event_t* e) {
    (void)e;
    if (g_page <= 0) return;
    g_page--;
    g_rebuild_pending = true;
}

static void on_next_clicked(lv_event_t* e) {
    (void)e;
    if (g_flow == FLOW_INSTALLER) {
        if (g_page == 1 && !g_license_accepted) {
            if (g_validation_label) {
                lv_label_set_text(g_validation_label,
                    tr("Подтвердите, что ознакомились с условиями.",
                       "Please confirm that you have read the terms."));
                lv_obj_remove_flag(g_validation_label, LV_OBJ_FLAG_HIDDEN);
            }
            return;
        }
        if (g_page == 2) {
            if (!g_live_selected) {
                if (g_validation_label) {
                    lv_label_set_text(g_validation_label,
                        tr("Выберите Live-режим: постоянная установка на диск недоступна.",
                           "Select Live mode; persistent disk installation is unavailable."));
                    lv_obj_remove_flag(g_validation_label, LV_OBJ_FLAG_HIDDEN);
                }
                return;
            }
            g_start_live_setup = true;
            return;
        }
        g_page++;
        g_rebuild_pending = true;
        return;
    }

    if (g_page == 0 && g_region_dropdown) {
        uint32_t selected = lv_dropdown_get_selected(g_region_dropdown);
        if (g_theme.russian_ui) {
            g_region_index = (int)selected;
        } else {
            /* English options put the United States first; normalize to RU/US/KZ/BY/other. */
            static const int region_map[5] = {3, 0, 1, 2, 4};
            g_region_index = region_map[selected < 5 ? selected : 4];
        }
    }
    if (g_page < 2) {
        g_page++;
        g_rebuild_pending = true;
    } else {
        g_finish_oobe_pending = true;
    }
}

static void on_choice_clicked(lv_event_t* e) {
    int choice = (int)(intptr_t)lv_event_get_user_data(e);
    if (choice < 0 || choice > 1) return;
    if (g_flow == FLOW_INSTALLER && g_page == 0) {
        g_language_is_russian = choice == 0;
        g_theme.russian_ui = g_language_is_russian;
        g_rebuild_pending = true;
    } else if (g_flow == FLOW_OOBE && g_page == 1) {
        g_keyboard_index = choice;
        update_choice_cards(choice);
    }
}

static void on_license_clicked(lv_event_t* e) {
    (void)e;
    g_license_accepted = !g_license_accepted;
    if (!g_license_button) return;
    lv_obj_t* label = lv_obj_get_child(g_license_button, 0);
    lv_label_set_text(label, g_license_accepted
        ? tr("✓  Условия приняты", "✓  Terms accepted")
        : tr("□  Я ознакомился с условиями", "□  I have read and accept these terms"));
    lv_obj_set_style_bg_color(g_license_button,
        color(g_license_accepted ? 0xE8F1FF : 0xFFFFFF), 0);
    lv_obj_set_style_border_color(g_license_button,
        color(g_license_accepted ? 0x1673E6 : 0xC7D1DE), 0);
    lv_obj_set_style_border_width(g_license_button, g_license_accepted ? 2 : 1, 0);
    if (g_validation_label) lv_obj_add_flag(g_validation_label, LV_OBJ_FLAG_HIDDEN);
}

static void on_live_clicked(lv_event_t* e) {
    (void)e;
    g_live_selected = !g_live_selected;
    set_choice_style(g_live_card, g_live_selected);
    if (g_validation_label) lv_obj_add_flag(g_validation_label, LV_OBJ_FLAG_HIDDEN);
}

static void on_region_changed(lv_event_t* e) {
    (void)e;
}

static void on_user_focus(lv_event_t* e) {
    lv_obj_t* textarea = (lv_obj_t*)lv_event_get_target(e);
    if (!textarea) return;
    cos_lvgl::focus_textarea(textarea);
    if (g_soft_keyboard) lv_keyboard_set_textarea(g_soft_keyboard, textarea);
}

static void set_keyboard_visible(bool visible) {
    if (!g_soft_keyboard || !g_keyboard_done) return;
    g_keyboard_visible = visible;
    if (visible) {
        lv_obj_remove_flag(g_soft_keyboard, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(g_keyboard_done, LV_OBJ_FLAG_HIDDEN);
        if (g_back_button) lv_obj_add_flag(g_back_button, LV_OBJ_FLAG_HIDDEN);
        if (g_next_button) lv_obj_add_flag(g_next_button, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(g_soft_keyboard);
        lv_obj_move_foreground(g_keyboard_done);
    } else {
        lv_obj_add_flag(g_soft_keyboard, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(g_keyboard_done, LV_OBJ_FLAG_HIDDEN);
        if (g_back_button) lv_obj_remove_flag(g_back_button, LV_OBJ_FLAG_HIDDEN);
        if (g_next_button) lv_obj_remove_flag(g_next_button, LV_OBJ_FLAG_HIDDEN);
    }
}

static void on_keyboard_toggle(lv_event_t* e) {
    (void)e;
    set_keyboard_visible(!g_keyboard_visible);
}

static void on_keyboard_done(lv_event_t* e) {
    (void)e;
    set_keyboard_visible(false);
}

static void on_keyboard_event(lv_event_t* e) {
    (void)e;
    g_close_keyboard_pending = true;
}

static void save_first_run_preferences(void) {
    const char* locale = g_theme.russian_ui ? "ru_RU.UTF-8" : "en_US.UTF-8";
    const char* region = "001";
    static const char* region_codes[5] = {"RU", "KZ", "BY", "US", "001"};
    if (g_region_index >= 0 && g_region_index < 5) region = region_codes[g_region_index];
    const char* keyboard = g_keyboard_index == 0 ? "ru" : "us";
    const char* user = g_user_textarea ? lv_textarea_get_text(g_user_textarea) : "User";
    if (!user || !user[0]) user = "User";

    char config[256];
    snprintf(config, sizeof(config),
             "LANG=%s\nREGION=%s\nKEYBOARD=%s\nPROFILE_NAME=%s\n"
             "STORAGE=ram-live\nPERSISTENT_INSTALL=unavailable\n",
             locale, region, keyboard, user);

    int etc_dir = vfs_resolve("/etc", 0);
    int config_node = vfs_resolve("/etc/locale.conf", 0);
    if (config_node < 0 && etc_dir >= 0) {
        config_node = vfs_create_file(etc_dir, "locale.conf", NULL);
    }
    if (config_node >= 0) {
        vfs_write_file(config_node, config, (uint32_t)strlen(config));
    }

    int home_dir = vfs_resolve("/home/user", 0);
    int profile_node = vfs_resolve("/home/user/first-run.txt", 0);
    if (profile_node < 0 && home_dir >= 0) {
        profile_node = vfs_create_file(home_dir, "first-run.txt", NULL);
    }
    if (profile_node >= 0) {
        vfs_write_file(profile_node, config, (uint32_t)strlen(config));
    }
}

static void run_live_setup_progress(void) {
    const cos_lvgl::Fonts& f = cos_lvgl::fonts();
    lv_obj_t* screen = lv_obj_create(nullptr);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen, color(0x0A1930), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(screen, 0, 0);

    lv_obj_t* card = lv_obj_create(screen);
    lv_obj_set_size(card, 560, 350);
    lv_obj_center(card);
    lv_obj_set_style_bg_color(card, color(0x102643), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(card, color(0x29496D), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, 24, 0);
    lv_obj_set_style_pad_all(card, 24, 0);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    add_windows_mark(card, 236, 28, 54, 0x55A8FF);
    lv_obj_t* title = make_label(card,
        tr("Подготовка Live-сеанса", "Preparing the live session"),
        20, 108, 472, 44, f.med_28, 0xFFFFFF, LV_TEXT_ALIGN_CENTER);
    lv_obj_t* details = make_label(card,
        tr("Настраиваем профиль и рабочий стол C_OS…", "Setting up your C_OS profile and desktop…"),
        26, 160, 460, 34, f.reg_14, 0xBDD1E8, LV_TEXT_ALIGN_CENTER);
    lv_obj_t* bar = lv_bar_create(card);
    lv_obj_set_size(bar, 410, 8);
    lv_obj_align(bar, LV_ALIGN_CENTER, 0, 66);
    lv_bar_set_range(bar, 0, 100);
    lv_bar_set_value(bar, 0, LV_ANIM_OFF);
    lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(bar, color(0x263E5B), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(bar, color(0x49A0FF), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_INDICATOR);

    const uint32_t duration = 1800;
    uint32_t started = pit_get_ticks();
    while ((uint32_t)(pit_get_ticks() - started) < duration) {
        uint32_t elapsed = pit_get_ticks() - started;
        int percent = (int)((elapsed * 100U) / duration);
        if (percent > 100) percent = 100;
        lv_bar_set_value(bar, percent, LV_ANIM_OFF);
        if (percent > 55) {
            lv_label_set_text(details,
                tr("Подготавливаем первоначальную настройку…", "Preparing first-run settings…"));
        } else if (percent > 24) {
            lv_label_set_text(details,
                tr("Создаем временную файловую систему…", "Creating a temporary RAM filesystem…"));
        }
        network_poll();
        cos_lvgl::poll_scroll_wheel();
        lv_timer_handler();
        __asm__ volatile("hlt");
    }
    lv_bar_set_value(bar, 100, LV_ANIM_OFF);
    lv_label_set_text(title, tr("Готово", "Ready"));
    lv_label_set_text(details, tr("Сейчас откроется первоначальная настройка.",
                                  "The first-run setup will open next."));
    lv_timer_handler();
}

static void pump_setup_loop(bool installer_loop) {
    while (installer_loop ? !g_install_done : !g_oobe_done) {
        network_poll();
        cos_lvgl::poll_scroll_wheel();
        lv_timer_handler();

        if (g_rebuild_pending) {
            g_rebuild_pending = false;
            show_setup_screen();
        }
        if (g_close_keyboard_pending) {
            g_close_keyboard_pending = false;
            set_keyboard_visible(false);
        }
        if (installer_loop && g_start_live_setup) {
            g_start_live_setup = false;
            run_live_setup_progress();
            g_install_done = true;
        }
        if (!installer_loop && g_finish_oobe_pending) {
            g_finish_oobe_pending = false;
            save_first_run_preferences();
            g_oobe_done = true;
        }
        __asm__ volatile("hlt");
    }
}

} // namespace

void run_installer(int scr_w, int scr_h) {
    cos_lvgl::init_hal(scr_w, scr_h);
    g_screen_w = scr_w;
    g_screen_h = scr_h;
    g_flow = FLOW_INSTALLER;
    g_page = 0;
    g_install_done = false;
    g_oobe_done = false;
    g_rebuild_pending = false;
    g_start_live_setup = false;
    g_license_accepted = false;
    g_live_selected = true;
    g_language_is_russian = true;
    g_theme.russian_ui = true;
    show_setup_screen();
    pump_setup_loop(true);
}

void run_oobe(int scr_w, int scr_h) {
    cos_lvgl::init_hal(scr_w, scr_h);
    g_screen_w = scr_w;
    g_screen_h = scr_h;
    g_flow = FLOW_OOBE;
    g_page = 0;
    g_oobe_done = false;
    g_rebuild_pending = false;
    g_finish_oobe_pending = false;
    g_region_index = g_theme.russian_ui ? 0 : 3;
    g_keyboard_index = g_theme.russian_ui ? 0 : 1;
    show_setup_screen();
    pump_setup_loop(false);
}

} // namespace cos_installer
