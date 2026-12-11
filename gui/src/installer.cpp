#include "installer.hpp"
#include "cos_gfx.hpp"
#include "cos_raylib_port.h"
#include "cos_raylib_ui.hpp"
#include "ran_ui_logic.h"
#include "theme.hpp"
#include "network.h"
#include "vbe.h"
#include "keyboard.h"
#include "mouse.h"
#include "pit.h"
#include "vfs.h"
#include "storage.h"
#include "system_install.h"
#include "ata.h"
#include "cpu.h"
#include "string.h"
#include "stdio.h"
#include "vectras_boot_test.h"

namespace cos_installer {
namespace {

enum Flow { INSTALL_FLOW, OOBE_FLOW };

static Flow g_flow;
static int g_page;
static int g_screen_w;
static int g_screen_h;
static bool g_done;
static bool g_license_accepted;
static bool g_target_x64;
static bool g_target_arch_saved;
static bool g_language_russian;
static int g_install_drive_index = -1;
static bool g_install_scan_started;
static bool g_install_acknowledged;
static int g_region;
static int g_keyboard;
static char g_profile[41];
static size_t g_profile_length;
static bool g_name_focus;
static bool g_saved_profile;
static bool g_setup_complete;
static bool g_dirty;
static uint32_t g_last_draw;
static bool g_mouse_was_down;

static int min_i(int a, int b) { return a < b ? a : b; }

static const char* tr(const char* ru, const char* en) {
    return g_language_russian ? ru : en;
}

static bool target_x86_64_supported() {
#if defined(__x86_64__)
    return true;
#else
    const cpu_info_t* cpu = cpu_get_info();
    return cpu && (cpu->features_ext_edx & (1U << 29)) != 0; /* CPUID long-mode bit */
#endif
}

static void copy_text(char* out, size_t size, const char* value) {
    if (!out || !size) return;
    if (!value) value = "";
    size_t n = strlen(value);
    if (n >= size) n = size - 1;
    memcpy(out, value, n);
    out[n] = '\0';
}

static bool config_value(const vfs_node_t* node, const char* key,
                         char* out, size_t out_size) {
    if (!node || !key || !out || !out_size || node->type != VFS_TYPE_FILE ||
        !node->data || (node->flags & VFS_NODE_FLAG_BINARY)) return false;
    size_t key_len = strlen(key);
    uint32_t cursor = 0;
    while (cursor < node->size) {
        uint32_t end = cursor;
        while (end < node->size && node->data[end] != '\n' && node->data[end] != '\r') ++end;
        if (end - cursor > key_len && memcmp(node->data + cursor, key, key_len) == 0 &&
            node->data[cursor + key_len] == '=') {
            size_t n = end - cursor - key_len - 1;
            if (n >= out_size) n = out_size - 1;
            memcpy(out, node->data + cursor + key_len + 1, n);
            out[n] = '\0';
            return true;
        }
        cursor = end;
        while (cursor < node->size && (node->data[cursor] == '\n' || node->data[cursor] == '\r')) ++cursor;
    }
    return false;
}

static void load_preferences() {
    const vfs_node_t* locale = vfs_get_node(vfs_resolve("/etc/locale.conf", 0));
    char value[96];
    g_saved_profile = false;
    g_setup_complete = false;
    if (config_value(locale, "LANG", value, sizeof(value))) {
        if (strncmp(value, "ru", 2) == 0) g_language_russian = true;
        else if (strncmp(value, "en", 2) == 0) g_language_russian = false;
    }
    if (config_value(locale, "REGION", value, sizeof(value))) {
        if (strcmp(value, "KZ") == 0) g_region = 1;
        else if (strcmp(value, "BY") == 0) g_region = 2;
        else if (strcmp(value, "US") == 0) g_region = 3;
        else if (strcmp(value, "001") == 0) g_region = 4;
        else g_region = 0;
    } else g_region = g_language_russian ? 0 : 3;
    if (config_value(locale, "KEYBOARD", value, sizeof(value)))
        g_keyboard = strcmp(value, "us") == 0 ? 1 : 0;
    else g_keyboard = g_language_russian ? 0 : 1;
    g_target_arch_saved = config_value(locale, "TARGET_ARCH", value, sizeof(value)) &&
                          (strcmp(value, "x86_64") == 0 || strcmp(value, "i386") == 0);
    g_target_x64 = g_target_arch_saved && strcmp(value, "x86_64") == 0;
    if (config_value(locale, "PROFILE_NAME", value, sizeof(value)) && value[0]) {
        copy_text(g_profile, sizeof(g_profile), value);
        g_profile_length = strlen(g_profile);
        g_saved_profile = true;
    } else {
        copy_text(g_profile, sizeof(g_profile), "User");
        g_profile_length = strlen(g_profile);
    }
    if (config_value(locale, "SETUP_COMPLETE", value, sizeof(value)) &&
        strcmp(value, "1") == 0) {
        g_setup_complete = true;
    } else {
        /* Older C_OSFS snapshots used PROFILE_NAME as the completion marker. */
        g_setup_complete = g_saved_profile;
    }
}

static void draw_center_text(int x, int y, int w, int h, const char* text,
                             int size, uint32_t color, cos_gfx::FontFace face = cos_gfx::FONT_REGULAR) {
    int tw = cos_raylib_ui::text_width(text, size, face);
    int th = cos_raylib_ui::font_line_height(size, face);
    cos_raylib_ui::draw_text(x + (w - tw) / 2, y + (h - th) / 2, text, size, color, face);
}

static bool hit(int x, int y, int rx, int ry, int rw, int rh) {
    return cos_ran_ui_point_in_rect(x, y, rx, ry, rw, rh) != 0;
}

static cos_gfx::Rect setup_card_rect() {
    const int card_w = min_i(940, g_screen_w - 36);
    const int card_h = min_i(570, g_screen_h - 36);
    return {(g_screen_w - card_w) / 2, (g_screen_h - card_h) / 2, card_w, card_h};
}

static cos_gfx::Rect setup_content_rect() {
    const cos_gfx::Rect card = setup_card_rect();
    return {card.x + 40, card.y + 158, card.w - 80, card.h};
}

static cos_gfx::Rect install_drive_rect(int index) {
    const cos_gfx::Rect content = setup_content_rect();
    const int cell_w = (content.w - 12) / 2;
    return {content.x + (index % 2) * (cell_w + 12),
            content.y + 58 + (index / 2) * 48, cell_w, 42};
}

static cos_gfx::Rect install_ack_rect() {
    const cos_gfx::Rect content = setup_content_rect();
    return {content.x, content.y + 270, 26, 26};
}

static cos_gfx::Rect install_live_button_rect() {
    const cos_gfx::Rect card = setup_card_rect();
    return {card.x + card.w - 322, card.y + card.h - 68, 142, 42};
}

static cos_gfx::Rect install_action_button_rect() {
    const cos_gfx::Rect card = setup_card_rect();
    return {card.x + card.w - 174, card.y + card.h - 68, 144, 42};
}

static cos_gfx::Rect setup_pointer_rect(int x, int y) {
    return {x - 2, y - 2, 28, 28};
}

static bool pointer_visible_in_setup(int x, int y) {
    const cos_gfx::Rect card = setup_card_rect();
    /* Keep the cursor damage region inside the card while clipping redraws. */
    return x - 2 >= card.x && y - 2 >= card.y &&
           x + 26 <= card.x + card.w && y + 26 <= card.y + card.h;
}

static void draw_button(int x, int y, int w, int h, const char* label, bool primary) {
    uint32_t bg = primary ? 0x7138C8U : 0xFFFFFFU;
    uint32_t fg = primary ? 0xFFFFFFU : 0x111015U;
    cos_raylib_ui::fill_round_rect({x, y, w, h}, 5, bg);
    if (!primary) cos_raylib_ui::stroke_round_rect({x, y, w, h}, 5, 0xB4A7C4U, 1);
    draw_center_text(x, y, w, h, label, 14, fg, cos_gfx::FONT_MEDIUM);
}

static void draw_disabled_button(const cos_gfx::Rect& rect, const char* label) {
    cos_raylib_ui::fill_round_rect(rect, 5, 0xD4C7E5U);
    draw_center_text(rect.x, rect.y, rect.w, rect.h, label, 12, 0x80778CU,
                     cos_gfx::FONT_MEDIUM);
}

static void draw_paragraph(const char* text, int x, int y, int width, int max_lines,
                           int size, uint32_t color) {
    if (!text || width <= 0 || max_lines <= 0) return;
    int line_h = cos_raylib_ui::font_line_height(size);
    char line[256];
    size_t used = 0;
    const char* p = text;
    int drawn = 0;
    while (*p && drawn < max_lines) {
        if (*p == '\r') { ++p; continue; }
        if (*p == '\n') {
            line[used] = '\0';
            cos_raylib_ui::draw_text(x, y + drawn * line_h, line, size, color);
            ++drawn; used = 0; ++p; continue;
        }
        if (*p == ' ' || *p == '\t') {
            if (used && line[used - 1] != ' ' && used < sizeof(line) - 1)
                line[used++] = ' ';
            ++p; continue;
        }
        const char* start = p;
        while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') ++p;
        size_t n = (size_t)(p - start);

        /* Keep both scratch strings bounded even for a single oversized word. */
        if (used >= sizeof(line) - 2) {
            line[used] = '\0';
            cos_raylib_ui::draw_text(x, y + drawn * line_h, line, size, color);
            ++drawn; used = 0;
            if (drawn >= max_lines) break;
        }
        char test[sizeof(line)];
        size_t test_len = used;
        if (test_len) test[test_len++] = ' ';
        size_t test_copy = sizeof(test) - test_len - 1;
        if (n > test_copy) n = test_copy;
        memcpy(test + test_len, start, n);
        test[test_len + n] = '\0';
        if (used && cos_raylib_ui::text_width(test, size) > width) {
            line[used] = '\0';
            cos_raylib_ui::draw_text(x, y + drawn * line_h, line, size, color);
            ++drawn; used = 0;
            if (drawn >= max_lines) break;
        }
        if (used) line[used++] = ' ';
        size_t line_copy = sizeof(line) - used - 1;
        if (n > line_copy) n = line_copy;
        memcpy(line + used, start, n);
        used += n;
    }
    if (used && drawn < max_lines) {
        line[used] = '\0';
        cos_raylib_ui::draw_text(x, y + drawn * line_h, line, size, color);
    }
}

static const char* region_name(int index) {
    static const char* ru[] = {"Россия", "Казахстан", "Беларусь", "США", "Другой регион"};
    static const char* en[] = {"Russian Federation", "Kazakhstan", "Belarus", "United States", "Other region"};
    return g_language_russian ? ru[index % 5] : en[index % 5];
}

static const char* region_code() {
    static const char* codes[] = {"RU", "KZ", "BY", "US", "001"};
    return codes[g_region >= 0 && g_region < 5 ? g_region : 4];
}

static const char* keyboard_name(int index) {
    return index == 0 ? tr("Русская раскладка", "Russian layout")
                      : tr("Английская (US)", "English (US)");
}

static const char* storage_description() {
    switch (storage_get_state()) {
        case STORAGE_STATE_MOUNTED:
            return tr("Найден C_OSFS: файлы и параметры сохраняются отдельно от загрузочного образа.",
                      "C_OSFS is mounted; files and settings are stored separately from the boot image.");
        case STORAGE_STATE_SCANNING:
            return tr("Проверяется, полностью ли пустой диск; пока изменения хранятся в RAM.",
                      "Checking whether the disk is fully blank; changes remain in RAM for now.");
        case STORAGE_STATE_BLANK:
            return tr("Пустой raw IDE-диск доступен для Live-снимков C_OSFS; для установки ОС нужен диск от 128 МиБ.",
                      "The blank raw IDE disk can hold Live C_OSFS snapshots; system installation needs a disk of at least 128 MiB.");
        case STORAGE_STATE_NO_DEVICE:
            return tr("ATA-диск не обнаружен: этот Live-сеанс будет использовать RAM-only VFS.",
                      "No ATA disk was detected; this Live session uses a RAM-only VFS.");
        case STORAGE_STATE_UNSUPPORTED_DEVICE:
            return tr("Носитель не поддерживается и будет оставлен без изменений; используется RAM.",
                      "The disk is unsupported and will be left untouched; the session uses RAM.");
        case STORAGE_STATE_IO_ERROR:
            return tr("ATA сообщил об ошибке. Проверьте состояние диска; новые изменения могут остаться только в RAM.",
                      "ATA reported an I/O error. Check the disk; new changes may remain in RAM.");
        case STORAGE_STATE_NO_SPACE:
            return tr("C_OSFS заполнен. Последний подтвержденный снимок остается на диске.",
                      "C_OSFS is full. The last committed snapshot remains on disk.");
        default:
            return tr("Диск не распознан и останется без изменений; файлы этого запуска находятся в RAM.",
                      "The disk is unrecognized and will not be modified; this run's files stay in RAM.");
    }
}

static const char* install_status_text(char* text, size_t text_size) {
    const uint32_t progress = system_install_get_progress();
    switch (system_install_get_state()) {
        case SYSTEM_INSTALL_MEDIA_UNAVAILABLE:
            return tr("Образ установки не найден в ISO.",
                      "The install image is not bundled in this ISO.");
        case SYSTEM_INSTALL_IDLE:
            return ata_get_drive_count() == 0
                ? tr("ATA-диск не обнаружен.", "No ATA disk was detected.")
                : tr("Выберите диск для проверки.", "Select a disk to scan.");
        case SYSTEM_INSTALL_SCANNING:
            snprintf(text, text_size, tr("Полная проверка диска: %u%%",
                                         "Scanning every disk sector: %u%%"), progress);
            return text;
        case SYSTEM_INSTALL_READY:
            return tr("Все сектора нулевые; можно безопасно записать загрузочный образ.",
                      "Every sector is zero; the boot image can be written safely.");
        case SYSTEM_INSTALL_NOT_BLANK:
            return tr("Диск содержит данные. Запись запрещена, ничего не изменено.",
                      "The disk contains data. Installation refused; nothing was changed.");
        case SYSTEM_INSTALL_TOO_SMALL:
            return tr("Нужен полностью пустой ATA-диск объёмом не менее 128 МиБ.",
                      "A completely blank ATA disk of at least 128 MiB is required.");
        case SYSTEM_INSTALL_UNSUPPORTED_SIZE:
            return tr("Полная ёмкость диска не проверяема через LBA28; установка запрещена.",
                      "Full disk capacity cannot be verified through LBA28; installation is refused.");
        case SYSTEM_INSTALL_IO_ERROR:
            return tr("Ошибка чтения диска; установка остановлена.",
                      "Disk read failed; installation stopped.");
        case SYSTEM_INSTALL_WRITING:
            snprintf(text, text_size, tr("Запись и проверка образа: %u%%",
                                         "Writing and verifying the image: %u%%"), progress);
            return text;
        case SYSTEM_INSTALL_COMPLETE:
            return tr("Образ записан и проверен. Перезагрузите компьютер для запуска C_OS.",
                      "The image was written and verified. Reboot to start C_OS.");
        case SYSTEM_INSTALL_FAILED:
            return tr("Ошибка записи или проверки. Не извлекайте диск до перезагрузки.",
                      "Write or verification failed. Keep the disk connected until reboot.");
        default:
            return tr("Состояние установки неизвестно.", "Unknown installation state.");
    }
}

static void draw_setup(bool draw_background, int mouse_x, int mouse_y) {
    const vbe_mode_t* mode = vbe_get_mode();
    if (!mode || !mode->fb_ptr) return;
    if (draw_background) {
        cos_raylib_ui::clear(0xF1EAF8U);
        for (int y = 0; y < g_screen_h; y += 5) {
            uint8_t blend = (uint8_t)(y * 42 / (g_screen_h ? g_screen_h : 1));
            uint32_t color = ((0xF5U - blend / 3U) << 16) |
                             ((0xEDU - blend / 4U) << 8) | (0xE2U - blend / 5U);
            cos_raylib_ui::fill_rect({0, y, g_screen_w, min_i(5, g_screen_h - y)}, color);
        }
        cos_raylib_ui::draw_circle(g_screen_w - 50, 80, 240, 0xA86AE0U, 40);
    }

    const int card_w = min_i(940, g_screen_w - 36);
    const int card_h = min_i(570, g_screen_h - 36);
    const int card_x = (g_screen_w - card_w) / 2;
    const int card_y = (g_screen_h - card_h) / 2;
    if (draw_background)
        cos_raylib_ui::fill_round_rect({card_x + 3, card_y + 5, card_w, card_h}, 8, 0x26000000U, 60);
    cos_raylib_ui::fill_round_rect({card_x, card_y, card_w, card_h}, 8, 0xFFFFFFU);
    cos_raylib_ui::stroke_round_rect({card_x, card_y, card_w, card_h}, 8, 0xD4C7E5U, 1);

    cos_raylib_ui::draw_icon(cos_gfx::ICON_START, card_x + 32, card_y + 28, 42);
    cos_raylib_ui::draw_text(card_x + 92, card_y + 27, "C_OS 1.0 Setup", 23, 0x211B2FU, cos_gfx::FONT_MEDIUM);
    cos_raylib_ui::draw_text(card_x + 92, card_y + 58,
                       g_flow == INSTALL_FLOW ? tr("Предварительная Live-сборка", "Preview live build")
                                              : tr("Первоначальная настройка", "First-run setup"),
                       12, 0x625B6EU);

    const int step_count = g_flow == INSTALL_FLOW ? 4 : 3;
    const char* steps[4];
    if (g_flow == INSTALL_FLOW) {
        steps[0] = tr("Язык", "Language");
        steps[1] = tr("Условия", "Terms");
        steps[2] = tr("Система", "System");
        steps[3] = tr("Установка", "Install");
    } else {
        steps[0] = tr("Регион", "Region");
        steps[1] = tr("Клавиатура", "Keyboard");
        steps[2] = tr("Профиль", "Profile");
    }
    const int step_x = card_x + 28;
    const int step_y = card_y + 100;
    const int step_w = (card_w - 56) / step_count;
    const int step_font = step_count == 4 && card_w < 640 ? 9 : 12;
    const int step_text_inset = step_count == 4 && card_w < 640 ? 5 : 12;
    for (int i = 0; i < step_count; ++i) {
        const bool active = i == g_page;
        const bool complete = i < g_page;
        const uint32_t bg = active ? 0x7138C8U : (complete ? 0xE7D7F7U : 0xF5F2FAU);
        const uint32_t fg = active ? 0xFFFFFFU : (complete ? 0x5C3A90U : 0x80778CU);
        cos_raylib_ui::fill_round_rect({step_x + i * step_w, step_y, step_w - 10, 36}, 4, bg);
        char step[64]; snprintf(step, sizeof(step), "%u. %s", (unsigned)(i + 1), steps[i]);
        cos_raylib_ui::draw_text(step_x + i * step_w + step_text_inset,
                           step_y + 11, step, step_font, fg,
                           active ? cos_gfx::FONT_MEDIUM : cos_gfx::FONT_REGULAR);
    }

    const int content_x = card_x + 40;
    const int content_y = card_y + 158;
    const int content_w = card_w - 80;
    if (g_flow == INSTALL_FLOW && g_page == 0) {
        cos_raylib_ui::draw_text(content_x, content_y, tr("Выберите язык интерфейса", "Choose your interface language"),
                           22, 0x211B2FU, cos_gfx::FONT_MEDIUM);
        draw_paragraph(tr("Язык можно изменить позже в параметрах рабочего стола. Ввод с клавиатуры пока использует раскладку US.",
                          "You can change the interface language later in Settings. Keyboard input currently uses the US layout."),
                       content_x, content_y + 42, content_w, 3, 14, 0x645B70U);
        int choice_y = content_y + 112;
        int choice_w = (content_w - 16) / 2;
        for (int i = 0; i < 2; ++i) {
            bool selected = (i == 0) == g_language_russian;
            int xx = content_x + i * (choice_w + 16);
            cos_raylib_ui::fill_round_rect({xx, choice_y, choice_w, 94}, 6,
                                     selected ? 0xE9D9FFU : 0xFBFAFFU);
            cos_raylib_ui::stroke_round_rect({xx, choice_y, choice_w, 94}, 6,
                                       selected ? 0x7138C8U : 0xD4C7E5U, selected ? 2 : 1);
            draw_center_text(xx, choice_y + 10, choice_w, 44,
                             i == 0 ? "Русский" : "English", 18, 0x211B2FU,
                             cos_gfx::FONT_MEDIUM);
            draw_center_text(xx, choice_y + 52, choice_w, 24,
                             i == 0 ? "RU" : "US", 12, 0x655D70U);
        }
    } else if (g_flow == INSTALL_FLOW && g_page == 1) {
        cos_raylib_ui::draw_text(content_x, content_y, tr("Условия предварительной сборки", "Preview build terms"),
                           22, 0x211B2FU, cos_gfx::FONT_MEDIUM);
        cos_raylib_ui::fill_round_rect({content_x, content_y + 48, content_w, 190}, 6, 0xF1EAF8U);
        cos_raylib_ui::stroke_round_rect({content_x, content_y + 48, content_w, 190}, 6, 0xD4C7E5U, 1);
        const char* terms_lines[8];
        const int terms_line_count = 8;
        if (g_language_russian) {
            terms_lines[0] = "Live-система пока загружается из ISO.";
            terms_lines[1] = "Установка записывает гибридный";
            terms_lines[2] = "BIOS/UEFI-образ на весь диск.";
            terms_lines[3] = "Допускается лишь диск, где все";
            terms_lines[4] = "сектора проверены на нули.";
            terms_lines[5] = "Нужно минимум 128 МиБ; данные";
            terms_lines[6] = "C_OSFS будут храниться после";
            terms_lines[7] = "загрузочной области.";
        } else {
            terms_lines[0] = "The Live system currently boots from ISO.";
            terms_lines[1] = "Install writes a hybrid BIOS/UEFI";
            terms_lines[2] = "image to the entire target disk.";
            terms_lines[3] = "Only all-zero drives pass the full";
            terms_lines[4] = "sector-by-sector safety scan.";
            terms_lines[5] = "At least 128 MiB is required; C_OSFS";
            terms_lines[6] = "data is stored after the boot";
            terms_lines[7] = "image area.";
        }
        for (int i = 0; i < terms_line_count; ++i) {
            cos_raylib_ui::draw_text(content_x + 16, content_y + 64 + i * 20,
                               terms_lines[i], 12, 0x5A5662U);
        }
        cos_raylib_ui::fill_round_rect({content_x, content_y + 256, 26, 26}, 6,
                                  g_license_accepted ? 0x7138C8U : 0xFFFFFFU);
        cos_raylib_ui::stroke_round_rect({content_x, content_y + 256, 26, 26}, 6, 0x7138C8U, 1);
        if (g_license_accepted) {
            cos_raylib_ui::draw_line(content_x + 6, content_y + 269, content_x + 11, content_y + 274, 0xFFFFFFU, 2);
            cos_raylib_ui::draw_line(content_x + 11, content_y + 274, content_x + 21, content_y + 261, 0xFFFFFFU, 2);
        }
        cos_raylib_ui::draw_text(content_x + 40, content_y + 262,
            tr("Я понимаю: на диск будет записан загрузочный образ C_OS",
               "I understand a bootable C_OS image will be written to disk"),
            13, 0x2D2934U);
    } else if (g_flow == INSTALL_FLOW && g_page == 2) {
        const int title_size = content_w < 420 ? 17 : 22;
        cos_raylib_ui::draw_text(content_x, content_y,
                           tr("Выберите целевую систему", "Choose target system"),
                           title_size, 0x211B2FU, cos_gfx::FONT_MEDIUM);
#if defined(__x86_64__)
        const char* setup_mode = tr("Установщик запущен в 64-битном режиме; оба ядра включены в образ.",
                                    "The installer is running in 64-bit mode; both kernels are bundled.");
#else
        const char* setup_mode = tr("Первый этап установщика работает в 32-битном режиме; оба ядра включены в образ.",
                                    "The first setup stage runs in 32-bit mode; both kernels are bundled.");
#endif
        const bool x64_supported = target_x86_64_supported();
        const char* live_mode = x64_supported
            ? tr("Выбранная архитектура будет установлена только на полностью пустой диск от 128 МиБ. Можно отказаться и продолжить Live-сеанс.",
                 "The selected architecture installs only to an entirely blank disk of at least 128 MiB. You can instead continue in Live mode.")
            : tr("Этот процессор не поддерживает long mode: доступна только установка i386.",
                 "This CPU does not support long mode; only i386 installation is available.");
        draw_paragraph(setup_mode, content_x, content_y + 40, content_w,
                       3, 13, 0x645B70U);
        const int choice_y = content_y + 108;
        const int choice_w = (content_w - 16) / 2;
        const int choice_h = 104;
        for (int i = 0; i < 2; ++i) {
            const int xx = content_x + i * (choice_w + 16);
            const bool enabled = i == 0 || x64_supported;
            const bool selected = (i == 1) == g_target_x64;
            const uint32_t background = !enabled ? 0xF0EDF7U
                : selected ? 0xE9D9FFU : 0xFBFAFFU;
            const uint32_t border = enabled && selected ? 0x7138C8U : 0xD4C7E5U;
            const uint32_t foreground = enabled ? 0x211B2FU : 0x80778CU;
            cos_raylib_ui::fill_round_rect({xx, choice_y, choice_w, choice_h}, 6, background);
            cos_raylib_ui::stroke_round_rect({xx, choice_y, choice_w, choice_h}, 6,
                                       border, enabled && selected ? 2 : 1);
            draw_center_text(xx, choice_y + 10, choice_w, 48,
                             i == 0 ? "32-bit" : "64-bit", 21,
                             foreground, cos_gfx::FONT_MEDIUM);
            draw_center_text(xx, choice_y + 58, choice_w, 26,
                             i == 0 ? "i386" : "x86_64", 12, 0x645B70U);
            if (!enabled)
                draw_center_text(xx, choice_y + 82, choice_w, 16,
                                 tr("нет long mode", "no long mode"), 9, 0x9B3030U);
        }
        draw_paragraph(live_mode, content_x, content_y + 230, content_w,
                       4, 12, 0x645B70U);
    } else if (g_flow == INSTALL_FLOW && g_page == 3) {
        cos_raylib_ui::draw_text(content_x, content_y, tr("Установка C_OS", "Install C_OS"),
                           22, 0x211B2FU, cos_gfx::FONT_MEDIUM);
        cos_raylib_ui::draw_text(content_x, content_y + 32,
                           g_target_x64
                               ? tr("Целевая система: 64-bit (x86_64)", "Target system: 64-bit (x86_64)")
                               : tr("Целевая система: 32-bit (i386)", "Target system: 32-bit (i386)"),
                           12, 0x645B70U, cos_gfx::FONT_MEDIUM);

        const int drive_count = ata_get_drive_count();
        if (drive_count == 0) {
            cos_raylib_ui::fill_round_rect({content_x, content_y + 58, content_w, 42}, 5, 0xF0EDF7U);
            cos_raylib_ui::draw_text(content_x + 12, content_y + 72,
                               tr("ATA-диск не обнаружен", "No ATA disk detected"),
                               12, 0x645B70U);
        }
        for (int i = 0; i < drive_count && i < ATA_MAX_DRIVES; ++i) {
            const ata_drive_t* drive = ata_get_drive(i);
            if (!drive) continue;
            const cos_gfx::Rect r = install_drive_rect(i);
            const bool selected = i == g_install_drive_index;
            cos_raylib_ui::fill_round_rect(r, 5, selected ? 0xE9D9FFU : 0xFBFAFFU);
            cos_raylib_ui::stroke_round_rect(r, 5, selected ? 0x7138C8U : 0xD4C7E5U,
                                       selected ? 2 : 1);
            char model[64];
            snprintf(model, sizeof(model), "%s", drive->model[0] ? drive->model : "ATA device");
            cos_raylib_ui::draw_text(r.x + 10, r.y + 5, model, 11, 0x211B2FU,
                               selected ? cos_gfx::FONT_MEDIUM : cos_gfx::FONT_REGULAR);
            char details[64];
            snprintf(details, sizeof(details), "Drive %d  ·  %u MiB",
                     i + 1, drive->sector_count / 2048U);
            cos_raylib_ui::draw_text(r.x + 10, r.y + 23, details, 10, 0x645B70U);
        }

        char status_text[160];
        const system_install_state_t install_state = system_install_get_state();
        uint32_t status_color = install_state == SYSTEM_INSTALL_READY
            ? 0x1F6B43U
            : (install_state == SYSTEM_INSTALL_NOT_BLANK ||
               install_state == SYSTEM_INSTALL_UNSUPPORTED_SIZE ||
               install_state == SYSTEM_INSTALL_IO_ERROR ||
               install_state == SYSTEM_INSTALL_FAILED ? 0x9B3030U : 0x645B70U);
        cos_raylib_ui::fill_round_rect({content_x, content_y + 158, content_w, 28}, 4, 0xF0EDF7U);
        cos_raylib_ui::draw_text(content_x + 10, content_y + 166,
                           install_status_text(status_text, sizeof(status_text)),
                           11, status_color, cos_gfx::FONT_MEDIUM);
        cos_raylib_ui::fill_round_rect({content_x, content_y + 191, content_w, 7}, 3, 0xE1D9EBU);
        const uint32_t progress = system_install_get_progress();
        const int progress_width = (int)((uint64_t)content_w * progress / 100U);
        if (progress_width > 0)
            cos_raylib_ui::fill_round_rect({content_x, content_y + 191, progress_width, 7},
                                     3, 0x7138C8U);
        draw_paragraph(tr("Будет записан весь образ на выбранный диск. Проверяются все сектора; при любых данных установка отменяется.",
                          "The whole image is written to the selected disk. Every sector is scanned; any existing data aborts installation."),
                       content_x, content_y + 204, content_w, 2, 11, 0x645B70U);
        draw_paragraph(storage_description(), content_x, content_y + 232,
                       content_w, 2, 10, 0x80778CU);

        const cos_gfx::Rect ack = install_ack_rect();
        cos_raylib_ui::fill_round_rect(ack, 5, g_install_acknowledged ? 0x7138C8U : 0xFFFFFFU);
        cos_raylib_ui::stroke_round_rect(ack, 5, 0x7138C8U, 1);
        if (g_install_acknowledged) {
            cos_raylib_ui::draw_line(ack.x + 6, ack.y + 13, ack.x + 11, ack.y + 18, 0xFFFFFFU, 2);
            cos_raylib_ui::draw_line(ack.x + 11, ack.y + 18, ack.x + 21, ack.y + 5, 0xFFFFFFU, 2);
        }
        cos_raylib_ui::draw_text(ack.x + 38, ack.y + 7,
                           tr("Подтверждаю запись на выбранный пустой диск",
                              "Confirm writing to the selected blank disk"),
                           11, 0x2D2934U);
    } else if (g_flow == OOBE_FLOW && g_page == 0) {
        cos_raylib_ui::draw_text(content_x, content_y, tr("Язык и регион", "Language and region"),
                           22, 0x211B2FU, cos_gfx::FONT_MEDIUM);
        const int language_w = (content_w - 14) / 2;
        for (int i = 0; i < 2; ++i) {
            const int xx = content_x + i * (language_w + 14);
            const int yy = content_y + 32;
            const bool selected = (i == 0) == g_language_russian;
            cos_raylib_ui::fill_round_rect({xx, yy, language_w, 34}, 5,
                                     selected ? 0xE9D9FFU : 0xFBFAFFU);
            cos_raylib_ui::stroke_round_rect({xx, yy, language_w, 34}, 5,
                                       selected ? 0x7138C8U : 0xD4C7E5U,
                                       selected ? 2 : 1);
            draw_center_text(xx, yy, language_w, 34,
                             i == 0 ? "Русский" : "English", 13, 0x211B2FU,
                             selected ? cos_gfx::FONT_MEDIUM : cos_gfx::FONT_REGULAR);
        }
        cos_raylib_ui::draw_text(content_x, content_y + 74,
                           tr("Страна или регион", "Country or region"),
                           14, 0x645B70U, cos_gfx::FONT_MEDIUM);
        const int cols = content_w > 240 ? 2 : 1;
        const int region_w = (content_w - (cols - 1) * 14) / cols;
        for (int i = 0; i < 5; ++i) {
            const int xx = content_x + (i % cols) * (region_w + 14);
            const int yy = content_y + 94 + (i / cols) * 36;
            const bool selected = i == g_region;
            cos_raylib_ui::fill_round_rect({xx, yy, region_w, 32}, 5,
                                     selected ? 0xE9D9FFU : 0xFBFAFFU);
            cos_raylib_ui::stroke_round_rect({xx, yy, region_w, 32}, 5,
                                       selected ? 0x7138C8U : 0xD4C7E5U,
                                       selected ? 2 : 1);
            draw_center_text(xx, yy, region_w, 32, region_name(i), 12, 0x211B2FU,
                             selected ? cos_gfx::FONT_MEDIUM : cos_gfx::FONT_REGULAR);
        }
    } else if (g_flow == OOBE_FLOW && g_page == 1) {
        cos_raylib_ui::draw_text(content_x, content_y, tr("Предпочитаемая раскладка", "Preferred keyboard layout"),
                           22, 0x211B2FU, cos_gfx::FONT_MEDIUM);
        int card_w = (content_w - 18) / 2;
        for (int i = 0; i < 2; ++i) {
            int xx = content_x + i * (card_w + 18);
            bool selected = i == g_keyboard;
            cos_raylib_ui::fill_round_rect({xx, content_y + 58, card_w, 112}, 6,
                                     selected ? 0xE9D9FFU : 0xFBFAFFU);
            cos_raylib_ui::stroke_round_rect({xx, content_y + 58, card_w, 112}, 6,
                                       selected ? 0x7138C8U : 0xD4C7E5U, selected ? 2 : 1);
            draw_center_text(xx, content_y + 69, card_w, 46, keyboard_name(i), 16,
                             0x211B2FU, cos_gfx::FONT_MEDIUM);
            draw_center_text(xx, content_y + 116, card_w, 34,
                             i == 0 ? "ЙЦУКЕН · RU" : "QWERTY · US", 12, 0x645B70U);
        }
        draw_paragraph(tr("Выбор сохраняется в профиле; смена раскладки ввода в этой сборке пока не реализована.",
                          "The preference is saved to your profile; live keyboard layout switching is not implemented yet."),
                       content_x, content_y + 194, content_w, 3, 13, 0x645B70U);
    } else {
        cos_raylib_ui::draw_text(content_x, content_y, tr("Имя профиля", "Profile name"),
                           22, 0x211B2FU, cos_gfx::FONT_MEDIUM);
        int field_y = content_y + 58;
        cos_raylib_ui::fill_round_rect({content_x, field_y, min_i(content_w, 580), 52}, 5,
                                  g_name_focus ? 0xF9FBFFU : 0xFFFFFFU);
        cos_raylib_ui::stroke_round_rect({content_x, field_y, min_i(content_w, 580), 52}, 5,
                                   g_name_focus ? 0x7138C8U : 0xB4A7C4U, g_name_focus ? 2 : 1);
        cos_raylib_ui::draw_text(content_x + 16, field_y + 17,
                           g_profile[0] ? g_profile : tr("Введите имя", "Enter a name"),
                           15, g_profile[0] ? 0x111015U : 0x80778CU);
        if (g_name_focus && (pit_get_ticks() / 500U) % 2U == 0) {
            int cx = content_x + 16 + cos_raylib_ui::text_width(g_profile, 15);
            cos_raylib_ui::fill_rect({cx, field_y + 14, 1, 22}, 0x7138C8U);
        }
        draw_paragraph(tr("Введите имя физической клавиатурой. Оно будет сохранено вместе с настройками, если C_OSFS доступен.",
                          "Type a name with the physical keyboard. It is saved with your preferences when C_OSFS is available."),
                       content_x, field_y + 78, content_w - 16, 3, 13, 0x645B70U);
        if (g_saved_profile) {
            cos_raylib_ui::draw_text(content_x, field_y + 146, tr("Найден сохраненный профиль; можно оставить его без изменений.",
                                                           "A saved profile was found; you can keep it unchanged."),
                               12, 0x645B70U);
        }
    }

    const int footer_y = card_y + card_h - 68;
    const system_install_state_t install_state = system_install_get_state();
    const bool install_in_progress = install_state == SYSTEM_INSTALL_WRITING;
    const bool install_complete = install_state == SYSTEM_INSTALL_COMPLETE;
    if (g_page > 0 && !(g_flow == INSTALL_FLOW && g_page == 3 &&
                        (install_in_progress || install_complete))) {
        draw_button(card_x + 30, footer_y, 110, 42,
                    tr("Назад", "Back"), false);
    }
    if (g_flow == INSTALL_FLOW && g_page == 1 && !g_license_accepted) {
        cos_raylib_ui::fill_round_rect({card_x + card_w - 198, footer_y, 168, 42}, 5, 0xD4C7E5U);
        draw_center_text(card_x + card_w - 198, footer_y, 168, 42,
                         tr("Примите условия", "Accept terms"), 12, 0x655D70U);
    } else if (g_flow == INSTALL_FLOW && g_page == 3) {
        const cos_gfx::Rect live_button = install_live_button_rect();
        const cos_gfx::Rect action_button = install_action_button_rect();
        if (install_complete) {
            draw_button(action_button.x, action_button.y, action_button.w, action_button.h,
                        tr("Перезагрузить", "Reboot"), true);
        } else {
            if (install_in_progress) {
                draw_disabled_button(live_button, tr("Запись...", "Writing..."));
                draw_disabled_button(action_button, tr("Запись...", "Writing..."));
            } else {
                draw_button(live_button.x, live_button.y, live_button.w, live_button.h,
                            tr("Продолжить Live", "Continue Live"), false);
                if (install_state == SYSTEM_INSTALL_READY && g_install_acknowledged) {
                    draw_button(action_button.x, action_button.y,
                                action_button.w, action_button.h,
                                tr("Установить", "Install now"), true);
                } else {
                    draw_disabled_button(action_button, tr("Установить", "Install now"));
                }
            }
        }
    } else {
        const int last_page = g_flow == INSTALL_FLOW ? 3 : 2;
        const char* next = tr("Далее", "Next");
        if (g_page == last_page)
            next = g_flow == INSTALL_FLOW ? tr("Продолжить Live", "Continue Live")
                                          : tr("Готово", "Finish");
        draw_button(card_x + card_w - 174, footer_y, 144, 42, next, true);
    }
    const char* hint = tr("Enter — продолжить · Esc — назад", "Enter — continue · Esc — back");
    cos_raylib_ui::draw_text(card_x + 30, card_y + card_h - 27, hint, 10, 0x6C6476U);
    if (pointer_visible_in_setup(mouse_x, mouse_y))
        cos_raylib_ui::draw_pointer(mouse_x, mouse_y);
    (void)mode;
}

struct SetupDrawContext {
    bool draw_background;
    int mouse_x;
    int mouse_y;
};

static void paint_setup(void* userdata) {
    const SetupDrawContext* context = (const SetupDrawContext*)userdata;
    if (!context) return;
    draw_setup(context->draw_background, context->mouse_x, context->mouse_y);
}

static void save_preferences() {
    g_theme.russian_ui = g_language_russian;
    int etc = vfs_resolve("/etc", 0);
    if (etc < 0) etc = vfs_mkdir(0, "etc");
    if (etc < 0) return;
    int idx = vfs_resolve("/etc/locale.conf", 0);
    if (idx < 0) idx = vfs_create_file(etc, "locale.conf", "");
    if (idx < 0) return;
    const char* lang = g_language_russian ? "ru_RU.UTF-8" : "en_US.UTF-8";
    const char* keyboard = g_keyboard == 0 ? "ru" : "us";
    const char* target_arch = g_target_x64 ? "x86_64" : "i386";
    char contents[256];
    int length = snprintf(contents, sizeof(contents),
                          "LANG=%s\nREGION=%s\nKEYBOARD=%s\nTARGET_ARCH=%s\n"
                          "PROFILE_NAME=%s\nSETUP_COMPLETE=1\n",
                          lang, region_code(), keyboard, target_arch,
                          g_profile[0] ? g_profile : "User");
    if (length > 0 && (size_t)length < sizeof(contents) &&
        vfs_write_file(idx, contents, (uint32_t)length)) {
        g_saved_profile = true;
        g_setup_complete = true;
#ifdef VECTRAS_BOOT_TEST
        vectras_boot_test_report(g_target_x64
            ? "installer-target-x86_64-saved"
            : "installer-target-i386-saved");
#endif
    }
    int host = vfs_resolve("/etc/hostname", 0);
    if (host >= 0) (void)vfs_write_file(host, "c-os\n", 5);
    g_done = true;
}

static void next_page() {
    if (g_flow == INSTALL_FLOW && g_page == 1 && !g_license_accepted) return;
    if (g_flow == INSTALL_FLOW && g_page == 3) {
        const system_install_state_t state = system_install_get_state();
        if (state == SYSTEM_INSTALL_WRITING) return;
        if (state == SYSTEM_INSTALL_COMPLETE) {
            system_reboot();
            return;
        }
        system_install_scan_cancel();
        g_install_scan_started = false;
        g_install_acknowledged = false;
        g_done = true; /* Continue in the Live session without installing. */
        return;
    }
    const int last_page = g_flow == INSTALL_FLOW ? 3 : 2;
    if (g_page < last_page) {
        ++g_page;
        g_dirty = true;
        return;
    }
    if (g_flow == INSTALL_FLOW) {
        g_done = true;
    } else {
        save_preferences();
    }
}

static void previous_page() {
    if (g_flow == INSTALL_FLOW && g_page == 3) {
        const system_install_state_t state = system_install_get_state();
        if (state == SYSTEM_INSTALL_WRITING || state == SYSTEM_INSTALL_COMPLETE) return;
        system_install_scan_cancel();
        g_install_scan_started = false;
        g_install_acknowledged = false;
    }
    if (g_page > 0) {
        --g_page;
        g_dirty = true;
    }
}

static void click_at(int x, int y) {
    const int card_w = min_i(940, g_screen_w - 36);
    const int card_h = min_i(570, g_screen_h - 36);
    const int card_x = (g_screen_w - card_w) / 2;
    const int card_y = (g_screen_h - card_h) / 2;
    const int footer_y = card_y + card_h - 68;
    const int content_x = card_x + 40;
    const int content_y = card_y + 158;
    const int content_w = card_w - 80;

    if (g_flow == INSTALL_FLOW && g_page == 0) {
        int choice_w = (content_w - 16) / 2;
        int choice_y = content_y + 112;
        if (hit(x, y, content_x, choice_y, choice_w, 94)) {
            if (!g_language_russian) { g_language_russian = true; g_dirty = true; }
            return;
        }
        if (hit(x, y, content_x + choice_w + 16, choice_y, choice_w, 94)) {
            if (g_language_russian) { g_language_russian = false; g_dirty = true; }
            return;
        }
    } else if (g_flow == INSTALL_FLOW && g_page == 1) {
        if (hit(x, y, content_x, content_y + 248, content_w, 44)) {
            g_license_accepted = !g_license_accepted;
            g_dirty = true;
            return;
        }
    } else if (g_flow == INSTALL_FLOW && g_page == 2) {
        const int choice_w = (content_w - 16) / 2;
        const int choice_y = content_y + 108;
        if (hit(x, y, content_x, choice_y, choice_w, 104)) {
            if (g_target_x64) { g_target_x64 = false; g_dirty = true; }
#ifdef VECTRAS_BOOT_TEST
            vectras_boot_test_report("installer-target-i386-selected");
#endif
            return;
        }
        if (hit(x, y, content_x + choice_w + 16, choice_y, choice_w, 104)) {
            if (!target_x86_64_supported()) return;
            if (!g_target_x64) { g_target_x64 = true; g_dirty = true; }
#ifdef VECTRAS_BOOT_TEST
            vectras_boot_test_report("installer-target-x86_64-selected");
#endif
            return;
        }
    } else if (g_flow == INSTALL_FLOW && g_page == 3) {
        const system_install_state_t state = system_install_get_state();
        if (state == SYSTEM_INSTALL_WRITING) return;
        if (state == SYSTEM_INSTALL_COMPLETE) {
            const cos_gfx::Rect action = install_action_button_rect();
            if (hit(x, y, action.x, action.y, action.w, action.h)) system_reboot();
            return;
        }
        for (int i = 0; i < ata_get_drive_count() && i < ATA_MAX_DRIVES; ++i) {
            const cos_gfx::Rect drive_rect = install_drive_rect(i);
            if (hit(x, y, drive_rect.x, drive_rect.y, drive_rect.w, drive_rect.h)) {
                if (g_install_drive_index != i) {
                    g_install_drive_index = i;
                    system_install_scan_start(i);
                    g_install_scan_started = true;
                    g_install_acknowledged = false;
                    g_dirty = true;
                }
                return;
            }
        }
        const cos_gfx::Rect ack = install_ack_rect();
        if (state == SYSTEM_INSTALL_READY &&
            hit(x, y, ack.x, ack.y, content_w, ack.h)) {
            g_install_acknowledged = !g_install_acknowledged;
            g_dirty = true;
            return;
        }
        const cos_gfx::Rect action = install_action_button_rect();
        if (hit(x, y, action.x, action.y, action.w, action.h)) {
            if (state == SYSTEM_INSTALL_READY && g_install_acknowledged &&
                system_install_begin(g_install_drive_index,
                    g_target_x64 ? SYSTEM_INSTALL_ARCH_X86_64 : SYSTEM_INSTALL_ARCH_I386)) {
                g_dirty = true;
#ifdef VECTRAS_BOOT_TEST
                vectras_boot_test_report("installer-disk-install-started");
#endif
            }
            return;
        }
        const cos_gfx::Rect live = install_live_button_rect();
        if (hit(x, y, live.x, live.y, live.w, live.h)) {
            next_page();
            return;
        }
    } else if (g_flow == OOBE_FLOW && g_page == 0) {
        const int language_w = (content_w - 14) / 2;
        for (int i = 0; i < 2; ++i) {
            const int xx = content_x + i * (language_w + 14);
            if (hit(x, y, xx, content_y + 32, language_w, 34)) {
                const bool russian = i == 0;
                if (g_language_russian != russian) {
                    g_language_russian = russian;
                    g_dirty = true;
                }
                return;
            }
        }
        const int cols = content_w > 240 ? 2 : 1;
        const int region_w = (content_w - (cols - 1) * 14) / cols;
        for (int i = 0; i < 5; ++i) {
            const int xx = content_x + (i % cols) * (region_w + 14);
            const int yy = content_y + 94 + (i / cols) * 36;
            if (hit(x, y, xx, yy, region_w, 32)) {
                if (g_region != i) { g_region = i; g_dirty = true; }
                return;
            }
        }
    } else if (g_flow == OOBE_FLOW && g_page == 1) {
        int card_w_choice = (content_w - 18) / 2;
        if (hit(x, y, content_x, content_y + 58, card_w_choice, 112)) {
            if (g_keyboard != 0) { g_keyboard = 0; g_dirty = true; }
            return;
        }
        if (hit(x, y, content_x + card_w_choice + 18, content_y + 58, card_w_choice, 112)) {
            if (g_keyboard != 1) { g_keyboard = 1; g_dirty = true; }
            return;
        }
    } else if (g_flow == OOBE_FLOW && g_page == 2) {
        if (hit(x, y, content_x, content_y + 52, min_i(content_w, 580), 58)) {
            if (!g_name_focus) { g_name_focus = true; g_dirty = true; }
            return;
        }
    }

    if (hit(x, y, card_x + 30, footer_y, 110, 42) && g_page > 0) {
        previous_page();
        return;
    }
    if (hit(x, y, card_x + card_w - 174, footer_y, 144, 42)) next_page();
}

#ifdef VECTRAS_BOOT_TEST
static void test_click_language_russian() {
    int card_w = min_i(940, g_screen_w - 36);
    int card_x = (g_screen_w - card_w) / 2;
    int content_x = card_x + 40;
    int card_h = min_i(570, g_screen_h - 36);
    int content_y = (g_screen_h - card_h) / 2 + 158;
    int choice_w = (card_w - 80 - 16) / 2;
    int choice_y = content_y + 112;
    click_at(content_x + choice_w / 2, choice_y + 47);
}

static void test_click_terms_checkbox() {
    int card_w = min_i(940, g_screen_w - 36);
    int card_x = (g_screen_w - card_w) / 2;
    int content_x = card_x + 40;
    int card_h = min_i(570, g_screen_h - 36);
    int content_y = (g_screen_h - card_h) / 2 + 158;
    click_at(content_x + 10, content_y + 270);
}
#endif

#if defined(VECTRAS_BOOT_TEST) || defined(SYSTEM_INSTALL_BOOT_TEST)
static void test_click_target_arch_x64() {
    int card_w = min_i(940, g_screen_w - 36);
    int card_x = (g_screen_w - card_w) / 2;
    int content_x = card_x + 40;
    int content_w = card_w - 80;
    int card_h = min_i(570, g_screen_h - 36);
    int content_y = (g_screen_h - card_h) / 2 + 158;
    int choice_w = (content_w - 16) / 2;
    int choice_y = content_y + 108;
    click_at(content_x + choice_w + 16 + choice_w / 2, choice_y + 52);
}

static void test_click_target_arch_i386() {
    int card_w = min_i(940, g_screen_w - 36);
    int card_x = (g_screen_w - card_w) / 2;
    int content_x = card_x + 40;
    int card_w_inner = card_w - 80;
    int card_h = min_i(570, g_screen_h - 36);
    int content_y = (g_screen_h - card_h) / 2 + 158;
    int choice_w = (card_w_inner - 16) / 2;
    int choice_y = content_y + 108;
    click_at(content_x + choice_w / 2, choice_y + 52);
}
#endif

#ifdef VECTRAS_BOOT_TEST
static void test_click_next_button() {
    if (g_flow == INSTALL_FLOW && g_page == 3) {
        const cos_gfx::Rect live = install_live_button_rect();
        click_at(live.x + live.w / 2, live.y + live.h / 2);
        return;
    }
    int card_w = min_i(940, g_screen_w - 36);
    int card_x = (g_screen_w - card_w) / 2;
    int card_h = min_i(570, g_screen_h - 36);
    int card_y = (g_screen_h - card_h) / 2;
    int footer_y = card_y + card_h - 68;
    click_at(card_x + card_w - 102, footer_y + 21);
}
#endif

static void handle_key(const key_event_t& ev) {
    if (!ev.pressed) return;
    if (ev.key == KEY_LEFT || ev.key == KEY_UP) {
        if (g_flow == INSTALL_FLOW && g_page == 0) g_language_russian = !g_language_russian;
        else if (g_flow == INSTALL_FLOW && g_page == 2) g_target_x64 = false;
        else if (g_flow == OOBE_FLOW && g_page == 0) {
            if (ev.shift) g_language_russian = !g_language_russian;
            else g_region = (g_region + 4) % 5;
        } else if (g_flow == OOBE_FLOW && g_page == 1) g_keyboard = (g_keyboard + 1) % 2;
        g_dirty = true; return;
    }
    if (ev.key == KEY_RIGHT || ev.key == KEY_DOWN) {
        if (g_flow == INSTALL_FLOW && g_page == 0) g_language_russian = !g_language_russian;
        else if (g_flow == INSTALL_FLOW && g_page == 2)
            g_target_x64 = target_x86_64_supported();
        else if (g_flow == OOBE_FLOW && g_page == 0) {
            if (ev.shift) g_language_russian = !g_language_russian;
            else g_region = (g_region + 1) % 5;
        } else if (g_flow == OOBE_FLOW && g_page == 1) g_keyboard = (g_keyboard + 1) % 2;
        g_dirty = true; return;
    }
    if (ev.ascii == 27) { previous_page(); return; }
    if (ev.ascii == '\n' || ev.ascii == '\r') {
        if (g_flow == INSTALL_FLOW && g_page == 1) g_license_accepted = true;
        else next_page();
        g_dirty = true;
        return;
    }
    if (g_flow == OOBE_FLOW && g_page == 2 && g_name_focus) {
        if (ev.ascii == '\b' || ev.key == KEY_DELETE) {
            if (g_profile_length) g_profile[--g_profile_length] = '\0';
            g_dirty = true; return;
        }
        if ((unsigned char)ev.ascii >= 32 && (unsigned char)ev.ascii < 127 &&
            g_profile_length + 1 < sizeof(g_profile)) {
            g_profile[g_profile_length++] = ev.ascii;
            g_profile[g_profile_length] = '\0';
            g_dirty = true;
        }
    }
}

#ifdef SYSTEM_INSTALL_BOOT_TEST
static const char* system_install_test_state_marker(system_install_state_t state) {
    switch (state) {
        case SYSTEM_INSTALL_MEDIA_UNAVAILABLE: return "system-install-state-media-unavailable";
        case SYSTEM_INSTALL_IDLE: return "system-install-state-idle";
        case SYSTEM_INSTALL_SCANNING: return "system-install-state-scanning";
        case SYSTEM_INSTALL_READY: return "system-install-state-ready";
        case SYSTEM_INSTALL_NOT_BLANK: return "system-install-state-not-blank";
        case SYSTEM_INSTALL_TOO_SMALL: return "system-install-state-too-small";
        case SYSTEM_INSTALL_UNSUPPORTED_SIZE: return "system-install-state-unsupported-size";
        case SYSTEM_INSTALL_IO_ERROR: return "system-install-state-io-error";
        case SYSTEM_INSTALL_WRITING: return "system-install-state-writing";
        case SYSTEM_INSTALL_COMPLETE: return "system-install-state-complete";
        case SYSTEM_INSTALL_FAILED: return "system-install-state-failed";
    }
    return "system-install-state-unknown";
}
#endif

static void pump(bool installer) {
    const vbe_mode_t* mode = vbe_get_mode();
    if (!mode || !mode->fb_ptr) return;
    g_screen_w = (int)mode->width;
    g_screen_h = (int)mode->height;
    InitWindow(g_screen_w, g_screen_h, installer ? "C_OS 1.0 Installer" : "C_OS 1.0 Welcome");
    if (!IsWindowReady()) {
#ifdef SYSTEM_INSTALL_BOOT_TEST
        vectras_boot_test_report("system-install-test-window-unavailable");
#endif
        return;
    }
#ifdef SYSTEM_INSTALL_BOOT_TEST
    vectras_boot_test_report("system-install-test-window-ready");
    /* Keep the scripted disk scan at the same uncapped PIT cadence as the
       pre-Raylib installer; software rasterization must not throttle PIO I/O. */
    SetTargetFPS(0);
#else
    SetTargetFPS(60);
#endif
    g_flow = installer ? INSTALL_FLOW : OOBE_FLOW;
    g_page = 0;
    g_done = false;
    g_dirty = true;
    g_name_focus = false;
    g_mouse_was_down = false;
    g_last_draw = 0;
    int last_mouse_x = -1;
    int last_mouse_y = -1;
    bool background_drawn = false;
    system_install_state_t rendered_install_state = (system_install_state_t)-1;
    uint32_t rendered_install_progress = UINT32_MAX;
#ifdef VECTRAS_BOOT_TEST
    int test_last_reported_page = -1;
    bool test_russian_page_reported = false;
    bool test_terms_reported = false;
    int test_last_auto_flow = -1;
    int test_last_auto_page = -1;
    bool test_last_auto_terms_accepted = false;
    bool test_last_auto_language_russian = false;
    bool test_disabled_next_attempted = false;
    bool test_architecture_selected = false;
    uint32_t test_auto_idle_start = 0;
    bool test_auto_idle_pending = false;
    static const char* install_page_events[] = {
        "installer-page-0", "installer-page-1", "installer-page-2", "installer-page-3"
    };
    static const char* oobe_page_events[] = {
        "oobe-page-0", "oobe-page-1", "oobe-page-2"
    };
#endif
#ifdef SYSTEM_INSTALL_BOOT_TEST
    bool test_system_install_started = false;
    bool test_system_install_reported = false;
    int test_system_install_last_page = -1;
    uint32_t test_system_install_page_start = 0;
    system_install_state_t test_system_install_last_reported_state =
        (system_install_state_t)-1;
    int test_system_install_progress_bucket = -1;
    vectras_boot_test_report("system-install-test-loop-start");
#endif
    while (!g_done) {
        network_poll();
        storage_poll();
        key_event_t key;
        while (keyboard_poll(&key)) {
            cos_raylib_post_key_event(key.key, (unsigned char)key.ascii,
                                      key.pressed, key.super);
            handle_key(key);
        }
        cos_raylib_sync_modifiers(keyboard_is_shift(), keyboard_is_ctrl(),
                                  keyboard_is_alt());
        mouse_state_t mouse;
        mouse_get_state(&mouse);
        cos_raylib_post_mouse_state(mouse.x, mouse.y, mouse.buttons,
                                    mouse.scroll_delta);
        int previous_mouse_x = last_mouse_x;
        int previous_mouse_y = last_mouse_y;
        bool mouse_moved = mouse.x != previous_mouse_x || mouse.y != previous_mouse_y;
        if (mouse_moved) {
            last_mouse_x = mouse.x;
            last_mouse_y = mouse.y;
        }
        bool mouse_down = (mouse.buttons & MOUSE_LEFT) != 0;
        if (mouse_down && !g_mouse_was_down)
            click_at(mouse.x, mouse.y);
        g_mouse_was_down = mouse_down;

        if (g_flow == INSTALL_FLOW && g_page == 3) {
            if (!g_install_scan_started) {
                g_install_scan_started = true;
                if (system_install_media_available() && g_install_drive_index >= 0)
                    system_install_scan_start(g_install_drive_index);
            }
            system_install_scan_step();
            system_install_write_step();
            const system_install_state_t state = system_install_get_state();
            const uint32_t progress = system_install_get_progress();
            if (state != rendered_install_state || progress != rendered_install_progress) {
                rendered_install_state = state;
                rendered_install_progress = progress;
                g_dirty = true;
            }
#ifdef SYSTEM_INSTALL_BOOT_TEST
            if (state != test_system_install_last_reported_state) {
                vectras_boot_test_report(system_install_test_state_marker(state));
                test_system_install_last_reported_state = state;
                test_system_install_progress_bucket = -1;
            }
            if (state == SYSTEM_INSTALL_SCANNING || state == SYSTEM_INSTALL_WRITING) {
                const int progress_bucket = (int)(progress / 25U);
                if (progress_bucket > test_system_install_progress_bucket &&
                    progress_bucket >= 1 && progress_bucket <= 3) {
                    static const char* progress_markers[] = {
                        "system-install-test-progress-25",
                        "system-install-test-progress-50",
                        "system-install-test-progress-75"
                    };
                    vectras_boot_test_report(progress_markers[progress_bucket - 1]);
                    test_system_install_progress_bucket = progress_bucket;
                }
            }
            if (!test_system_install_started && state == SYSTEM_INSTALL_READY) {
                test_system_install_started = system_install_begin(
                    g_install_drive_index,
                    g_target_x64 ? SYSTEM_INSTALL_ARCH_X86_64 : SYSTEM_INSTALL_ARCH_I386);
                if (test_system_install_started)
                    vectras_boot_test_report("system-install-started");
                else
                    vectras_boot_test_report("system-install-start-failed");
            } else if (!test_system_install_reported &&
                       (state == SYSTEM_INSTALL_MEDIA_UNAVAILABLE ||
                        state == SYSTEM_INSTALL_IDLE ||
                        state == SYSTEM_INSTALL_NOT_BLANK ||
                        state == SYSTEM_INSTALL_TOO_SMALL ||
                        state == SYSTEM_INSTALL_UNSUPPORTED_SIZE ||
                        state == SYSTEM_INSTALL_IO_ERROR ||
                        state == SYSTEM_INSTALL_FAILED)) {
                vectras_boot_test_report(system_install_test_state_marker(state));
                vectras_boot_test_report(ata_get_drive_count() > 0
                    ? "system-install-ata-drive-detected"
                    : "system-install-ata-drive-missing");
                vectras_boot_test_report(system_install_get_drive_index() >= 0
                    ? "system-install-target-drive-selected"
                    : "system-install-target-drive-not-selected");
                vectras_boot_test_report(system_install_media_available()
                    ? "system-install-image-available"
                    : "system-install-image-unavailable");
                vectras_boot_test_report("system-install-preflight-failed");
                test_system_install_reported = true;
                g_done = true;
            }
            if (!test_system_install_reported && state == SYSTEM_INSTALL_COMPLETE) {
                vectras_boot_test_report("system-install-complete");
                test_system_install_reported = true;
                g_done = true;
            } else if (!test_system_install_reported && state == SYSTEM_INSTALL_FAILED) {
                vectras_boot_test_report("system-install-failed");
                test_system_install_reported = true;
                g_done = true;
            }
#endif
        }

#ifdef SYSTEM_INSTALL_BOOT_TEST
        if (g_flow == INSTALL_FLOW && g_page < 3) {
            if (g_page != test_system_install_last_page) {
                test_system_install_last_page = g_page;
                test_system_install_page_start = pit_get_ticks();
                static const char* page_markers[] = {
                    "system-install-test-page-0",
                    "system-install-test-page-1",
                    "system-install-test-page-2"
                };
                vectras_boot_test_report(page_markers[g_page]);
            } else if ((uint32_t)(pit_get_ticks() - test_system_install_page_start) >= 250U) {
                if (g_page == 1) g_license_accepted = true;
                if (g_page == 2) {
                    test_click_target_arch_x64();
                    if (g_target_x64)
                        vectras_boot_test_report("system-install-target-x86_64-selected");
                    test_click_target_arch_i386();
                    if (!g_target_x64)
                        vectras_boot_test_report("system-install-target-i386-selected");
                    test_click_target_arch_x64();
                    if (g_target_x64)
                        vectras_boot_test_report("system-install-target-x86_64-selected");
                }
                next_page();
            }
        }
#endif

        uint32_t now = pit_get_ticks();
        bool cursor_refresh_due = g_flow == OOBE_FLOW && g_page == 2 && g_name_focus &&
                                  now - g_last_draw >= 250U;
        BeginDrawing();
        if (g_dirty || cursor_refresh_due) {
            const bool draw_background = !background_drawn;
            if (draw_background) cos_raylib_ui::invalidate_all();
            else cos_raylib_ui::invalidate(setup_card_rect());
            SetupDrawContext context = {draw_background, mouse.x, mouse.y};
            cos_raylib_ui::paint_dirty(paint_setup, &context);
            background_drawn = true;
#ifdef VECTRAS_BOOT_TEST
            if (g_page != test_last_reported_page) {
                const char** events = g_flow == INSTALL_FLOW ? install_page_events : oobe_page_events;
                const int event_count = g_flow == INSTALL_FLOW ? 4 : 3;
                vectras_boot_test_report(events[g_page >= 0 && g_page < event_count ? g_page : 0]);
                test_last_reported_page = g_page;
            }
            if (g_flow == INSTALL_FLOW && g_page == 0 && g_language_russian &&
                !test_russian_page_reported) {
                vectras_boot_test_report("installer-page-0-russian-rendered");
                test_russian_page_reported = true;
            }
            if (g_flow == INSTALL_FLOW && g_page == 1 && g_license_accepted && !test_terms_reported) {
                vectras_boot_test_report("installer-terms-accepted");
                test_terms_reported = true;
            }
#endif
            g_dirty = false;
            g_last_draw = now;
        } else if (mouse_moved &&
                   (pointer_visible_in_setup(previous_mouse_x, previous_mouse_y) ||
                    pointer_visible_in_setup(mouse.x, mouse.y))) {
            if (pointer_visible_in_setup(previous_mouse_x, previous_mouse_y))
                cos_raylib_ui::invalidate(setup_pointer_rect(previous_mouse_x, previous_mouse_y));
            if (pointer_visible_in_setup(mouse.x, mouse.y))
                cos_raylib_ui::invalidate(setup_pointer_rect(mouse.x, mouse.y));
            SetupDrawContext context = {false, mouse.x, mouse.y};
            cos_raylib_ui::paint_dirty(paint_setup, &context);
        }
        EndDrawing();
#ifdef VECTRAS_BOOT_TEST
        /* Hold each screen idle, select Russian through the UI hit-test, and
           verify Next stays disabled until the terms checkbox is selected. */
        int test_flow = g_flow == INSTALL_FLOW ? 0 : 1;
        bool test_terms_accepted =
            g_flow == INSTALL_FLOW && g_page == 1 && g_license_accepted;
        if (test_flow != test_last_auto_flow || g_page != test_last_auto_page ||
            test_terms_accepted != test_last_auto_terms_accepted ||
            g_language_russian != test_last_auto_language_russian) {
            test_last_auto_flow = test_flow;
            test_last_auto_page = g_page;
            test_last_auto_terms_accepted = test_terms_accepted;
            test_last_auto_language_russian = g_language_russian;
            test_auto_idle_start = pit_get_ticks();
            test_auto_idle_pending = true;
        }
        if (test_auto_idle_pending &&
            (uint32_t)(pit_get_ticks() - test_auto_idle_start) >= 5000U) {
            test_auto_idle_pending = false;
            if (g_flow == INSTALL_FLOW && g_page == 0 && !g_language_russian) {
                test_click_language_russian();
            } else if (g_flow == INSTALL_FLOW && g_page == 1 && !g_license_accepted &&
                       !test_disabled_next_attempted) {
                test_click_next_button();
                test_disabled_next_attempted = true;
                test_auto_idle_start = pit_get_ticks();
                test_auto_idle_pending = true;
            } else if (g_flow == INSTALL_FLOW && g_page == 1 && !g_license_accepted) {
                test_click_terms_checkbox();
            } else if (g_flow == INSTALL_FLOW && g_page == 2 &&
                       !test_architecture_selected) {
                if (target_x86_64_supported()) {
                    test_click_target_arch_x64();
                } else {
                    key_event_t unsupported_arch_key = {};
                    unsupported_arch_key.key = KEY_RIGHT;
                    unsupported_arch_key.pressed = true;
                    handle_key(unsupported_arch_key);
                    if (!g_target_x64)
                        vectras_boot_test_report("installer-target-x86_64-keyboard-disabled");
                    test_click_target_arch_x64();
                    if (!g_target_x64)
                        vectras_boot_test_report("installer-target-x86_64-disabled");
                    test_click_target_arch_i386();
                }
                test_architecture_selected = true;
                test_auto_idle_start = pit_get_ticks();
                test_auto_idle_pending = true;
            } else {
                test_click_next_button();
            }
        }
#endif
        __asm__ volatile("hlt");
    }
}

} // namespace

void load_boot_preferences(void) {
    load_preferences();
    g_theme.russian_ui = g_language_russian;
}

void run_installer(int, int) {
    load_boot_preferences();
    if (!target_x86_64_supported()) g_target_x64 = false;
    if (storage_is_installed_system() && !g_target_arch_saved) {
#if defined(__x86_64__)
        g_target_x64 = true;
#else
        g_target_x64 = false;
#endif
    }
    g_theme.russian_ui = g_language_russian;
    g_license_accepted = false;
    g_install_drive_index = ata_get_drive_count() > 0 ? 0 : -1;
    g_install_scan_started = false;
    g_install_acknowledged = false;
    if (g_setup_complete || storage_is_installed_system()) {
#ifdef VECTRAS_BOOT_TEST
        vectras_boot_test_report(g_target_x64
            ? "installer-target-x86_64-restored"
            : "installer-target-i386-restored");
        if (storage_is_installed_system())
            vectras_boot_test_report("installer-installed-system");
        vectras_boot_test_report("installer-skipped");
#endif
        return;
    }
    pump(true);
}

void run_oobe(int, int) {
    /* run_installer already loaded preferences; keep its language choice for OOBE. */
    g_theme.russian_ui = g_language_russian;
    if (g_setup_complete) {
#ifdef VECTRAS_BOOT_TEST
        vectras_boot_test_report("oobe-skipped");
#endif
        return;
    }
    pump(false);
}

} // namespace cos_installer
