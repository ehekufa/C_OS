#include "desktop.hpp"
#include "cos_gfx.hpp"
#include "cos_raylib_port.h"
#include "cos_raylib_ui.hpp"
#include "ran_ui_logic.h"
#include "window_layout.h"
#include "native_apps.hpp"
#include "native_browser.hpp"
#include "network.h"
#include "pmm.h"
#include "storage.h"
#include "vbe.h"
#include "pit.h"
#include "rtc.h"
#include "cpu.h"
#include "mouse.h"
#include "keyboard.h"
#include "speaker.h"
#include "vfs.h"
#include "string.h"
#include "stdio.h"
#include "serial.h"
#include "vectras_boot_test.h"

extern "C" {
extern const uint16_t cos_wallpaper_rgb565_start[];
extern const uint16_t cos_wallpaper_rgb565_end[];
extern const uint16_t cos_furline_wallpaper_rgb565_start[];
extern const uint16_t cos_furline_wallpaper_rgb565_end[];
}

SystemTheme g_theme = {
    true, /* dark appearance */
    ACCENT_CYAN,
    4, /* C_OS Nightpaws wallpaper */
    42,
    false,
    false,
    true,
    true,
    0
};

namespace cos_desktop {
namespace {

static constexpr int APP_COUNT = 9;
static constexpr int PANEL_H = 72;
static constexpr int WINDOW_TITLE_H = 72;
static constexpr int WINDOW_CONTROL_SIZE = 48;
static constexpr int WINDOW_CONTROL_GAP = 10;
static constexpr int MENU_W = 620;
static constexpr int MENU_H = 560;
static constexpr int MENU_RADIUS = 14;
static constexpr int TASKBAR_START_W = 72;
static constexpr int TASKBAR_START_H = 60;
static constexpr int TASKBAR_WIDGETS_W = 48;
static constexpr int TASKBAR_START_SEARCH_GAP = 24;
static constexpr int TASKBAR_SEARCH_PIN_GAP = 24;
static constexpr int TASKBAR_SLOT_W = 44;
static constexpr int TASKBAR_PINNED_COUNT = 5;
static constexpr int TASKBAR_MAX_SLOTS = 7;
static constexpr int QUICK_PANEL_W = 360;
static constexpr int QUICK_PANEL_H = 380;
static constexpr int WIDGETS_PANEL_W = 360;
static constexpr int WIDGETS_PANEL_H = 410;
static constexpr int DESKTOP_ICON_COLUMN_X = 36;
static constexpr int DESKTOP_ICON_COLUMN_PITCH = 108;
static constexpr int DESKTOP_ICON_ROW_PITCH = 100;
static constexpr int DESKTOP_ICON_CELL_W = 88;
static constexpr int DESKTOP_ICON_CELL_H = 78;
static constexpr int DESKTOP_ICON_HIT_X = DESKTOP_ICON_COLUMN_X - 8;
static constexpr int DESKTOP_ICON_HIT_W = DESKTOP_ICON_COLUMN_PITCH * 2;
static constexpr int MAX_ZORDER = APP_COUNT;

struct WindowState {
    int x, y, w, h;
    int saved_x, saved_y, saved_w, saved_h;
    bool open;
    bool minimized;
    cos_window_placement_t placement;
};

struct SystemStatus {
    uint32_t free_heap_mib;
    uint32_t total_heap_mib;
    uint32_t heap_used_percent;
    uint32_t uptime_minutes;
    bool network_available;
    bool network_ready;
    storage_state_t storage;
    char ipv4[16];
};

enum SystemStatusChange : uint8_t {
    SYSTEM_STATUS_UNCHANGED = 0,
    SYSTEM_STATUS_MEMORY = 1U << 0,
    SYSTEM_STATUS_NETWORK = 1U << 1,
    SYSTEM_STATUS_STORAGE = 1U << 2,
    SYSTEM_STATUS_UPTIME = 1U << 3
};

static WindowState g_windows[APP_COUNT];
static int g_zorder[MAX_ZORDER];
static int g_zcount;
static int g_active_app = -1;
static int g_screen_w = 1280;
static int g_screen_h = 720;
static int g_mouse_x = -1;
static int g_mouse_y = -1;
static uint32_t g_last_pointer_animation_tick;
static uint8_t g_previous_buttons;
static int g_drag_app = -1;
static int g_drag_dx;
static int g_drag_dy;
static bool g_drag_moved;
static int g_last_title_click_app = -1;
static int g_last_title_click_x;
static int g_last_title_click_y;
static uint32_t g_last_title_click_tick;
static bool g_super_shortcut_used;
static bool g_show_desktop_active;
static int g_show_desktop_active_app = -1;
static bool g_show_desktop_minimized[APP_COUNT];
static bool g_menu_open;
static bool g_quick_open;
static bool g_widgets_open;
static bool g_clock_widget_enabled = false;
static bool g_system_widget_enabled = false;
static bool g_menu_search_focused;
static bool g_menu_all_apps;
static int g_menu_selection;
static char g_menu_search[64];
static uint32_t g_last_clock_second = 0xFFFFFFFFU;
static uint32_t g_last_system_status_second = 0xFFFFFFFFU;
static bool g_system_status_valid;
static SystemStatus g_system_status;
static uint32_t g_last_sysmon_second = 0xFFFFFFFFU;
static uint32_t g_last_settings_second = 0xFFFFFFFFU;
static uint32_t g_desktop_redraw_count;
static uint32_t g_last_reported_redraw_count;
static uint32_t g_last_redraw_report_second = 0xFFFFFFFFU;
static char g_clock[32] = "00:00";
static char g_date[48] = "";
static bool g_initialized;

static void invalidate_window(int index);
static void invalidate_window_chrome(int index);
static void invalidate_window_at(int x, int y, int w, int h);
static void invalidate_taskbar_app_slots(void);
static void invalidate_start_button(void);
static void invalidate_quick_indicator(void);
static void invalidate_pointer_at(int x, int y);
static void invalidate_speaker_indicator(void);
static void invalidate_taskbar_hover_at(int x, int y);
static void invalidate_widgets_close_button(void);
static bool widgets_close_hover_at(int x, int y);
static void invalidate_taskbar_clock(void);
static void invalidate_taskbar_network_indicator(void);
static void invalidate_menu_area(void);
static void invalidate_quick_panel_area(void);
static void invalidate_widgets_panel_area(void);
static void invalidate_quick_clock(void);
static void invalidate_quick_network_area(void);
static void invalidate_widgets_clock_preview(void);
static void invalidate_widgets_system_preview(void);
static void invalidate_desktop_clock_widget(void);
static void invalidate_desktop_system_widget(void);
static void invalidate_system_status(uint8_t changes);
static uint8_t refresh_system_status(void);
static void invalidate_overlay_transition(bool menu_was_open, bool quick_was_open,
                                          bool widgets_was_open);
static void quick_panel_bounds(int* x_out, int* y_out, int* w_out, int* h_out);
static void widgets_panel_bounds(int* x_out, int* y_out, int* w_out, int* h_out);
static void widgets_button_bounds(int* x_out, int* y_out, int* w_out, int* h_out);

static int min_i(int a, int b) { return a < b ? a : b; }
static int max_i(int a, int b) { return a > b ? a : b; }

static const AppIconId g_app_order[APP_COUNT] = {
    ICON_SHOWCASE, ICON_BROWSER, ICON_FILES, ICON_MUSIC, ICON_EDITOR,
    ICON_APPCENTER, ICON_SETTINGS, ICON_TERMINAL, ICON_SYSMON
};

static const AppIconId g_taskbar_apps[TASKBAR_PINNED_COUNT] = {
    ICON_BROWSER, ICON_FILES, ICON_EDITOR, ICON_APPCENTER, ICON_SETTINGS
};

static int taskbar_search_width() {
    int width = g_screen_w / 6;
    if (width < 112) width = 112;
    if (width > 200) width = 200;
    if (width > g_screen_w / 3) width = g_screen_w / 3;
    return width > 0 ? width : g_screen_w;
}

static int taskbar_tray_width() {
    int width = g_screen_w / 6;
    if (width < 150) width = 150;
    if (width > 220) width = 220;
    if (width > g_screen_w / 2) width = g_screen_w / 2;
    return width > 0 ? width : g_screen_w;
}

static int taskbar_tray_x() { return g_screen_w - taskbar_tray_width() - 12; }

static int taskbar_widgets_width() {
    if (g_screen_w >= 700) return TASKBAR_WIDGETS_W;
    if (g_screen_w >= 560) return 32;
    return 0;
}

static bool taskbar_is_pinned(AppIconId app) {
    for (int i = 0; i < TASKBAR_PINNED_COUNT; ++i)
        if (g_taskbar_apps[i] == app) return true;
    return false;
}

static int taskbar_slot_capacity() {
    const int base_width = TASKBAR_START_W + TASKBAR_START_SEARCH_GAP +
                           taskbar_search_width() + TASKBAR_SEARCH_PIN_GAP;
    int free_width = g_screen_w - 2 * taskbar_tray_width() - 40 - base_width;
    return free_width > 0 ? min_i(TASKBAR_MAX_SLOTS,
                                  free_width / TASKBAR_SLOT_W) : 0;
}

static int taskbar_pin_count() {
    int capacity = taskbar_slot_capacity();
    int count = min_i(TASKBAR_PINNED_COUNT, capacity);
    for (int z = g_zcount - 1; z >= 0 && count < capacity; --z) {
        int idx = g_zorder[z];
        if (idx < 0 || idx >= APP_COUNT || !g_windows[idx].open ||
            taskbar_is_pinned((AppIconId)idx)) continue;
        ++count;
    }
    return count;
}

static AppIconId taskbar_app_at(int slot) {
    if (slot < TASKBAR_PINNED_COUNT) return g_taskbar_apps[slot];
    int dynamic_index = slot - TASKBAR_PINNED_COUNT;
    for (int z = g_zcount - 1; z >= 0; --z) {
        int idx = g_zorder[z];
        if (idx < 0 || idx >= APP_COUNT || !g_windows[idx].open ||
            taskbar_is_pinned((AppIconId)idx)) continue;
        if (dynamic_index-- == 0) return (AppIconId)idx;
    }
    return ICON_SHOWCASE;
}

static int taskbar_cluster_width() {
    /* Reserve the full screen-dependent slot row so launching apps never shifts the cluster. */
    return TASKBAR_START_W + TASKBAR_START_SEARCH_GAP +
           taskbar_search_width() + TASKBAR_SEARCH_PIN_GAP +
           taskbar_slot_capacity() * TASKBAR_SLOT_W;
}

static int taskbar_cluster_x() {
    /* A small right bias balances the left utility button and the system tray. */
    int x = (g_screen_w - taskbar_cluster_width()) / 2 + 20;
    const int max_x = taskbar_tray_x() - 5 - taskbar_cluster_width();
    if (x > max_x) x = max_x;
    return x > 8 ? x : 8;
}

static int taskbar_start_x() { return taskbar_cluster_x(); }
static int taskbar_start_y() {
    return g_screen_h - PANEL_H + (PANEL_H - TASKBAR_START_H) / 2;
}
static int taskbar_search_x() {
    return taskbar_start_x() + TASKBAR_START_W + TASKBAR_START_SEARCH_GAP;
}
static int taskbar_pin_x() {
    return taskbar_search_x() + taskbar_search_width() + TASKBAR_SEARCH_PIN_GAP;
}

static const char* tr(const char* ru, const char* en) {
    return g_theme.russian_ui ? ru : en;
}

static uint32_t rgb(uint32_t c) { return c & 0x00FFFFFFU; }
static uint32_t panel_bg() { return rgb(g_theme.surface_raised()); }
static uint32_t text_primary() { return rgb(g_theme.text_color()); }
static uint32_t text_secondary() { return rgb(g_theme.muted_text()); }
static uint32_t accent() { return rgb(g_theme.accent_color()); }

static void draw_glass_panel(cos_gfx::Rect rect, int radius, uint32_t tint,
                             uint8_t opacity, uint32_t outline,
                             uint8_t outline_opacity, uint8_t sheen_opacity) {
    if (rect.w <= 0 || rect.h <= 0) return;
    cos_raylib_ui::fill_round_rect(rect, radius, rgb(tint), opacity);
    if (rect.w > 4 && rect.h > 12 && sheen_opacity) {
        const int sheen_h = min_i(22, max_i(8, rect.h / 5));
        const int sheen_radius = max_i(1, min_i(radius - 1, sheen_h / 2));
        cos_raylib_ui::fill_round_rect({rect.x + 1, rect.y + 1,
                                        rect.w - 2, sheen_h},
                                       sheen_radius, 0xFFFFFFU, sheen_opacity);
    }
    cos_raylib_ui::stroke_round_rect(rect, radius, rgb(outline), 1,
                                     outline_opacity);
}

static bool point_in(int x, int y, int rx, int ry, int rw, int rh) {
    return cos_ran_ui_point_in_rect(x, y, rx, ry, rw, rh) != 0;
}

static int window_control_x(const WindowState& window, int control) {
    const int right_padding = 30;
    return window.x + window.w - right_padding - WINDOW_CONTROL_SIZE -
           (2 - control) * (WINDOW_CONTROL_SIZE + WINDOW_CONTROL_GAP);
}

static int window_control_y(const WindowState& window) {
    return window.y + (WINDOW_TITLE_H - WINDOW_CONTROL_SIZE) / 2;
}

static bool window_control_hit(const WindowState& window, int control, int x, int y) {
    const int control_x = window_control_x(window, control);
    const int control_y = window_control_y(window);
    return point_in(x, y, control_x - 4, control_y - 4,
                    WINDOW_CONTROL_SIZE + 8, WINDOW_CONTROL_SIZE + 8);
}

static void draw_window_control(int x, int y, int control, bool hovered) {
    const int center_x = x + WINDOW_CONTROL_SIZE / 2;
    const int center_y = y + WINDOW_CONTROL_SIZE / 2;
    const bool close = control == 2;

    if (hovered) {
        cos_raylib_ui::fill_round_rect({x + 7, y + 7,
                                        WINDOW_CONTROL_SIZE - 14,
                                        WINDOW_CONTROL_SIZE - 14},
                                       11, close ? 0xD94F79U :
                                           rgb(g_theme.surface_highest()), 238);
    }

    const uint32_t glyph = hovered && close ? 0xFFF8FCU :
                           (hovered ? text_primary() : text_secondary());
    const int half = 7;
    if (control == 0) {
        cos_raylib_ui::draw_line(center_x - half, center_y + 2,
                                 center_x + half, center_y + 2, glyph, 2);
    } else if (control == 1) {
        cos_raylib_ui::stroke_round_rect({center_x - half, center_y - half,
                                          half * 2, half * 2},
                                         2, glyph, 2);
    } else {
        cos_raylib_ui::draw_line(center_x - half, center_y - half,
                                 center_x + half, center_y + half, glyph, 2);
        cos_raylib_ui::draw_line(center_x + half, center_y - half,
                                 center_x - half, center_y + half, glyph, 2);
    }
}

static const char* app_title(AppIconId id) {
    switch (id) {
        case ICON_SHOWCASE: return tr("Витрина C_OS", "C_OS Showcase");
        case ICON_BROWSER: return tr("Браузер", "Browser");
        case ICON_FILES: return tr("Файлы", "Files");
        case ICON_MUSIC: return tr("Музыкальный синтезатор", "Music Synth");
        case ICON_EDITOR: return tr("Текстовый редактор", "Text Editor");
        case ICON_APPCENTER: return tr("Каталог приложений", "App Center");
        case ICON_SETTINGS: return tr("Настройки", "Settings");
        case ICON_TERMINAL: return tr("Терминал", "Terminal");
        case ICON_SYSMON: return tr("Диспетчер задач", "Task Manager");
        default: return "Application";
    }
}

static const char* app_title_english(AppIconId id) {
    switch (id) {
        case ICON_SHOWCASE: return "C_OS Showcase";
        case ICON_BROWSER: return "Browser";
        case ICON_FILES: return "Files";
        case ICON_MUSIC: return "Music Synth";
        case ICON_EDITOR: return "Text Editor";
        case ICON_APPCENTER: return "App Center";
        case ICON_SETTINGS: return "Settings";
        case ICON_TERMINAL: return "Terminal";
        case ICON_SYSMON: return "Task Manager";
        default: return "Application";
    }
}

static const char* app_short_title(AppIconId id) {
    switch (id) {
        case ICON_SHOWCASE: return tr("Витрина", "Showcase");
        case ICON_BROWSER: return tr("Браузер", "Browser");
        case ICON_FILES: return tr("Файлы", "Files");
        case ICON_MUSIC: return tr("Музыка", "Music");
        case ICON_EDITOR: return tr("Заметки", "Notes");
        case ICON_APPCENTER: return tr("Каталог", "Store");
        case ICON_SETTINGS: return tr("Настройки", "Settings");
        case ICON_TERMINAL: return tr("Терминал", "Terminal");
        case ICON_SYSMON: return tr("Задачи", "Tasks");
        default: return "App";
    }
}

static AppIconId app_at(int index) {
    if (index < 0 || index >= APP_COUNT) return ICON_SHOWCASE;
    return g_app_order[index];
}

static int app_index(AppIconId id) {
    int value = (int)id;
    return value >= 0 && value < APP_COUNT ? value : -1;
}

static bool parse_config_integer(const vfs_node_t* node, const char* key,
                                 int minimum, int maximum, int* value_out) {
    if (!node || !key || !value_out || node->type != VFS_TYPE_FILE ||
        (node->flags & VFS_NODE_FLAG_BINARY) || !node->data) return false;
    size_t key_size = strlen(key);
    uint32_t cursor = 0;
    while (cursor < node->size) {
        uint32_t end = cursor;
        while (end < node->size && node->data[end] != '\n' && node->data[end] != '\r') ++end;
        if (end - cursor > key_size && memcmp(node->data + cursor, key, key_size) == 0 &&
            node->data[cursor + key_size] == '=') {
            uint32_t pos = cursor + (uint32_t)key_size + 1U;
            if (pos == end) return false;
            int parsed = 0;
            while (pos < end) {
                char c = node->data[pos++];
                if (c < '0' || c > '9') return false;
                parsed = parsed * 10 + c - '0';
                if (parsed > maximum) return false;
            }
            if (parsed < minimum || parsed > maximum) return false;
            *value_out = parsed;
            return true;
        }
        cursor = end;
        while (cursor < node->size && (node->data[cursor] == '\n' || node->data[cursor] == '\r')) ++cursor;
    }
    return false;
}

static int ensure_etc_directory() {
    int idx = vfs_resolve("/etc", 0);
    if (idx < 0) idx = vfs_mkdir(0, "etc");
    return idx;
}

static void load_theme_preferences() {
    const vfs_node_t* node = vfs_get_node(vfs_resolve("/etc/appearance.conf", 0));
    int value = 0;
    if (parse_config_integer(node, "DARK_MODE", 0, 1, &value)) g_theme.dark_mode = value != 0;
    if (parse_config_integer(node, "ACCENT", 0, ACCENT_COUNT - 1, &value)) g_theme.accent_idx = value;
    if (parse_config_integer(node, "WALLPAPER", 0, 4, &value)) g_theme.wallpaper_idx = value;
}

static void save_theme_preferences() {
    int etc = ensure_etc_directory();
    if (etc < 0) return;
    int node = vfs_resolve("/etc/appearance.conf", 0);
    if (node < 0) node = vfs_create_file(etc, "appearance.conf", "");
    if (node < 0) return;
    char config[128];
    int count = snprintf(config, sizeof(config), "DARK_MODE=%u\nACCENT=%d\nWALLPAPER=%d\n",
                         g_theme.dark_mode ? 1U : 0U, g_theme.accent_idx, g_theme.wallpaper_idx);
    if (count > 0 && (size_t)count < sizeof(config))
        (void)vfs_write_file(node, config, (uint32_t)count);
}

static void save_locale_config() {
    char source[512];
    size_t source_size = 0;
    const vfs_node_t* current = vfs_get_node(vfs_resolve("/etc/locale.conf", 0));
    if (current && current->type == VFS_TYPE_FILE && current->data &&
        !(current->flags & VFS_NODE_FLAG_BINARY) && current->size < sizeof(source)) {
        source_size = current->size;
        memcpy(source, current->data, source_size);
    }

    const char* language = g_theme.russian_ui ? "LANG=ru_RU.UTF-8\n" : "LANG=en_US.UTF-8\n";
    size_t language_size = strlen(language);
    char output[512];
    size_t output_size = 0;
    size_t cursor = 0;
    bool replaced = false;
    while (cursor < source_size) {
        size_t start = cursor;
        while (cursor < source_size && source[cursor] != '\n') ++cursor;
        size_t line_size = cursor - start;
        if (line_size >= 5 && memcmp(source + start, "LANG=", 5) == 0) {
            if (output_size + language_size > sizeof(output)) return;
            memcpy(output + output_size, language, language_size);
            output_size += language_size;
            replaced = true;
        } else {
            if (output_size + line_size + 1 > sizeof(output)) return;
            if (line_size) memcpy(output + output_size, source + start, line_size);
            output_size += line_size;
            if (cursor < source_size) output[output_size++] = '\n';
        }
        if (cursor < source_size) ++cursor;
    }
    if (!replaced) {
        if (output_size + language_size > sizeof(output)) return;
        memcpy(output + output_size, language, language_size);
        output_size += language_size;
    }
    int etc = ensure_etc_directory();
    if (etc < 0) return;
    int node = vfs_resolve("/etc/locale.conf", 0);
    if (node < 0) node = vfs_create_file(etc, "locale.conf", "");
    if (node >= 0) (void)vfs_write_file(node, output, (uint32_t)output_size);
}

static bool update_clock() {
    g_last_clock_second = pit_get_seconds();
    rtc_time_t now;
    rtc_read(&now);

    char next_clock[sizeof(g_clock)];
    char next_date[sizeof(g_date)];
    snprintf(next_clock, sizeof(next_clock), "%02u:%02u", now.hour, now.minute);
    snprintf(next_date, sizeof(next_date), "%04u-%02u-%02u",
             (unsigned)now.year, (unsigned)now.month, (unsigned)now.day);
    if (strcmp(g_clock, next_clock) == 0 && strcmp(g_date, next_date) == 0)
        return false;

    strcpy(g_clock, next_clock);
    strcpy(g_date, next_date);
    return true;
}

static uint8_t refresh_system_status() {
    const uint32_t second = pit_get_seconds();
    if (second == g_last_system_status_second) return SYSTEM_STATUS_UNCHANGED;
    g_last_system_status_second = second;

    SystemStatus next = {};
    const uint32_t heap_bytes = memory_get_heap_size_bytes();
    uint32_t used_bytes = memory_get_used_bytes();
    if (used_bytes > heap_bytes) used_bytes = heap_bytes;
    const uint32_t free_bytes = heap_bytes - used_bytes;
    next.total_heap_mib = (heap_bytes + 512U * 1024U) / (1024U * 1024U);
    next.free_heap_mib = (free_bytes + 512U * 1024U) / (1024U * 1024U);
    const uint32_t total_heap_kib = heap_bytes / 1024U;
    if (total_heap_kib) {
        next.heap_used_percent = (used_bytes / 1024U * 100U) / total_heap_kib;
        if (next.heap_used_percent > 100U) next.heap_used_percent = 100U;
    }
    next.uptime_minutes = second / 60U;
    next.network_available = network_can_attempt();
    next.network_ready = network_is_ready();
    next.storage = storage_get_state();
    if (next.network_ready)
        (void)network_get_ipv4(next.ipv4, sizeof(next.ipv4));

    uint8_t changes = SYSTEM_STATUS_UNCHANGED;
    if (!g_system_status_valid ||
        next.free_heap_mib != g_system_status.free_heap_mib ||
        next.total_heap_mib != g_system_status.total_heap_mib ||
        next.heap_used_percent != g_system_status.heap_used_percent)
        changes |= SYSTEM_STATUS_MEMORY;
    if (!g_system_status_valid ||
        next.network_available != g_system_status.network_available ||
        next.network_ready != g_system_status.network_ready ||
        strcmp(next.ipv4, g_system_status.ipv4) != 0)
        changes |= SYSTEM_STATUS_NETWORK;
    if (!g_system_status_valid || next.storage != g_system_status.storage)
        changes |= SYSTEM_STATUS_STORAGE;
    if (!g_system_status_valid || next.uptime_minutes != g_system_status.uptime_minutes)
        changes |= SYSTEM_STATUS_UPTIME;

    g_system_status = next;
    g_system_status_valid = true;
    return changes;
}

static void bring_to_front(int index) {
    if (index < 0 || index >= APP_COUNT) return;
    int previous_active = g_active_app;
    int found = -1;
    for (int i = 0; i < g_zcount; ++i) if (g_zorder[i] == index) { found = i; break; }
    if (found >= 0) {
        for (int i = found; i + 1 < g_zcount; ++i) g_zorder[i] = g_zorder[i + 1];
        --g_zcount;
    }
    if (g_zcount < MAX_ZORDER) g_zorder[g_zcount++] = index;
    g_active_app = index;
    g_windows[index].minimized = false;
    if (previous_active != index) {
        invalidate_window_chrome(previous_active);
        invalidate_window(index);
        invalidate_taskbar_app_slots();
    }
}

static void choose_active_fallback(int excluded) {
    g_active_app = -1;
    for (int i = g_zcount - 1; i >= 0; --i) {
        int idx = g_zorder[i];
        if (idx == excluded || !g_windows[idx].open || g_windows[idx].minimized) continue;
        g_active_app = idx;
        break;
    }
}

static void minimize_window(int idx) {
    if (idx < 0 || idx >= APP_COUNT || !g_windows[idx].open || g_windows[idx].minimized) return;
    const WindowState old = g_windows[idx];
    bool was_active = g_active_app == idx;
    g_windows[idx].minimized = true;
    if (was_active) choose_active_fallback(idx);
    invalidate_window_at(old.x, old.y, old.w, old.h);
    if (was_active) invalidate_window_chrome(g_active_app);
    invalidate_taskbar_app_slots();
}

static void remove_from_zorder(int index) {
    for (int i = 0; i < g_zcount; ++i) {
        if (g_zorder[i] == index) {
            for (int j = i; j + 1 < g_zcount; ++j) g_zorder[j] = g_zorder[j + 1];
            --g_zcount;
            return;
        }
    }
}

static void open_window(AppIconId app) {
    int idx = app_index(app);
    if (idx < 0) return;
    bool menu_was_open = g_menu_open;
    bool quick_was_open = g_quick_open;
    bool widgets_was_open = g_widgets_open;
    WindowState& w = g_windows[idx];
    if (!w.open) {
        int work_w = max_i(1, g_screen_w - 16);
        int work_h = max_i(1, g_screen_h - PANEL_H - 16);
        int default_w = work_w * 13 / 20;
        int default_h = work_h * 2 / 3;
        if (default_w > 960) default_w = 960;
        if (default_h > 680) default_h = 680;
        if (default_w < 360) default_w = work_w - 16;
        if (default_h < 240) default_h = g_screen_h - PANEL_H - 24;
        if (default_w < 1 || default_w > work_w) default_w = work_w;
        if (default_h < 1 || default_h > work_h) default_h = work_h;
        int stagger = min_i(g_zcount, 3) * 24;
        w.w = default_w;
        w.h = default_h;
        w.x = 8 + (work_w - w.w) / 2 + stagger + 40;
        w.y = (g_screen_h - PANEL_H - w.h) / 2 + stagger + 5;
        if (w.x < 8) w.x = 8;
        int max_x = max_i(8, g_screen_w - 8 - w.w);
        if (w.x > max_x) w.x = max_x;
        if (w.y < 4) w.y = 4;
        int max_y = max_i(4, g_screen_h - PANEL_H - 8 - w.h);
        if (w.y > max_y) w.y = max_y;
        w.saved_x = w.x; w.saved_y = w.y; w.saved_w = w.w; w.saved_h = w.h;
        w.open = true;
        w.minimized = false;
        w.placement = COS_WINDOW_PLACE_NORMAL;
        if (app == ICON_BROWSER) cos_browser::activate();
    }
    bring_to_front(idx);
    g_menu_open = false;
    g_quick_open = false;
    g_widgets_open = false;
    g_menu_search_focused = false;
    invalidate_window(idx);
    invalidate_taskbar_app_slots();
    invalidate_overlay_transition(menu_was_open, quick_was_open, widgets_was_open);
}

static void toggle_window(AppIconId app) {
    int idx = app_index(app);
    if (idx < 0) return;
    WindowState& w = g_windows[idx];
    if (!w.open) { open_window(app); return; }
    if (w.minimized || g_active_app != idx) {
        bring_to_front(idx);
        invalidate_window(idx);
        invalidate_taskbar_app_slots();
    } else {
        minimize_window(idx);
    }
}

static void toggle_show_desktop(void) {
    if (g_show_desktop_active) {
        for (int i = 0; i < APP_COUNT; ++i) {
            if (!g_show_desktop_minimized[i]) continue;
            g_show_desktop_minimized[i] = false;
            if (g_windows[i].open) g_windows[i].minimized = false;
            invalidate_window(i);
        }
        g_show_desktop_active = false;
        const int previous_active = g_show_desktop_active_app;
        g_show_desktop_active_app = -1;
        if (previous_active >= 0 && previous_active < APP_COUNT &&
            g_windows[previous_active].open && !g_windows[previous_active].minimized) {
            bring_to_front(previous_active);
        } else {
            choose_active_fallback(-1);
            invalidate_window_chrome(g_active_app);
        }
        invalidate_taskbar_app_slots();
        return;
    }

    for (int i = 0; i < APP_COUNT; ++i) {
        g_show_desktop_minimized[i] = g_windows[i].open && !g_windows[i].minimized;
        if (g_show_desktop_minimized[i]) {
            const WindowState old = g_windows[i];
            g_windows[i].minimized = true;
            invalidate_window_at(old.x, old.y, old.w, old.h);
        }
    }
    g_show_desktop_active_app = g_active_app;
    g_active_app = -1;
    g_show_desktop_active = true;
    invalidate_taskbar_app_slots();
    invalidate_window_chrome(-1);
}

static void close_window(int idx) {
    if (idx < 0 || idx >= APP_COUNT || !g_windows[idx].open) return;
    const WindowState old = g_windows[idx];
    bool was_active = g_active_app == idx;
    g_windows[idx].open = false;
    g_windows[idx].minimized = false;
    remove_from_zorder(idx);
    if (was_active) choose_active_fallback(idx);
    if (idx == ICON_BROWSER) {
        /* Keep an in-flight page alive until the network layer resolves it. */
    }
    invalidate_window_at(old.x, old.y, old.w, old.h);
    if (was_active) invalidate_window_chrome(g_active_app);
    invalidate_taskbar_app_slots();
}

static void save_normal_geometry(WindowState& window) {
    window.saved_x = window.x;
    window.saved_y = window.y;
    window.saved_w = window.w;
    window.saved_h = window.h;
}

static void restore_window_geometry(int idx) {
    if (idx < 0 || idx >= APP_COUNT) return;
    WindowState& window = g_windows[idx];
    if (window.placement == COS_WINDOW_PLACE_NORMAL) return;
    window.x = window.saved_x;
    window.y = window.saved_y;
    window.w = window.saved_w;
    window.h = window.saved_h;
    window.placement = COS_WINDOW_PLACE_NORMAL;
}

static void apply_window_placement(int idx, cos_window_placement_t placement) {
    if (idx < 0 || idx >= APP_COUNT || placement == COS_WINDOW_PLACE_NORMAL) return;
    WindowState& window = g_windows[idx];
    const WindowState old = window;
    if (window.placement == COS_WINDOW_PLACE_NORMAL) save_normal_geometry(window);
    const cos_window_rect_t rect = cos_window_placement_rect(
        placement, g_screen_w, g_screen_h, PANEL_H, 8);
    window.x = rect.x;
    window.y = rect.y;
    window.w = rect.w;
    window.h = rect.h;
    window.placement = placement;
    invalidate_window_at(old.x, old.y, old.w, old.h);
    invalidate_window(idx);
}

static void toggle_maximize(int idx) {
    if (idx < 0 || idx >= APP_COUNT) return;
    WindowState& window = g_windows[idx];
    if (window.placement == COS_WINDOW_PLACE_MAXIMIZED) {
        const WindowState old = window;
        restore_window_geometry(idx);
        invalidate_window_at(old.x, old.y, old.w, old.h);
        invalidate_window(idx);
    } else {
        apply_window_placement(idx, COS_WINDOW_PLACE_MAXIMIZED);
    }
}

static void draw_wallpaper() {
    const int desktop_h = max_i(1, g_screen_h);
    const uint16_t* wallpaper_data = nullptr;
    size_t wallpaper_pixels = 0;
    int texture_index = -1;
    if (g_theme.wallpaper_idx == 3) {
        wallpaper_data = cos_wallpaper_rgb565_start;
        wallpaper_pixels = (size_t)(cos_wallpaper_rgb565_end - cos_wallpaper_rgb565_start);
        texture_index = 0;
    } else if (g_theme.wallpaper_idx == 4) {
        wallpaper_data = cos_furline_wallpaper_rgb565_start;
        wallpaper_pixels = (size_t)(cos_furline_wallpaper_rgb565_end -
                                    cos_furline_wallpaper_rgb565_start);
        texture_index = 1;
    }
    bool wallpaper_drawn = false;
    if (texture_index >= 0 && wallpaper_pixels == 1280U * 720U) {
        static Texture2D wallpaper_textures[2] = {};
        Texture2D& wallpaper_texture = wallpaper_textures[texture_index];
        if (!wallpaper_texture.id) {
            Image image = {const_cast<uint16_t*>(wallpaper_data),
                           1280, 720, 1, PIXELFORMAT_UNCOMPRESSED_R5G6B5};
            wallpaper_texture = LoadTextureFromImage(image);
        }
        if (IsTextureValid(wallpaper_texture)) {
            DrawTexturePro(wallpaper_texture, {0.0f, 0.0f, 1280.0f, 720.0f},
                           {0.0f, 0.0f, (float)g_screen_w, (float)desktop_h},
                           {0.0f, 0.0f}, 0.0f, WHITE);
            wallpaper_drawn = true;
        }
    }
    if (!wallpaper_drawn) {
        struct GradientPalette { uint32_t top, middle, bottom; };
        static const GradientPalette light_palettes[5] = {
            {0xFFF0F1U, 0xEFC1D2U, 0xA6DFD9U}, /* C_OS Prism */
            {0xFFE0E8U, 0xF19ABCU, 0xBD5977U}, /* Pink Orbit */
            {0xF0E2F1U, 0xC89DCBU, 0x7883A7U}, /* Violet Lift */
            {0xE8D8EDU, 0xB7A0C4U, 0x7B8BA9U}, /* C_OS Orbit */
            {0xF4CBD8U, 0xD57A91U, 0x6F788CU}  /* C_OS Nightpaws */
        };
        static const GradientPalette dark_palettes[5] = {
            {0x512337U, 0x351C2AU, 0x1A1016U}, /* C_OS Prism */
            {0x5A2035U, 0x391826U, 0x1A1016U}, /* Pink Orbit */
            {0x41243EU, 0x29192CU, 0x150B11U}, /* Violet Lift */
            {0x472743U, 0x2F1D32U, 0x19111BU}, /* C_OS Orbit */
            {0x48212DU, 0x271723U, 0x150B11U}  /* C_OS Nightpaws */
        };
        int palette_index = g_theme.wallpaper_idx;
        if (palette_index < 0 || palette_index >= 5) palette_index = 0;
        const GradientPalette& palette = g_theme.dark_mode
            ? dark_palettes[palette_index] : light_palettes[palette_index];
        const int half = desktop_h / 2;
        cos_raylib_ui::fill_vertical_gradient({0, 0, g_screen_w, desktop_h},
                                              palette.top, palette.middle,
                                              palette.bottom, half, true);
    }

    if (!g_theme.show_desktop_icons) return;
    struct DesktopIcon { const char* label; cos_gfx::IconId icon; };
    const DesktopIcon icons[5] = {
        {tr("Браузер", "Browser"), cos_gfx::ICON_BROWSER},
        {tr("Файлы", "Files"), cos_gfx::ICON_FILES},
        {tr("Редактор", "Editor"), cos_gfx::ICON_EDITOR},
        {tr("Приложения", "Apps"), cos_gfx::ICON_STORE},
        {tr("Настройки", "Settings"), cos_gfx::ICON_SETTINGS}
    };
    for (int i = 0; i < 5; ++i) {
        const int column = i % 2;
        const int row = i / 2;
        const int cell_x = DESKTOP_ICON_COLUMN_X + column * DESKTOP_ICON_COLUMN_PITCH;
        const int cell_y = 26 + row * DESKTOP_ICON_ROW_PITCH;
        if (!cos_raylib_ui::clip_intersects({cell_x, cell_y,
                                             DESKTOP_ICON_CELL_W,
                                             DESKTOP_ICON_CELL_H})) continue;
        const int icon_size = 48;
        const int icon_x = cell_x + (DESKTOP_ICON_CELL_W - icon_size) / 2;
        cos_raylib_ui::draw_icon(icons[i].icon, icon_x, cell_y, icon_size);
        const int tw = cos_raylib_ui::text_width(icons[i].label, 9, cos_gfx::FONT_MEDIUM);
        const int label_x = cell_x + (DESKTOP_ICON_CELL_W - tw) / 2;
        cos_raylib_ui::draw_text(label_x + 1, cell_y + 54, icons[i].label, 9,
                           0x30364AU, cos_gfx::FONT_MEDIUM);
        cos_raylib_ui::draw_text(label_x, cell_y + 53, icons[i].label, 9,
                           0xFFFFFFU, cos_gfx::FONT_MEDIUM);
    }
}

static int desktop_icon_at(int x, int y) {
    if (!g_theme.show_desktop_icons) return -1;
    const int rel_x = x - DESKTOP_ICON_HIT_X;
    const int rel_y = y - 24;
    if (rel_x < 0 || rel_x >= DESKTOP_ICON_HIT_W || rel_y < 0 ||
        rel_y >= DESKTOP_ICON_ROW_PITCH * 3) return -1;

    const int column = rel_x / DESKTOP_ICON_COLUMN_PITCH;
    const int row = rel_y / DESKTOP_ICON_ROW_PITCH;
    const int cell_x = rel_x % DESKTOP_ICON_COLUMN_PITCH;
    const int cell_y = rel_y % DESKTOP_ICON_ROW_PITCH;
    if (column >= 2 || cell_x >= DESKTOP_ICON_CELL_W ||
        cell_y >= DESKTOP_ICON_CELL_H) return -1;
    const int icon = row * 2 + column;
    return icon < 5 ? icon : -1;
}

static void draw_window(int idx) {
    if (idx < 0 || idx >= APP_COUNT) return;
    WindowState& w = g_windows[idx];
    if (!w.open || w.minimized) return;

    const bool active = idx == g_active_app;
    const uint32_t frame = rgb(g_theme.surface_color());
    const uint32_t title_bg = rgb(active ? g_theme.accent_tint()
                                         : g_theme.surface_high());
    const uint32_t border = rgb(active ? g_theme.accent_color()
                                       : g_theme.outline());
    const uint32_t title_fg = active ? text_primary() : text_secondary();
    const int radius = 10;
    const int inset = 5;
    const uint8_t frame_opacity = active
        ? (g_theme.dark_mode ? 190 : 184)
        : (g_theme.dark_mode ? 168 : 162);
    const uint8_t title_opacity = active
        ? (g_theme.dark_mode ? 118 : 132)
        : (g_theme.dark_mode ? 96 : 108);

    cos_raylib_ui::fill_round_rect({w.x + 9, w.y + 11, w.w, w.h}, radius + 1,
                             g_theme.dark_mode ? 0x0E080BU : 0x4A2F3AU,
                             g_theme.dark_mode ? 132 : 92);
    draw_glass_panel({w.x, w.y, w.w, w.h}, radius + 1, frame,
                     frame_opacity, border, active ? 220 : 168,
                     g_theme.dark_mode ? 24 : 48);
    const bool title_visible = cos_raylib_ui::clip_intersects(
        {w.x, w.y, w.w, WINDOW_TITLE_H + 2});
    if (title_visible) {
        cos_raylib_ui::fill_round_rect({w.x + inset, w.y + inset,
                                        w.w - inset * 2, WINDOW_TITLE_H - inset},
                                 radius - 2, title_bg, title_opacity);
        cos_raylib_ui::fill_round_rect({w.x + inset + 1, w.y + inset + 1,
                                        w.w - inset * 2 - 2, 16},
                                 radius - 3, 0xFFFFFFU,
                                 g_theme.dark_mode ? 24 : 56);
        cos_raylib_ui::draw_line(w.x + inset, w.y + WINDOW_TITLE_H,
                           w.x + w.w - inset, w.y + WINDOW_TITLE_H,
                           border, 1, active ? 140 : 100);

        for (int i = 0; i < 3; ++i) {
            const bool hovered = window_control_hit(w, i, g_mouse_x, g_mouse_y);
            draw_window_control(window_control_x(w, i), window_control_y(w),
                                i, hovered);
        }

        const int title_icon_size = 26;
        const int title_icon_y = w.y + (WINDOW_TITLE_H - title_icon_size) / 2;
        const int title_x = w.x + 54;
        const int available_title_w = window_control_x(w, 0) - title_x - 12;
        const char* title = app_title((AppIconId)idx);
        int title_size = 14;
        if (cos_raylib_ui::text_width(title, title_size, cos_gfx::FONT_MEDIUM) > available_title_w) {
            title = app_short_title((AppIconId)idx);
            title_size = 12;
        }
        cos_raylib_ui::draw_icon((cos_gfx::IconId)(idx + 1), w.x + 17,
                                 title_icon_y, title_icon_size);
        cos_raylib_ui::draw_text(title_x, w.y + (WINDOW_TITLE_H - title_size) / 2,
                           title, title_size, title_fg, cos_gfx::FONT_MEDIUM);
    }

    const int content_x = w.x + inset;
    const int content_y = w.y + WINDOW_TITLE_H + 2;
    const int content_w = w.w - inset * 2;
    const int content_h = w.h - WINDOW_TITLE_H - inset - 2;
    if (cos_raylib_ui::clip_intersects({content_x, content_y, content_w, content_h})) {
        if ((AppIconId)idx == ICON_BROWSER)
            cos_browser::draw(content_x, content_y, content_w, content_h);
        else
            cos_apps::draw((AppIconId)idx, content_x, content_y, content_w, content_h);
    }
}

static bool contains_query_ascii_casefold(const char* text, const char* query,
                                           size_t query_len) {
    if (!text || !query || query_len == 0) return false;
    for (const char* p = text; *p; ++p) {
        size_t i = 0;
        while (i < query_len && p[i] &&
               ((p[i] >= 'A' && p[i] <= 'Z' ? p[i] + ('a' - 'A') : p[i]) ==
                (query[i] >= 'A' && query[i] <= 'Z' ? query[i] + ('a' - 'A') : query[i]))) ++i;
        if (i == query_len) return true;
    }
    return false;
}

static bool app_matches(AppIconId id, const char* query) {
    if (!query || !query[0]) return true;
    const size_t query_len = strlen(query);
    return contains_query_ascii_casefold(app_title(id), query, query_len) ||
           contains_query_ascii_casefold(app_title_english(id), query, query_len);
}

static int filtered_app_count() {
    int count = 0;
    for (int i = 0; i < APP_COUNT; ++i) if (app_matches(app_at(i), g_menu_search)) ++count;
    return count;
}

static int filtered_app_at(int selected) {
    int count = 0;
    for (int i = 0; i < APP_COUNT; ++i) {
        if (!app_matches(app_at(i), g_menu_search)) continue;
        if (count++ == selected) return i;
    }
    return -1;
}

static void menu_bounds(int* x_out, int* y_out, int* w_out, int* h_out) {
    int w = min_i(MENU_W, g_screen_w - 24);
    if (w < 1) w = g_screen_w;
    int h = min_i(MENU_H, g_screen_h - PANEL_H - 24);
    if (h < 1) h = g_screen_h - PANEL_H;
    int x = (g_screen_w - w) / 2;
    int y = g_screen_h - PANEL_H - h - 12;
    if (x < 0) x = 0;
    if (y < 8) y = 8;
    if (x_out) *x_out = x;
    if (y_out) *y_out = y;
    if (w_out) *w_out = w;
    if (h_out) *h_out = h;
}

static int menu_grid_columns(int width) {
    if (g_menu_all_apps) return width >= 430 ? 3 : 2;
    return width >= 560 ? 5 : (width >= 430 ? 4 : 3);
}

static int menu_grid_cell_height(int height) {
    if (g_menu_all_apps) return min_i(112, max_i(68, (height - 174) / 3));
    return min_i(82, max_i(60, (height - 272) / 2));
}

static int menu_grid_y(int y) { return y + 108; }
static int menu_footer_y(int y, int h) { return y + h - 54; }

static void draw_menu() {
    int x, y, w, h;
    menu_bounds(&x, &y, &w, &h);
    const uint32_t surface = rgb(g_theme.surface_raised());
    const uint32_t search_bg = rgb(g_theme.surface_color());
    const uint32_t outline = rgb(g_theme.outline());
    const uint32_t muted = text_secondary();

    cos_raylib_ui::fill_round_rect({x + 4, y + 8, w, h}, MENU_RADIUS, 0x0E080BU, 84);
    draw_glass_panel({x, y, w, h}, MENU_RADIUS, surface,
                     g_theme.dark_mode ? 204 : 220, outline, 190,
                     g_theme.dark_mode ? 24 : 48);

    const int search_x = x + 20;
    const int search_y = y + 18;
    const int search_w = w - 40;
    cos_raylib_ui::fill_round_rect({search_x, search_y, search_w, 42}, 9,
                             search_bg, 224);
    cos_raylib_ui::stroke_round_rect({search_x, search_y, search_w, 42}, 9,
                               g_menu_search_focused ? accent() : outline,
                               g_menu_search_focused ? 2 : 1,
                               g_menu_search_focused ? 220 : 156);
    cos_raylib_ui::draw_circle(search_x + 20, search_y + 19, 6, muted);
    cos_raylib_ui::draw_circle(search_x + 20, search_y + 19, 3, search_bg);
    cos_raylib_ui::draw_line(search_x + 24, search_y + 23, search_x + 29,
                       search_y + 28, muted, 2);
    const char* placeholder = tr("Поиск приложений и настроек",
                                 "Search apps and settings");
    cos_raylib_ui::draw_text(search_x + 42, search_y + 12,
                       g_menu_search[0] ? g_menu_search : placeholder, 13,
                       g_menu_search[0] ? text_primary() : muted);

    const char* section = g_menu_all_apps
        ? tr("Все приложения", "All apps") : tr("Закреплено", "Pinned");
    cos_raylib_ui::draw_text(x + 22, y + 77, section, 16, text_primary(),
                       cos_gfx::FONT_MEDIUM);
    const int mode_x = x + w - 128;
    const int mode_y = y + 70;
    const char* mode_label = g_menu_all_apps
        ? tr("Закреплено  ‹", "Pinned  ‹") : tr("Все приложения  ›", "All apps  ›");
    cos_raylib_ui::fill_round_rect({mode_x, mode_y, 106, 30}, 8,
                             rgb(g_theme.surface_high()), 206);
    cos_raylib_ui::draw_text(mode_x + 9, mode_y + 8, mode_label, 10,
                       text_secondary(), cos_gfx::FONT_MEDIUM);

    const int cols = menu_grid_columns(w);
    const int gap = g_menu_all_apps ? 8 : 5;
    const int cell_w = (w - 36 - gap * (cols - 1)) / cols;
    const int cell_h = menu_grid_cell_height(h);
    const int grid_x = x + 18;
    const int grid_y = menu_grid_y(y);
    const int footer_y = menu_footer_y(y, h);
    const int count = filtered_app_count();
    int drawn = 0;
    for (int i = 0; i < APP_COUNT; ++i) {
        AppIconId id = app_at(i);
        if (!app_matches(id, g_menu_search)) continue;
        int col = drawn % cols;
        int row = drawn / cols;
        int item_x = grid_x + col * (cell_w + gap);
        int item_y = grid_y + row * cell_h;
        if (item_y + cell_h > footer_y - 6) break;
        bool selected = drawn == g_menu_selection;
        bool hovered = point_in(g_mouse_x, g_mouse_y, item_x, item_y,
                                cell_w, cell_h - 3);
        if (selected || hovered) {
            cos_raylib_ui::fill_round_rect({item_x, item_y, cell_w, cell_h - 3}, 9,
                                     selected ? rgb(g_theme.selection())
                                              : rgb(g_theme.surface_highest()),
                                     selected ? 188 : 132);
        }
        const int icon_size = g_menu_all_apps ? 38 : 34;
        cos_raylib_ui::draw_icon((cos_gfx::IconId)((int)id + 1),
                           item_x + (cell_w - icon_size) / 2,
                           item_y + (g_menu_all_apps ? 10 : 7), icon_size);
        const char* label = app_short_title(id);
        int label_size = g_menu_all_apps ? 12 : 11;
        if (cos_raylib_ui::text_width(label, label_size, cos_gfx::FONT_MEDIUM) > cell_w - 8)
            label_size = 10;
        int label_w = cos_raylib_ui::text_width(label, label_size, cos_gfx::FONT_MEDIUM);
        int label_y = item_y + (g_menu_all_apps ? 60 : 47);
        cos_raylib_ui::draw_text(item_x + (cell_w - label_w) / 2, label_y,
                           label, label_size,
                           selected ? rgb(g_theme.on_selection()) : text_primary(),
                           cos_gfx::FONT_MEDIUM);
        if (g_windows[(int)id].open)
            cos_raylib_ui::draw_circle(item_x + cell_w / 2, item_y + cell_h - 11,
                                 2, accent());
        ++drawn;
    }

    if (count == 0) {
        cos_raylib_ui::draw_text(x + 24, grid_y + 18,
                           tr("Совпадений нет — попробуйте другой запрос",
                              "No matches. Try another search."),
                           13, muted);
    }

    if (!g_menu_all_apps && h >= 500) {
        const int recommended_y = y + 284;
        cos_raylib_ui::draw_text(x + 22, recommended_y,
                           tr("Рекомендуем", "Recommended"), 14,
                           text_primary(), cos_gfx::FONT_MEDIUM);
        const AppIconId recommended[3] = {ICON_SHOWCASE, ICON_SETTINGS, ICON_EDITOR};
        const char* details[3] = {
            tr("Начало работы", "Get started"),
            tr("Оформление", "Personalize"),
            tr("welcome.txt", "welcome.txt")
        };
        const int rec_gap = 8;
        const int rec_w = (w - 36 - rec_gap * 2) / 3;
        const int rec_y = recommended_y + 25;
        for (int i = 0; i < 3; ++i) {
            int rx = x + 18 + i * (rec_w + rec_gap);
            bool hovered = point_in(g_mouse_x, g_mouse_y, rx, rec_y, rec_w, 52);
            cos_raylib_ui::fill_round_rect({rx, rec_y, rec_w, 52}, 8,
                                     hovered ? rgb(g_theme.surface_highest())
                                             : rgb(g_theme.surface_high()),
                                     hovered ? 224 : 188);
            cos_raylib_ui::draw_icon((cos_gfx::IconId)((int)recommended[i] + 1),
                               rx + 10, rec_y + 13, 26);
            cos_raylib_ui::draw_text(rx + 44, rec_y + 9,
                               app_short_title(recommended[i]), 11,
                               text_primary(), cos_gfx::FONT_MEDIUM);
            cos_raylib_ui::draw_text(rx + 44, rec_y + 29, details[i], 9, muted);
        }

        const int recent_y = y + 374;
        cos_raylib_ui::draw_text(x + 22, recent_y,
                           tr("Недавние", "Recent"), 13,
                           text_primary(), cos_gfx::FONT_MEDIUM);
        const char* recent_names[2] = {"welcome.txt", "appearance.conf"};
        const char* recent_paths[2] = {"/home/user", "/etc"};
        const cos_gfx::IconId recent_icons[2] = {cos_gfx::ICON_EDITOR,
                                                 cos_gfx::ICON_SETTINGS};
        const int recent_w = (w - 44) / 2;
        for (int i = 0; i < 2; ++i) {
            int rx = x + 18 + i * (recent_w + 8);
            int ry = recent_y + 22;
            bool hovered = point_in(g_mouse_x, g_mouse_y, rx, ry, recent_w, 42);
            cos_raylib_ui::fill_round_rect({rx, ry, recent_w, 42}, 8,
                                     hovered ? rgb(g_theme.surface_highest())
                                             : rgb(g_theme.surface_high()),
                                     hovered ? 224 : 188);
            cos_raylib_ui::draw_icon(recent_icons[i], rx + 10, ry + 8, 25);
            cos_raylib_ui::draw_text(rx + 44, ry + 6, recent_names[i], 11,
                               text_primary(), cos_gfx::FONT_MEDIUM);
            cos_raylib_ui::draw_text(rx + 44, ry + 23, recent_paths[i], 9, muted);
        }
    }

    cos_raylib_ui::draw_line(x + 18, footer_y, x + w - 18, footer_y, outline, 1, 180);
    cos_raylib_ui::draw_icon(cos_gfx::ICON_START, x + 20, footer_y + 11, 30);
    cos_raylib_ui::draw_text(x + 58, footer_y + 8,
                       tr("Пользователь", "Local user"), 12,
                       text_primary(), cos_gfx::FONT_MEDIUM);
    cos_raylib_ui::draw_text(x + 58, footer_y + 26,
                       tr("Сеанс C_OS", "C_OS session"), 9, muted);
    const int power_x = x + w - 56;
    const int power_y = footer_y + 7;
    bool power_hover = point_in(g_mouse_x, g_mouse_y, power_x, power_y, 38, 38);
    cos_raylib_ui::fill_round_rect({power_x, power_y, 38, 38}, 9,
                             power_hover ? rgb(g_theme.surface_highest())
                                         : rgb(g_theme.surface_high()), 255);
    cos_raylib_ui::draw_circle(power_x + 19, power_y + 19, 8, text_secondary());
    cos_raylib_ui::fill_rect({power_x + 16, power_y + 8, 6, 10}, surface);
    cos_raylib_ui::draw_line(power_x + 19, power_y + 7, power_x + 19,
                       power_y + 17, text_primary(), 2);
}

static void draw_panel_button(int x, int y, int w, int h, const char* label, bool active) {
    const uint32_t bg = active ? accent() : rgb(g_theme.surface_high());
    const uint32_t fg = active ? rgb(g_theme.on_accent()) : text_primary();
    cos_raylib_ui::fill_round_rect({x, y, w, h}, 9, bg,
                             active ? 176 : 142);
    cos_raylib_ui::fill_round_rect({x + 1, y + 1, w - 2, min_i(10, h / 3)},
                             5, 0xFFFFFFU, active ? 40 : 26);
    if (!active)
        cos_raylib_ui::stroke_round_rect({x, y, w, h}, 9,
                                   rgb(g_theme.outline_soft()), 1, 142);
    int tw = cos_raylib_ui::text_width(label, 12, cos_gfx::FONT_MEDIUM);
    int th = cos_raylib_ui::font_line_height(12, cos_gfx::FONT_MEDIUM);
    cos_raylib_ui::draw_text(x + (w - tw) / 2, y + (h - th) / 2, label, 12, fg,
                       cos_gfx::FONT_MEDIUM);
}

static void quick_panel_bounds(int* x_out, int* y_out, int* w_out, int* h_out) {
    int w = min_i(QUICK_PANEL_W, g_screen_w - 20);
    int h = min_i(QUICK_PANEL_H, g_screen_h - PANEL_H - 16);
    if (w < 1) w = g_screen_w;
    if (h < 1) h = g_screen_h - PANEL_H;
    int x = g_screen_w - w - 12;
    int y = g_screen_h - PANEL_H - h - 12;
    if (x < 4) x = 4;
    if (y < 8) y = 8;
    if (x_out) *x_out = x;
    if (y_out) *y_out = y;
    if (w_out) *w_out = w;
    if (h_out) *h_out = h;
}

static void widgets_panel_bounds(int* x_out, int* y_out, int* w_out, int* h_out) {
    int w = min_i(WIDGETS_PANEL_W, g_screen_w - 20);
    int h = min_i(WIDGETS_PANEL_H, g_screen_h - PANEL_H - 16);
    if (w < 1) w = g_screen_w;
    if (h < 1) h = g_screen_h - PANEL_H;
    int x = g_screen_w - w - 12;
    int y = g_screen_h - PANEL_H - h - 12;
    if (x < 4) x = 4;
    if (y < 8) y = 8;
    if (x_out) *x_out = x;
    if (y_out) *y_out = y;
    if (w_out) *w_out = w;
    if (h_out) *h_out = h;
}

static void widgets_button_bounds(int* x_out, int* y_out, int* w_out, int* h_out) {
    const int w = taskbar_widgets_width();
    if (x_out) *x_out = 18;
    if (y_out) *y_out = g_screen_h - PANEL_H + 14;
    if (w_out) *w_out = w;
    if (h_out) *h_out = 40;
}

static void desktop_clock_widget_bounds(int* x_out, int* y_out, int* w_out, int* h_out) {
    const int w = g_screen_w >= 250 ? 192 : 0;
    const int x = g_screen_w - w - 18;
    const int y = 18;
    if (x_out) *x_out = x;
    if (y_out) *y_out = y;
    if (w_out) *w_out = w;
    if (h_out) *h_out = 118;
}

static void desktop_system_widget_bounds(int* x_out, int* y_out, int* w_out, int* h_out) {
    int clock_x, clock_y, w, clock_h;
    desktop_clock_widget_bounds(&clock_x, &clock_y, &w, &clock_h);
    int y = clock_y + clock_h + 12;
    int h = min_i(194, g_screen_h - PANEL_H - 18 - y);
    if (h < 150) w = 0;
    if (x_out) *x_out = clock_x;
    if (y_out) *y_out = y;
    if (w_out) *w_out = w;
    if (h_out) *h_out = h;
}

static const char* system_network_label() {
    if (g_system_status.network_ready)
        return tr("Подключена", "Connected");
    if (g_system_status.network_available)
        return tr("Ожидание IP", "Waiting for IP");
    return tr("Нет подключения", "Offline");
}

static uint32_t system_network_color() {
    if (g_system_status.network_ready) return 0x78E6A0U;
    if (g_system_status.network_available) return 0xFFBE5AU;
    return rgb(g_theme.muted_text());
}

static const char* system_storage_label(storage_state_t state) {
    switch (state) {
        case STORAGE_STATE_MOUNTED: return tr("Готова", "Mounted");
        case STORAGE_STATE_SCANNING: return tr("Проверка диска", "Checking disk");
        case STORAGE_STATE_BLANK: return tr("Пустой диск", "Blank disk");
        case STORAGE_STATE_UNSUPPORTED_DEVICE: return tr("Не поддержан", "Unsupported");
        case STORAGE_STATE_UNRECOGNIZED: return tr("Неизв. ФС", "Unknown FS");
        case STORAGE_STATE_IO_ERROR: return tr("Ошибка I/O", "I/O error");
        case STORAGE_STATE_NO_SPACE: return tr("Нет места", "Disk full");
        case STORAGE_STATE_NO_DEVICE:
        default: return tr("Нет диска", "No disk");
    }
}

static uint32_t system_storage_color(storage_state_t state) {
    if (state == STORAGE_STATE_MOUNTED) return 0x78E6A0U;
    if (state == STORAGE_STATE_SCANNING) return rgb(g_theme.accent_color());
    if (state == STORAGE_STATE_BLANK || state == STORAGE_STATE_UNSUPPORTED_DEVICE ||
        state == STORAGE_STATE_UNRECOGNIZED) return 0xFFBE5AU;
    if (state == STORAGE_STATE_IO_ERROR || state == STORAGE_STATE_NO_SPACE)
        return rgb(g_theme.error_color());
    return rgb(g_theme.muted_text());
}

static void format_uptime(uint32_t minutes, char* out, size_t out_size) {
    if (minutes >= 24U * 60U) {
        snprintf(out, out_size, "%u %s %02u %s", minutes / (24U * 60U),
                 tr("д", "d"), (minutes / 60U) % 24U, tr("ч", "h"));
    } else if (minutes >= 60U) {
        snprintf(out, out_size, "%u %s %02u %s", minutes / 60U,
                 tr("ч", "h"), minutes % 60U, tr("мин", "m"));
    } else {
        snprintf(out, out_size, "%u %s", minutes, tr("мин", "min"));
    }
}

static void draw_system_widget_card(int x, int y, int w, int h) {
    const bool compact = h < 170 || w < 240;
    const int pad = w >= 260 ? 16 : 12;
    const int inner_w = w - pad * 2;
    const int right = x + w - pad;
    const int font_size = 9;
    const uint32_t muted = text_secondary();

    cos_raylib_ui::fill_round_rect({x + 3, y + 5, w, h}, 14, 0x0E080BU, 56);
    draw_glass_panel({x, y, w, h}, 14, rgb(g_theme.surface_raised()),
                     g_theme.dark_mode ? 204 : 220,
                     rgb(g_theme.outline()), 184,
                     g_theme.dark_mode ? 20 : 40);
    cos_raylib_ui::fill_round_rect({x + pad, y + 12, 4, 14}, 2, accent());
    cos_raylib_ui::draw_text(x + pad + 10, y + 13, tr("СИСТЕМА", "SYSTEM"), 10,
                       text_primary(), cos_gfx::FONT_MEDIUM);

    char memory_text[32];
    snprintf(memory_text, sizeof(memory_text), "%u / %u MiB",
             g_system_status.free_heap_mib, g_system_status.total_heap_mib);
    const int memory_y = y + (compact ? 31 : 40);
    cos_raylib_ui::draw_text(x + pad, memory_y,
                       tr("СВОБОДНО / ВСЕГО", "FREE HEAP"), 8, muted,
                       cos_gfx::FONT_MEDIUM);
    const int memory_text_w = cos_raylib_ui::text_width(memory_text, font_size,
                                                   cos_gfx::FONT_MEDIUM);
    cos_raylib_ui::draw_text(right - memory_text_w, memory_y - 1, memory_text, font_size,
                       text_primary(), cos_gfx::FONT_MEDIUM);

    const int bar_y = memory_y + (compact ? 16 : 19);
    const int bar_h = 5;
    cos_raylib_ui::fill_round_rect({x + pad, bar_y, inner_w, bar_h}, 3,
                             rgb(g_theme.surface_highest()), 255);
    const int free_percent = g_system_status.heap_used_percent > 100U
                           ? 0 : (int)(100U - g_system_status.heap_used_percent);
    const int fill_w = inner_w * free_percent / 100;
    if (fill_w > 0)
        cos_raylib_ui::fill_round_rect({x + pad, bar_y, fill_w, bar_h}, 3, accent(), 255);

    const int network_y = bar_y + (compact ? 14 : 22);
    const uint32_t network_color = rgb(system_network_color());
    cos_raylib_ui::draw_circle(x + pad + 3, network_y + 4, 3, network_color);
    cos_raylib_ui::draw_text(x + pad + 12, network_y,
                       tr("СЕТЬ", "NETWORK"), font_size, muted,
                       cos_gfx::FONT_MEDIUM);
    const char* network_label = system_network_label();
    const int network_text_w = cos_raylib_ui::text_width(network_label, font_size,
                                                    cos_gfx::FONT_MEDIUM);
    cos_raylib_ui::draw_text(right - network_text_w, network_y, network_label, font_size,
                       network_color, cos_gfx::FONT_MEDIUM);

    char network_detail[32];
    if (g_system_status.network_ready) {
        if (g_system_status.ipv4[0])
            snprintf(network_detail, sizeof(network_detail), "IPv4  %s", g_system_status.ipv4);
        else
            strcpy(network_detail, tr("Подключена", "Connected"));
    } else if (g_system_status.network_available) {
        strcpy(network_detail, tr("Ожидание DHCP", "Waiting for DHCP"));
    } else {
        strcpy(network_detail, tr("Сетевой адаптер не готов", "Adapter not ready"));
    }
    const int detail_y = network_y + 13;
    cos_raylib_ui::draw_text(x + pad + 12, detail_y, network_detail, 8, muted);

    const int storage_y = detail_y + (compact ? 17 : 23);
    const uint32_t storage_color = rgb(system_storage_color(g_system_status.storage));
    cos_raylib_ui::draw_circle(x + pad + 3, storage_y + 4, 3, storage_color);
    cos_raylib_ui::draw_text(x + pad + 12, storage_y,
                       tr("ДИСК", "STORAGE"), font_size, muted,
                       cos_gfx::FONT_MEDIUM);
    const char* storage_label = system_storage_label(g_system_status.storage);
    const int storage_text_w = cos_raylib_ui::text_width(storage_label, font_size,
                                                    cos_gfx::FONT_MEDIUM);
    cos_raylib_ui::draw_text(right - storage_text_w, storage_y, storage_label, font_size,
                       storage_color, cos_gfx::FONT_MEDIUM);

    char uptime_text[32];
    format_uptime(g_system_status.uptime_minutes, uptime_text, sizeof(uptime_text));
    const int uptime_y = storage_y + (compact ? 18 : 24);
    cos_raylib_ui::draw_text(x + pad, uptime_y, tr("РАБОТАЕТ", "UPTIME"), 8, muted,
                       cos_gfx::FONT_MEDIUM);
    const int uptime_text_w = cos_raylib_ui::text_width(uptime_text, font_size,
                                                   cos_gfx::FONT_MEDIUM);
    cos_raylib_ui::draw_text(right - uptime_text_w, uptime_y - 1, uptime_text, font_size,
                       text_primary(), cos_gfx::FONT_MEDIUM);
}

static void draw_quick_panel() {
    int x, y, w, h;
    quick_panel_bounds(&x, &y, &w, &h);
    const uint32_t panel = rgb(g_theme.surface_raised());
    const uint32_t outline = rgb(g_theme.outline());
    cos_raylib_ui::fill_round_rect({x + 4, y + 8, w, h}, 16, 0x0E080BU, 84);
    draw_glass_panel({x, y, w, h}, 16, panel,
                     g_theme.dark_mode ? 204 : 220, outline, 190,
                     g_theme.dark_mode ? 24 : 48);
    cos_raylib_ui::draw_text(x + 20, y + 18,
                       tr("Быстрые настройки", "Quick settings"), 17,
                       text_primary(), cos_gfx::FONT_MEDIUM);
    cos_raylib_ui::draw_text(x + w - 84, y + 22, g_clock, 12,
                       text_secondary(), cos_gfx::FONT_MEDIUM);

    char ip[32];
    bool ip_ok = network_get_ipv4(ip, sizeof(ip));
    const int inner_x = x + 16;
    const int inner_w = w - 32;
    cos_raylib_ui::fill_round_rect({inner_x, y + 54, inner_w, 54}, 10,
                             rgb(ip_ok ? g_theme.accent_tint() : g_theme.surface_high()), 255);
    cos_raylib_ui::draw_circle(inner_x + 20, y + 75, 9, ip_ok ? accent() : text_secondary());
    cos_raylib_ui::draw_circle(inner_x + 20, y + 75, 4, rgb(g_theme.surface_high()));
    cos_raylib_ui::draw_text(inner_x + 40, y + 62,
                       ip_ok ? tr("Подключено", "Connected") : tr("Нет соединения", "Offline"),
                       13, text_primary(), cos_gfx::FONT_MEDIUM);
    cos_raylib_ui::draw_text(inner_x + 40, y + 82,
                       ip_ok ? ip : tr("Проверьте сеть виртуальной машины", "Check the VM network adapter"),
                       10, text_secondary());

    const int tile_gap = 8;
    const int tile_w = (inner_w - tile_gap) / 2;
    const int tile_h = 48;
    const int tile_y1 = y + 118;
    const int tile_y2 = y + 174;
    draw_panel_button(inner_x, tile_y1, tile_w, tile_h,
                      g_theme.dark_mode ? tr("Тёмная тема", "Dark mode")
                                        : tr("Светлая тема", "Light mode"),
                      g_theme.dark_mode);
    draw_panel_button(inner_x + tile_w + tile_gap, tile_y1, tile_w, tile_h,
                      speaker_is_muted() ? tr("Звук выкл.", "Sound off")
                                         : tr("Звук вкл.", "Sound on"),
                      !speaker_is_muted());
    draw_panel_button(inner_x, tile_y2, tile_w, tile_h,
                      g_theme.russian_ui ? "Русский" : "English", false);
    draw_panel_button(inner_x + tile_w + tile_gap, tile_y2, tile_w, tile_h,
                      tr("Настройки", "Settings"), false);

    const int volume_y = y + 232;
    const int volume_h = 62;
    cos_raylib_ui::fill_round_rect({inner_x, volume_y, inner_w, volume_h}, 10,
                             rgb(g_theme.surface_high()), 255);
    char volume_text[32];
    snprintf(volume_text, sizeof(volume_text), "%s  %d%%",
             tr("Громкость", "Volume"), speaker_get_volume());
    cos_raylib_ui::draw_text(inner_x + 14, volume_y + 9, volume_text, 11,
                       text_primary(), cos_gfx::FONT_MEDIUM);
    const int slider_x = inner_x + 14;
    const int slider_w = inner_w - 28;
    const int slider_y = volume_y + 42;
    const int volume = speaker_get_volume() < 0 ? 0 :
                       (speaker_get_volume() > 100 ? 100 : speaker_get_volume());
    const int filled_w = slider_w * volume / 100;
    cos_raylib_ui::fill_round_rect({slider_x, slider_y - 2, slider_w, 4}, 2,
                             rgb(g_theme.surface_highest()), 255);
    cos_raylib_ui::fill_round_rect({slider_x, slider_y - 2, filled_w, 4}, 2,
                             accent(), 255);
    cos_raylib_ui::draw_circle(slider_x + filled_w, slider_y, 7, accent());

    draw_panel_button(inner_x, y + 310, inner_w, 42,
                      tr("Перезапустить C_OS", "Restart C_OS"), false);
    cos_raylib_ui::draw_text(inner_x + 2, y + h - 17,
                       tr("Изменения сеанса хранятся в памяти", "Session changes are held in memory"),
                       9, text_secondary());
}

static void draw_widgets_panel() {
    int x, y, w, h;
    widgets_panel_bounds(&x, &y, &w, &h);
    const uint32_t panel = rgb(g_theme.surface_raised());
    const uint32_t outline = rgb(g_theme.outline());
    cos_raylib_ui::fill_round_rect({x + 4, y + 8, w, h}, 16, 0x0E080BU, 84);
    draw_glass_panel({x, y, w, h}, 16, panel,
                     g_theme.dark_mode ? 204 : 220, outline, 190,
                     g_theme.dark_mode ? 24 : 48);
    cos_raylib_ui::draw_text(x + 18, y + 17, tr("Виджеты", "Widgets"), 18,
                       text_primary(), cos_gfx::FONT_MEDIUM);
    cos_raylib_ui::draw_text(x + 18, y + 39,
                       tr("Часы и состояние системы", "Clock and system status"),
                       10, text_secondary());
    const int close_x = x + w - 42;
    const bool close_hover = point_in(g_mouse_x, g_mouse_y, close_x, y + 10, 30, 30);
    cos_raylib_ui::fill_round_rect({close_x, y + 10, 30, 30}, 8,
                             close_hover ? rgb(g_theme.surface_highest())
                                         : rgb(g_theme.surface_high()), 255);
    cos_raylib_ui::draw_text(close_x + 9, y + 14, "×", 18, text_primary(), cos_gfx::FONT_MEDIUM);

    const int inner_x = x + 16;
    const int inner_w = w - 32;
    const int clock_y = y + 56;
    cos_raylib_ui::fill_round_rect({inner_x, clock_y, inner_w, 132}, 12,
                             rgb(g_theme.surface_high()), 255);
    cos_raylib_ui::fill_round_rect({inner_x + 14, clock_y + 12, 4, 13}, 2, accent());
    cos_raylib_ui::draw_text(inner_x + 24, clock_y + 13,
                       tr("МЕСТНОЕ ВРЕМЯ", "LOCAL TIME"), 9,
                       text_secondary(), cos_gfx::FONT_MEDIUM);
    if (g_clock_widget_enabled) {
        cos_raylib_ui::draw_text(inner_x + 14, clock_y + 39, g_clock, 32,
                           text_primary(), cos_gfx::FONT_MEDIUM);
        cos_raylib_ui::draw_text(inner_x + 16, clock_y + 84, g_date, 10, text_secondary());

        rtc_time_t now;
        rtc_read(&now);
        const int cx = x + w - 65;
        const int cy = clock_y + 68;
        const int radius = 36;
        cos_raylib_ui::draw_circle(cx, cy, radius, rgb(g_theme.surface_highest()));
        cos_raylib_ui::draw_circle(cx, cy, radius - 3, rgb(g_theme.surface_raised()));
        static const int hand_x[12] = {0, 19, 33, 38, 33, 19, 0, -19, -33, -38, -33, -19};
        static const int hand_y[12] = {-38, -33, -19, 0, 19, 33, 38, 33, 19, 0, -19, -33};
        for (int tick = 0; tick < 12; ++tick) {
            cos_raylib_ui::draw_line(cx + hand_x[tick] * 29 / 38,
                               cy + hand_y[tick] * 29 / 38,
                               cx + hand_x[tick] * 33 / 38,
                               cy + hand_y[tick] * 33 / 38,
                               text_secondary(), 1);
        }
        const int hour = (int)(now.hour % 12U);
        const int minute = (int)((now.minute / 5U) % 12U);
        cos_raylib_ui::draw_line(cx, cy, cx + hand_x[hour] / 2,
                           cy + hand_y[hour] / 2, text_primary(), 3);
        cos_raylib_ui::draw_line(cx, cy, cx + hand_x[minute] * 3 / 4,
                           cy + hand_y[minute] * 3 / 4, accent(), 2);
        cos_raylib_ui::draw_circle(cx, cy, 3, accent());
    } else {
        cos_raylib_ui::draw_text(inner_x + 14, clock_y + 63,
                           tr("Виджет скрыт", "Widget hidden"), 13, text_secondary());
    }

    const int system_y = y + 198;
    draw_system_widget_card(inner_x, system_y, inner_w, 144);

    const int toggle_y = y + h - 42;
    const int toggle_gap = 8;
    const int toggle_w = (inner_w - toggle_gap) / 2;
    draw_panel_button(inner_x, toggle_y, toggle_w, 32,
                      tr("Часы", "Clock"), g_clock_widget_enabled);
    draw_panel_button(inner_x + toggle_w + toggle_gap, toggle_y, toggle_w, 32,
                      tr("Система", "System"), g_system_widget_enabled);
}

static void draw_desktop_widgets() {
    if (g_clock_widget_enabled) {
        int x, y, w, h;
        desktop_clock_widget_bounds(&x, &y, &w, &h);
        if (w > 0 && cos_raylib_ui::clip_intersects({x - 6, y - 6, w + 12, h + 12})) {
            cos_raylib_ui::fill_round_rect({x + 4, y + 6, w, h}, 14, 0x0E080BU, 72);
            draw_glass_panel({x, y, w, h}, 14,
                             rgb(g_theme.surface_raised()),
                             g_theme.dark_mode ? 204 : 220,
                             rgb(g_theme.outline()), 184,
                             g_theme.dark_mode ? 20 : 40);
            cos_raylib_ui::fill_round_rect({x + 14, y + 11, 4, 13}, 2, accent());
            cos_raylib_ui::draw_text(x + 24, y + 12,
                               tr("МЕСТНОЕ ВРЕМЯ", "LOCAL TIME"), 8,
                               text_secondary(), cos_gfx::FONT_MEDIUM);
            cos_raylib_ui::draw_text(x + 14, y + 34, g_clock, 25,
                               text_primary(), cos_gfx::FONT_MEDIUM);
            cos_raylib_ui::draw_text(x + 15, y + 70, g_date, 10, text_secondary());

            const int cx = x + w - 48;
            const int cy = y + 62;
            const int radius = 34;
            cos_raylib_ui::draw_circle(cx, cy, radius, rgb(g_theme.surface_highest()));
            cos_raylib_ui::draw_circle(cx, cy, radius - 3, rgb(g_theme.surface_raised()));
            static const int hand_x[12] = {0, 17, 29, 34, 29, 17, 0, -17, -29, -34, -29, -17};
            static const int hand_y[12] = {-34, -29, -17, 0, 17, 29, 34, 29, 17, 0, -17, -29};
            for (int tick = 0; tick < 12; ++tick) {
                cos_raylib_ui::draw_line(cx + hand_x[tick] * 26 / 34,
                                   cy + hand_y[tick] * 26 / 34,
                                   cx + hand_x[tick] * 30 / 34,
                                   cy + hand_y[tick] * 30 / 34,
                                   text_secondary(), 1);
            }
            rtc_time_t now;
            rtc_read(&now);
            const int hour = (int)(now.hour % 12U);
            const int minute = (int)((now.minute / 5U) % 12U);
            cos_raylib_ui::draw_line(cx, cy, cx + hand_x[hour] / 2,
                               cy + hand_y[hour] / 2, text_primary(), 3);
            cos_raylib_ui::draw_line(cx, cy, cx + hand_x[minute] * 3 / 4,
                               cy + hand_y[minute] * 3 / 4, accent(), 2);
            cos_raylib_ui::draw_circle(cx, cy, 3, accent());
        }
    }

    if (g_system_widget_enabled) {
        int x, y, w, h;
        desktop_system_widget_bounds(&x, &y, &w, &h);
        if (w > 0 && h >= 150 &&
            cos_raylib_ui::clip_intersects({x - 6, y - 6, w + 12, h + 12}))
            draw_system_widget_card(x, y, w, h);
    }
}

static void draw_panel() {
    const int y = g_screen_h - PANEL_H;
    const uint32_t panel = panel_bg();
    const uint32_t outline = rgb(g_theme.outline());
    const int btn_y = y + 11;
    const int dock_x = min_i(12, max_i(0, (g_screen_w - 1) / 2));
    const int dock_w = max_i(1, g_screen_w - dock_x * 2);
    const cos_gfx::Rect dock = {dock_x, y + 5, dock_w, 60};
    cos_raylib_ui::fill_round_rect({dock_x + 2, y + 9, dock_w - 4, 60}, 20,
                             g_theme.dark_mode ? 0x0E080BU : 0x4A2F3AU,
                             g_theme.dark_mode ? 104 : 44);
    draw_glass_panel(dock, 20, panel,
                     g_theme.dark_mode ? 180 : 194, outline,
                     g_theme.dark_mode ? 168 : 142,
                     g_theme.dark_mode ? 20 : 46);

    const int start_x = taskbar_start_x();
    const int start_y = taskbar_start_y();
    const bool start_hover = point_in(g_mouse_x, g_mouse_y, start_x, start_y,
                                      TASKBAR_START_W, TASKBAR_START_H);
    const int start_cx = start_x + TASKBAR_START_W / 2;
    const int start_cy = start_y + TASKBAR_START_H / 2;
    if (g_menu_open || start_hover)
        cos_raylib_ui::draw_circle(start_cx, start_cy, 34,
                                   rgb(g_theme.accent_tint()), 196);
    cos_raylib_ui::draw_circle(start_cx, start_cy, 32, outline, 176);
    cos_raylib_ui::draw_circle(start_cx, start_cy, 30,
                               rgb(g_theme.accent_tint()),
                               (g_menu_open || start_hover) ? 180 : 92);
    cos_raylib_ui::draw_icon(cos_gfx::ICON_START, start_cx - 29,
                             start_cy - 29, 58);

    const int search_x = taskbar_search_x();
    const int search_w = taskbar_search_width();
    const bool search_hover = point_in(g_mouse_x, g_mouse_y, search_x, btn_y,
                                       search_w, 46);
    const uint32_t search_bg = g_theme.dark_mode
        ? rgb(g_theme.surface_high()) : 0xF7F5FAU;
    cos_raylib_ui::fill_round_rect({search_x, btn_y + 3, search_w, 40}, 12,
                             search_bg, search_hover ? 222 : 184);
    cos_raylib_ui::stroke_round_rect({search_x, btn_y + 3, search_w, 40}, 12,
                               outline, 1, search_hover ? 174 : 124);
    cos_raylib_ui::draw_circle(search_x + 18, btn_y + 21, 5, text_secondary());
    cos_raylib_ui::draw_circle(search_x + 18, btn_y + 21, 2, search_bg);
    cos_raylib_ui::draw_line(search_x + 22, btn_y + 25, search_x + 27,
                       btn_y + 30, text_secondary(), 2);
    cos_raylib_ui::draw_text(search_x + 34, btn_y + 17,
                       tr("Поиск", "Search"), 12, text_secondary());

    int widgets_x, widgets_y, widgets_w, widgets_h;
    widgets_button_bounds(&widgets_x, &widgets_y, &widgets_w, &widgets_h);
    if (widgets_w >= 28) {
        const bool widgets_hover = point_in(g_mouse_x, g_mouse_y, widgets_x, widgets_y,
                                            widgets_w, widgets_h);
        cos_raylib_ui::fill_round_rect({widgets_x, widgets_y, widgets_w, widgets_h}, 10,
                                 (g_widgets_open || widgets_hover)
                                     ? rgb(g_theme.surface_highest()) : panel,
                                 g_widgets_open ? 190 : (widgets_hover ? 208 : 138));
        const uint32_t glyph = g_widgets_open ? accent() : text_secondary();
        const int glyph_x = widgets_x + (widgets_w >= 76 ? 9 : (widgets_w - 16) / 2);
        const int glyph_y = widgets_y + (widgets_w >= 76 ? 10 : 4);
        cos_raylib_ui::fill_round_rect({glyph_x, glyph_y, 7, 7}, 2, glyph);
        cos_raylib_ui::fill_round_rect({glyph_x + 9, glyph_y, 7, 7}, 2, accent());
        cos_raylib_ui::fill_round_rect({glyph_x, glyph_y + 9, 7, 7}, 2, accent());
        cos_raylib_ui::fill_round_rect({glyph_x + 9, glyph_y + 9, 7, 7}, 2, glyph);
        if (widgets_w >= 76) {
            cos_raylib_ui::draw_text(widgets_x + 34, widgets_y + 13,
                               tr("Виджеты", "Widgets"), 10, text_primary(),
                               cos_gfx::FONT_MEDIUM);
        } else if (widgets_w >= 52) {
            const char* label = tr("Виджеты", "Widgets");
            const int text_w = cos_raylib_ui::text_width(label, 8, cos_gfx::FONT_MEDIUM);
            cos_raylib_ui::draw_text(widgets_x + (widgets_w - text_w) / 2,
                               widgets_y + 25, label, 8, text_primary(),
                               cos_gfx::FONT_MEDIUM);
        }
    }

    const int pin_x = taskbar_pin_x();
    const int pin_count = taskbar_pin_count();
    for (int i = 0; i < pin_count; ++i) {
        AppIconId id = taskbar_app_at(i);
        const int xx = pin_x + i * TASKBAR_SLOT_W;
        const bool running = g_windows[(int)id].open;
        const bool active = g_active_app == (int)id;
        const bool hovered = point_in(g_mouse_x, g_mouse_y, xx, btn_y,
                                      TASKBAR_SLOT_W - 2, 46);
        if (running || hovered) {
            const cos_gfx::Rect slot = {xx + 1, btn_y, TASKBAR_SLOT_W - 4, 46};
            const uint32_t slot_tint = active
                ? rgb(g_theme.accent_tint())
                : rgb(g_theme.surface_highest());
            const uint8_t slot_opacity = active ? 174 : (running ? 118 : 142);
            cos_raylib_ui::fill_round_rect(slot, 10, slot_tint, slot_opacity);
            cos_raylib_ui::fill_round_rect({slot.x + 2, slot.y + 1,
                                            slot.w - 4, 13},
                                           7, 0xFFFFFFU,
                                           active ? 46 : 24);
            cos_raylib_ui::stroke_round_rect(slot, 10,
                                       active ? accent() : outline, 1,
                                       active ? 186 : (running ? 130 : 98));
        }
        cos_raylib_ui::draw_icon((cos_gfx::IconId)((int)id + 1), xx + 8, btn_y + 8, 28);
        if (running) {
            const int indicator_w = active ? 20 : 8;
            cos_raylib_ui::fill_round_rect({xx + (TASKBAR_SLOT_W - indicator_w) / 2,
                                      y + PANEL_H - 5, indicator_w, 3},
                                     2, active ? accent() : text_secondary());
        }
    }

    const int tray_x = taskbar_tray_x();
    const int tray_w = taskbar_tray_width();
    const int tray_h = 46;
    const bool tray_hover = point_in(g_mouse_x, g_mouse_y, tray_x, btn_y, tray_w, tray_h);
    if (g_quick_open || tray_hover)
        cos_raylib_ui::fill_round_rect({tray_x, btn_y, tray_w, tray_h}, 11,
                                 rgb(g_theme.surface_high()),
                                 g_quick_open ? 178 : 134);

    const uint32_t net_color = network_is_ready() ? 0x78E6A0U : text_secondary();
    cos_raylib_ui::draw_circle(tray_x + 16, btn_y + 23, 6, net_color);
    cos_raylib_ui::draw_circle(tray_x + 16, btn_y + 23, 2, panel);
    cos_raylib_ui::draw_text(tray_x + 31, btn_y + 16,
                       speaker_is_muted() ? "×" : "♪", 14,
                       text_primary(), cos_gfx::FONT_MEDIUM);
    cos_raylib_ui::draw_text(tray_x + 55, btn_y + 17,
                       g_theme.russian_ui ? "RU" : "EN", 10,
                       text_primary(), cos_gfx::FONT_MEDIUM);

    const int clock_x = tray_x + (tray_w >= 200 ? 91 : 82);
    cos_raylib_ui::draw_text(clock_x, btn_y + 8, g_clock, 12,
                       text_primary(), cos_gfx::FONT_MEDIUM);
    if (tray_w >= 150)
        cos_raylib_ui::draw_text(clock_x, btn_y + 27, g_date, 9, text_secondary());

    const int quick_x = tray_x + tray_w - 20;
    const uint32_t quick_color = g_quick_open ? accent() : text_secondary();
    cos_raylib_ui::draw_line(quick_x + 3, btn_y + 16, quick_x + 17, btn_y + 16,
                       quick_color, 2);
    cos_raylib_ui::draw_circle(quick_x + 8, btn_y + 16, 3, panel);
    cos_raylib_ui::draw_circle(quick_x + 8, btn_y + 16, 2, quick_color);
    cos_raylib_ui::draw_line(quick_x + 3, btn_y + 24, quick_x + 17, btn_y + 24,
                       quick_color, 2);
    cos_raylib_ui::draw_circle(quick_x + 13, btn_y + 24, 3, panel);
    cos_raylib_ui::draw_circle(quick_x + 13, btn_y + 24, 2, quick_color);
}

static cos_gfx::PointerShape pointer_shape_at(int x, int y) {
    if (cos_browser::is_loading()) return cos_gfx::POINTER_WAIT;

    if (g_menu_open) {
        int menu_x, menu_y, menu_w, menu_h;
        menu_bounds(&menu_x, &menu_y, &menu_w, &menu_h);
        if (point_in(x, y, menu_x, menu_y, menu_w, menu_h))
            return cos_gfx::POINTER_HAND;
    }
    if (g_quick_open) {
        int panel_x, panel_y, panel_w, panel_h;
        quick_panel_bounds(&panel_x, &panel_y, &panel_w, &panel_h);
        if (point_in(x, y, panel_x, panel_y, panel_w, panel_h))
            return cos_gfx::POINTER_HAND;
    }
    if (g_widgets_open) {
        int panel_x, panel_y, panel_w, panel_h;
        widgets_panel_bounds(&panel_x, &panel_y, &panel_w, &panel_h);
        if (point_in(x, y, panel_x, panel_y, panel_w, panel_h))
            return cos_gfx::POINTER_HAND;
    }

    const int panel_y = g_screen_h - PANEL_H;
    const int button_y = panel_y + 11;
    if (y >= panel_y) {
        int widgets_x, widgets_y, widgets_w, widgets_h;
        widgets_button_bounds(&widgets_x, &widgets_y, &widgets_w, &widgets_h);
        if (point_in(x, y, taskbar_start_x(), taskbar_start_y(), TASKBAR_START_W, TASKBAR_START_H) ||
            point_in(x, y, taskbar_search_x(), button_y + 3, taskbar_search_width(), 40) ||
            (widgets_w >= 28 && point_in(x, y, widgets_x, widgets_y, widgets_w, widgets_h)) ||
            x >= taskbar_tray_x()) return cos_gfx::POINTER_HAND;
        const int pin_x = taskbar_pin_x();
        for (int i = 0; i < taskbar_pin_count(); ++i) {
            if (point_in(x, y, pin_x + i * TASKBAR_SLOT_W, button_y,
                         TASKBAR_SLOT_W - 2, 46)) return cos_gfx::POINTER_HAND;
        }
    }

    for (int z = g_zcount - 1; z >= 0; --z) {
        int idx = g_zorder[z];
        const WindowState& window = g_windows[idx];
        if (window.open && !window.minimized &&
            point_in(x, y, window.x, window.y, window.w, window.h))
            return cos_gfx::POINTER_HAND;
    }

    if (desktop_icon_at(x, y) >= 0) return cos_gfx::POINTER_HAND;
    return cos_gfx::POINTER_ARROW;
}

static bool animate_wait_pointer(void) {
    if (!cos_browser::is_loading() || g_mouse_x < 0 || g_mouse_y < 0) return false;
    uint32_t now = pit_get_ticks();
    if ((uint32_t)(now - g_last_pointer_animation_tick) < 80U) return false;
    g_last_pointer_animation_tick = now;
    invalidate_pointer_at(g_mouse_x, g_mouse_y);
    return true;
}

static void draw_scene(void*) {
    cos_raylib_ui::clear(0x150B11U);
    draw_wallpaper();
    draw_desktop_widgets();
    for (int i = 0; i < g_zcount; ++i) {
        const int idx = g_zorder[i];
        if (idx < 0 || idx >= APP_COUNT) continue;
        const WindowState& window = g_windows[idx];
        if (!window.open || window.minimized ||
            !cos_raylib_ui::clip_intersects({window.x - 8, window.y - 8,
                                             window.w + 24, window.h + 28}))
            continue;
        draw_window(idx);
    }
    if (cos_raylib_ui::clip_intersects(
            {0, g_screen_h - PANEL_H, g_screen_w, PANEL_H}))
        draw_panel();
    if (g_menu_open) {
        int x, y, w, h;
        menu_bounds(&x, &y, &w, &h);
        if (cos_raylib_ui::clip_intersects({x - 8, y - 8, w + 16, h + 20}))
            draw_menu();
    }
    if (g_quick_open) {
        int x, y, w, h;
        quick_panel_bounds(&x, &y, &w, &h);
        if (cos_raylib_ui::clip_intersects({x - 8, y - 8, w + 16, h + 20}))
            draw_quick_panel();
    }
    if (g_widgets_open) {
        int x, y, w, h;
        widgets_panel_bounds(&x, &y, &w, &h);
        if (cos_raylib_ui::clip_intersects({x - 8, y - 8, w + 16, h + 20}))
            draw_widgets_panel();
    }
    if (g_mouse_x >= 0 && g_mouse_y >= 0 &&
        cos_raylib_ui::clip_intersects({g_mouse_x - 2, g_mouse_y - 2, 48, 48})) {
        cos_raylib_ui::draw_pointer(g_mouse_x, g_mouse_y,
                                    pointer_shape_at(g_mouse_x, g_mouse_y),
                                    0xFFFFFFU, 40);
    }
    ++g_desktop_redraw_count;
}

static void report_desktop_redraws() {
    if (g_desktop_redraw_count == g_last_reported_redraw_count) return;

    uint32_t second = pit_get_seconds();
    if (g_last_redraw_report_second != 0xFFFFFFFFU &&
        second == g_last_redraw_report_second) return;

    serial_write("[C_OS:GUI] desktop-redraw count=");
    serial_write_hex32(g_desktop_redraw_count);
    serial_write("\r\n");
    g_last_reported_redraw_count = g_desktop_redraw_count;
    g_last_redraw_report_second = second;
}

static void invalidate() {
    /* Reserve full-screen invalidation for global appearance/language changes and init. */
    cos_raylib_ui::invalidate_all();
}

static void invalidate_clock() {
    invalidate_taskbar_clock();
    if (g_quick_open) invalidate_quick_clock();
    if (g_widgets_open) invalidate_widgets_clock_preview();
    if (g_clock_widget_enabled) invalidate_desktop_clock_widget();
}

static void invalidate_pointer_at(int x, int y) {
    cos_raylib_ui::invalidate({x - 2, y - 2, 48, 48});
}

static void invalidate_hover_at(int x, int y) {
    invalidate_pointer_at(x, y);

    if (g_menu_open) {
        int menu_x, menu_y, menu_w, menu_h;
        menu_bounds(&menu_x, &menu_y, &menu_w, &menu_h);
        if (point_in(x, y, menu_x, menu_y, menu_w, menu_h))
            invalidate_menu_area();
    }
    for (int z = g_zcount - 1; z >= 0; --z) {
        int idx = g_zorder[z];
        const WindowState& window = g_windows[idx];
        if (!window.open || window.minimized) continue;
        if (point_in(x, y, window.x, window.y, window.w, WINDOW_TITLE_H))
            invalidate_window_chrome(idx);
    }
}

static void invalidate_window_at(int x, int y, int w, int h) {
    cos_raylib_ui::invalidate({x - 8, y - 8, w + 24, h + 28});
}

static void invalidate_window(int index) {
    if (index < 0 || index >= APP_COUNT) return;
    const WindowState& window = g_windows[index];
    if (!window.open || window.minimized) return;
    invalidate_window_at(window.x, window.y, window.w, window.h);
}

static void invalidate_window_chrome(int index) {
    if (index < 0 || index >= APP_COUNT) return;
    const WindowState& window = g_windows[index];
    if (!window.open || window.minimized) return;
    cos_raylib_ui::invalidate({window.x - 2, window.y - 2,
                         window.w + 4, WINDOW_TITLE_H + 4});
    cos_raylib_ui::invalidate({window.x - 2, window.y + WINDOW_TITLE_H - 2,
                         4, window.h - WINDOW_TITLE_H + 4});
    cos_raylib_ui::invalidate({window.x + window.w - 2, window.y + WINDOW_TITLE_H - 2,
                         4, window.h - WINDOW_TITLE_H + 4});
    cos_raylib_ui::invalidate({window.x - 2, window.y + window.h - 2,
                         window.w + 4, 4});
}

static void invalidate_taskbar_app_slots(void) {
    const int capacity = taskbar_slot_capacity();
    if (capacity <= 0) return;
    const int x = taskbar_pin_x();
    const int y = g_screen_h - PANEL_H;
    cos_raylib_ui::invalidate({x - 2, y + 8, capacity * TASKBAR_SLOT_W + 4, 60});
}

static void invalidate_start_button(void) {
    cos_raylib_ui::invalidate({taskbar_start_x() - 2, g_screen_h - PANEL_H + 2,
                         TASKBAR_START_W + 4, 66});
}

static void invalidate_quick_indicator(void) {
    const int panel_y = g_screen_h - PANEL_H;
    const int tray_x = taskbar_tray_x();
    const int tray_w = taskbar_tray_width();
    cos_raylib_ui::invalidate({tray_x - 2, panel_y + 9, tray_w + 4, 50});
}

static void invalidate_speaker_indicator(void) {
    const int panel_y = g_screen_h - PANEL_H;
    cos_raylib_ui::invalidate({taskbar_tray_x() + 27, panel_y + 21, 28, 30});
}

static void invalidate_menu_area(void) {
    int x, y, w, h;
    menu_bounds(&x, &y, &w, &h);
    cos_raylib_ui::invalidate({x - 8, y - 8, w + 16, h + 20});
}

static void invalidate_quick_panel_area(void) {
    int x, y, w, h;
    quick_panel_bounds(&x, &y, &w, &h);
    cos_raylib_ui::invalidate({x - 8, y - 8, w + 16, h + 20});
}

static void invalidate_widgets_panel_area(void) {
    int x, y, w, h;
    widgets_panel_bounds(&x, &y, &w, &h);
    cos_raylib_ui::invalidate({x - 8, y - 8, w + 16, h + 20});
}

static int taskbar_hover_target(int x, int y) {
    const int panel_y = g_screen_h - PANEL_H;
    const int button_y = panel_y + 11;
    if (y < panel_y || y >= g_screen_h) return 0;

    if (point_in(x, y, taskbar_start_x(), taskbar_start_y(), TASKBAR_START_W, TASKBAR_START_H)) return 1;
    if (point_in(x, y, taskbar_search_x(), button_y, taskbar_search_width(), 46)) return 2;

    int widgets_x, widgets_y, widgets_w, widgets_h;
    widgets_button_bounds(&widgets_x, &widgets_y, &widgets_w, &widgets_h);
    if (widgets_w >= 28 && point_in(x, y, widgets_x, widgets_y, widgets_w, widgets_h)) return 3;

    const int pin_x = taskbar_pin_x();
    for (int i = 0; i < taskbar_pin_count(); ++i) {
        if (point_in(x, y, pin_x + i * TASKBAR_SLOT_W, button_y,
                     TASKBAR_SLOT_W - 2, 46)) return 10 + i;
    }

    if (point_in(x, y, taskbar_tray_x(), button_y, taskbar_tray_width(), 46)) return 32;
    return 0;
}

static bool widgets_close_hover_at(int x, int y) {
    if (!g_widgets_open) return false;
    int panel_x, panel_y, panel_w, panel_h;
    widgets_panel_bounds(&panel_x, &panel_y, &panel_w, &panel_h);
    return point_in(x, y, panel_x + panel_w - 42, panel_y + 10, 30, 30);
}

static void invalidate_widgets_close_button(void) {
    int panel_x, panel_y, panel_w, panel_h;
    widgets_panel_bounds(&panel_x, &panel_y, &panel_w, &panel_h);
    const int close_x = panel_x + panel_w - 42;
    cos_raylib_ui::invalidate({close_x - 2, panel_y + 8, 34, 34});
}

static void invalidate_taskbar_hover_at(int x, int y) {
    const int panel_y = g_screen_h - PANEL_H;
    const int button_y = panel_y + 11;
    if (y < panel_y || y >= g_screen_h) return;

    const int start_x = taskbar_start_x();
    if (point_in(x, y, start_x, taskbar_start_y(), TASKBAR_START_W, TASKBAR_START_H))
        invalidate_start_button();

    const int search_x = taskbar_search_x();
    const int search_w = taskbar_search_width();
    if (point_in(x, y, search_x, button_y, search_w, 46))
        cos_raylib_ui::invalidate({search_x - 2, button_y - 2, search_w + 4, 50});

    int widgets_x, widgets_y, widgets_w, widgets_h;
    widgets_button_bounds(&widgets_x, &widgets_y, &widgets_w, &widgets_h);
    if (widgets_w >= 28 && point_in(x, y, widgets_x, widgets_y, widgets_w, widgets_h))
        cos_raylib_ui::invalidate({widgets_x - 2, widgets_y - 2, widgets_w + 4, widgets_h + 4});

    const int pin_x = taskbar_pin_x();
    for (int i = 0; i < taskbar_pin_count(); ++i) {
        const int slot_x = pin_x + i * TASKBAR_SLOT_W;
        if (point_in(x, y, slot_x, button_y, TASKBAR_SLOT_W - 2, 46))
            cos_raylib_ui::invalidate({slot_x - 2, button_y - 2, TASKBAR_SLOT_W, 50});
    }

    const int tray_x = taskbar_tray_x();
    const int tray_w = taskbar_tray_width();
    if (point_in(x, y, tray_x, button_y, tray_w, 46))
        cos_raylib_ui::invalidate({tray_x - 2, button_y - 2, tray_w + 4, 50});
}

static void invalidate_taskbar_clock(void) {
    const int panel_y = g_screen_h - PANEL_H;
    const int tray_x = taskbar_tray_x();
    const int tray_w = taskbar_tray_width();
    const int clock_x = tray_x + (tray_w >= 200 ? 91 : 82);
    cos_raylib_ui::invalidate({clock_x - 2, panel_y + 15, 82, 36});
}

static void invalidate_taskbar_network_indicator(void) {
    const int panel_y = g_screen_h - PANEL_H;
    const int tray_x = taskbar_tray_x();
    cos_raylib_ui::invalidate({tray_x + 7, panel_y + 25, 19, 19});
}

static void invalidate_quick_clock(void) {
    int x, y, w, h;
    quick_panel_bounds(&x, &y, &w, &h);
    cos_raylib_ui::invalidate({x + w - 92, y + 15, 82, 28});
}

static void invalidate_quick_network_area(void) {
    int x, y, w, h;
    quick_panel_bounds(&x, &y, &w, &h);
    cos_raylib_ui::invalidate({x + 10, y + 48, w - 20, 66});
}

static void invalidate_widgets_clock_preview(void) {
    int x, y, w, h;
    widgets_panel_bounds(&x, &y, &w, &h);
    cos_raylib_ui::invalidate({x + 10, y + 50, w - 20, 144});
}

static void invalidate_widgets_system_preview(void) {
    int x, y, w, h;
    widgets_panel_bounds(&x, &y, &w, &h);
    cos_raylib_ui::invalidate({x + 10, y + 192, w - 20, 156});
}

static void invalidate_desktop_clock_widget(void) {
    int x, y, w, h;
    desktop_clock_widget_bounds(&x, &y, &w, &h);
    if (w > 0) cos_raylib_ui::invalidate({x - 6, y - 6, w + 12, h + 12});
}

static void invalidate_desktop_system_widget(void) {
    int x, y, w, h;
    desktop_system_widget_bounds(&x, &y, &w, &h);
    if (w > 0 && h >= 150)
        cos_raylib_ui::invalidate({x - 6, y - 6, w + 12, h + 12});
}

static void invalidate_system_status(uint8_t changes) {
    if (changes == SYSTEM_STATUS_UNCHANGED) return;
    if (g_system_widget_enabled) invalidate_desktop_system_widget();
    if (g_widgets_open) invalidate_widgets_system_preview();
    if (changes & SYSTEM_STATUS_NETWORK) {
        invalidate_taskbar_network_indicator();
        if (g_quick_open) invalidate_quick_network_area();
    }
}

static void invalidate_overlay_transition(bool menu_was_open, bool quick_was_open,
                                          bool widgets_was_open) {
    bool menu_changed = menu_was_open != g_menu_open;
    bool quick_changed = quick_was_open != g_quick_open;
    bool widgets_changed = widgets_was_open != g_widgets_open;
    if (menu_changed) {
        invalidate_menu_area();
        invalidate_start_button();
    }
    if (quick_changed) {
        invalidate_quick_panel_area();
        invalidate_quick_indicator();
    }
    if (widgets_changed) {
        invalidate_widgets_panel_area();
        int button_x, button_y, button_w, button_h;
        widgets_button_bounds(&button_x, &button_y, &button_w, &button_h);
        if (button_w >= 28)
            cos_raylib_ui::invalidate({button_x - 2, button_y - 2,
                                 button_w + 4, button_h + 4});
    }
}

static void refresh_theme_internal() {
    save_theme_preferences();
    invalidate();
}

static bool handle_menu_click(int x, int y) {
    int mx, my, mw, mh;
    menu_bounds(&mx, &my, &mw, &mh);
    if (!point_in(x, y, mx, my, mw, mh)) {
        g_menu_open = false;
        g_menu_search_focused = false;
        return false;
    }

    if (point_in(x, y, mx + 20, my + 18, mw - 40, 42)) {
        g_menu_search_focused = true;
        g_quick_open = false;
        invalidate_menu_area();
        return true;
    }
    if (point_in(x, y, mx + mw - 128, my + 70, 106, 30)) {
        g_menu_all_apps = !g_menu_all_apps;
        g_menu_selection = 0;
        invalidate_menu_area();
        return true;
    }

    const int cols = menu_grid_columns(mw);
    const int gap = g_menu_all_apps ? 8 : 5;
    const int cell_w = (mw - 36 - gap * (cols - 1)) / cols;
    const int cell_h = menu_grid_cell_height(mh);
    const int grid_x = mx + 18;
    const int grid_y = menu_grid_y(my);
    const int footer_y = menu_footer_y(my, mh);
    int drawn = 0;
    for (int i = 0; i < APP_COUNT; ++i) {
        AppIconId id = app_at(i);
        if (!app_matches(id, g_menu_search)) continue;
        int col = drawn % cols;
        int row = drawn / cols;
        int item_x = grid_x + col * (cell_w + gap);
        int item_y = grid_y + row * cell_h;
        if (item_y + cell_h > footer_y - 6) break;
        if (point_in(x, y, item_x, item_y, cell_w, cell_h - 3)) {
            open_window(id);
            return true;
        }
        ++drawn;
    }

    if (!g_menu_all_apps && mh >= 500) {
        const int recommended_y = my + 309;
        const int rec_gap = 8;
        const int rec_w = (mw - 36 - rec_gap * 2) / 3;
        const AppIconId recommended[3] = {ICON_SHOWCASE, ICON_SETTINGS, ICON_EDITOR};
        for (int i = 0; i < 3; ++i) {
            int rx = mx + 18 + i * (rec_w + rec_gap);
            if (point_in(x, y, rx, recommended_y, rec_w, 52)) {
                if (i == 2) cos_apps::editor_open_file("/home/user/welcome.txt");
                open_window(recommended[i]);
                return true;
            }
        }
        const int recent_y = my + 396;
        const int recent_w = (mw - 44) / 2;
        if (point_in(x, y, mx + 18, recent_y, recent_w, 42)) {
            cos_apps::editor_open_file("/home/user/welcome.txt");
            open_window(ICON_EDITOR);
            return true;
        }
        if (point_in(x, y, mx + 26 + recent_w, recent_y, recent_w, 42)) {
            open_window(ICON_SETTINGS);
            return true;
        }
    }

    if (point_in(x, y, mx + mw - 56, footer_y + 7, 38, 38)) {
        system_poweroff();
        return true;
    }
    return true;
}

static bool handle_quick_click(int x, int y) {
    int px, py, w, h;
    quick_panel_bounds(&px, &py, &w, &h);
    if (!point_in(x, y, px, py, w, h)) {
        g_quick_open = false;
        return false;
    }

    const int inner_x = px + 16;
    const int inner_w = w - 32;
    const int gap = 8;
    const int tile_w = (inner_w - gap) / 2;
    if (point_in(x, y, inner_x, py + 118, tile_w, 48)) {
        g_theme.dark_mode = !g_theme.dark_mode;
        refresh_theme_internal();
    } else if (point_in(x, y, inner_x + tile_w + gap, py + 118, tile_w, 48)) {
        speaker_set_muted(!speaker_is_muted());
        invalidate_quick_panel_area();
        invalidate_speaker_indicator();
    } else if (point_in(x, y, inner_x, py + 174, tile_w, 48)) {
        g_theme.russian_ui = !g_theme.russian_ui;
        save_language_preference();
    } else if (point_in(x, y, inner_x + tile_w + gap, py + 174, tile_w, 48)) {
        open_window(ICON_SETTINGS);
    } else if (point_in(x, y, inner_x, py + 232, inner_w, 62)) {
        const int slider_x = inner_x + 14;
        const int slider_w = inner_w - 28;
        int value = slider_w > 0 ? (x - slider_x) * 100 / slider_w : 0;
        if (value < 0) value = 0;
        if (value > 100) value = 100;
        speaker_set_volume(value);
        speaker_set_muted(value == 0);
        invalidate_quick_panel_area();
        invalidate_speaker_indicator();
    } else if (point_in(x, y, inner_x, py + 310, inner_w, 42)) {
        system_reboot();
    }
    return true;
}

static bool handle_widgets_click(int x, int y) {
    int px, py, w, h;
    widgets_panel_bounds(&px, &py, &w, &h);
    if (!point_in(x, y, px, py, w, h)) {
        g_widgets_open = false;
        return false;
    }

    const int close_x = px + w - 42;
    if (point_in(x, y, close_x, py + 10, 30, 30)) {
        g_widgets_open = false;
        return true;
    }

    const int inner_x = px + 16;
    const int inner_w = w - 32;
    const int gap = 8;
    const int toggle_w = (inner_w - gap) / 2;
    const int toggle_y = py + h - 42;
    if (point_in(x, y, inner_x, toggle_y, toggle_w, 32)) {
        g_clock_widget_enabled = !g_clock_widget_enabled;
        invalidate_widgets_panel_area();
        invalidate_desktop_clock_widget();
    } else if (point_in(x, y, inner_x + toggle_w + gap, toggle_y, toggle_w, 32)) {
        g_system_widget_enabled = !g_system_widget_enabled;
        invalidate_widgets_panel_area();
        invalidate_desktop_system_widget();
    }
    return true;
}

static void begin_window_drag(int idx, int x, int y, bool title_drag) {
    if (idx < 0 || idx >= APP_COUNT) return;
    WindowState& window = g_windows[idx];
    if (window.placement != COS_WINDOW_PLACE_NORMAL) {
        const int old_x = window.x;
        const int old_y = window.y;
        const int old_w = window.w > 0 ? window.w : 1;
        const int old_h = window.h > 0 ? window.h : 1;
        int relative_x = (x - old_x) * window.saved_w / old_w;
        int relative_y = title_drag
            ? y - old_y
            : (y - old_y) * window.saved_h / old_h;
        restore_window_geometry(idx);
        if (relative_x < 8) relative_x = 8;
        if (relative_x > window.w - 8) relative_x = window.w - 8;
        if (relative_y < 0) relative_y = 0;
        if (relative_y >= window.h) relative_y = window.h - 1;
        g_drag_dx = relative_x;
        g_drag_dy = relative_y;
        invalidate_window_at(old_x, old_y, old_w, old_h);
        invalidate_window(idx);
    } else {
        g_drag_dx = x - window.x;
        g_drag_dy = y - window.y;
    }
    g_drag_app = idx;
    g_drag_moved = false;
}

static bool handle_window_click(int x, int y) {
    for (int z = g_zcount - 1; z >= 0; --z) {
        int idx = g_zorder[z];
        WindowState& w = g_windows[idx];
        if (!w.open || w.minimized || !point_in(x, y, w.x, w.y, w.w, w.h)) continue;
        if (g_active_app != idx) bring_to_front(idx);
        if (y < w.y + WINDOW_TITLE_H) {
            if (window_control_hit(w, 0, x, y)) {
                minimize_window(idx);
            } else if (window_control_hit(w, 1, x, y)) {
                toggle_maximize(idx);
            } else if (window_control_hit(w, 2, x, y)) {
                close_window(idx);
            } else {
                const bool modifier_drag = keyboard_is_super() || keyboard_is_alt();
                if (modifier_drag) {
                    g_last_title_click_app = -1;
                } else {
                    const uint32_t now = pit_get_ticks();
                    int click_dx = x - g_last_title_click_x;
                    int click_dy = y - g_last_title_click_y;
                    if (click_dx < 0) click_dx = -click_dx;
                    if (click_dy < 0) click_dy = -click_dy;
                    if (g_last_title_click_app == idx &&
                        (uint32_t)(now - g_last_title_click_tick) <= 360U &&
                        click_dx <= 8 && click_dy <= 8) {
                        g_last_title_click_app = -1;
                        toggle_maximize(idx);
                        return true;
                    }
                    g_last_title_click_app = idx;
                    g_last_title_click_tick = now;
                    g_last_title_click_x = x;
                    g_last_title_click_y = y;
                }

                begin_window_drag(idx, x, y, true);
                if (keyboard_is_super()) g_super_shortcut_used = true;
            }
            return true;
        }
        if (keyboard_is_super() || keyboard_is_alt()) {
            begin_window_drag(idx, x, y, false);
            if (keyboard_is_super()) g_super_shortcut_used = true;
            return true;
        }
        int content_x = x - (w.x + 1);
        int content_y = y - (w.y + WINDOW_TITLE_H);
        int content_w = w.w - 2;
        int content_h = w.h - WINDOW_TITLE_H - 1;
        if ((AppIconId)idx == ICON_BROWSER)
            (void)cos_browser::mouse_down(content_x, content_y, content_w, content_h);
        else
            (void)cos_apps::mouse_down((AppIconId)idx, content_x, content_y, content_w, content_h);
        invalidate_window(idx);
        return true;
    }
    return false;
}

static void handle_mouse_press(int x, int y) {
    if (keyboard_is_super()) g_super_shortcut_used = true;
    const bool menu_was_open = g_menu_open;
    const bool quick_was_open = g_quick_open;
    const bool widgets_was_open = g_widgets_open;
    if (g_menu_open) {
        bool inside = handle_menu_click(x, y);
        if (inside) return;
    }
    if (g_quick_open) {
        bool inside = handle_quick_click(x, y);
        if (inside) return;
    }
    if (g_widgets_open) {
        bool inside = handle_widgets_click(x, y);
        if (inside) return;
    }

    const int panel_y = g_screen_h - PANEL_H;
    const int button_y = panel_y + 11;
    if (y >= panel_y) {
        const int start_x = taskbar_start_x();
        if (point_in(x, y, start_x, taskbar_start_y(), TASKBAR_START_W, TASKBAR_START_H)) {
            g_menu_open = !menu_was_open;
            g_quick_open = false;
            g_widgets_open = false;
            g_menu_search_focused = false;
            g_menu_all_apps = false;
            return;
        }
        const int search_x = taskbar_search_x();
        if (point_in(x, y, search_x, button_y + 3, taskbar_search_width(), 40)) {
            g_menu_open = true;
            g_quick_open = false;
            g_widgets_open = false;
            g_menu_search_focused = true;
            g_menu_all_apps = false;
            return;
        }
        int widgets_x, widgets_y, widgets_w, widgets_h;
        widgets_button_bounds(&widgets_x, &widgets_y, &widgets_w, &widgets_h);
        if (widgets_w >= 28 && point_in(x, y, widgets_x, widgets_y, widgets_w, widgets_h)) {
            g_widgets_open = !widgets_was_open;
            g_menu_open = false;
            g_quick_open = false;
            g_menu_search_focused = false;
            return;
        }
        if (x >= taskbar_tray_x()) {
            g_quick_open = !quick_was_open;
            g_menu_open = false;
            g_widgets_open = false;
            return;
        }
        const int pin_x = taskbar_pin_x();
        for (int i = 0; i < taskbar_pin_count(); ++i) {
            const int xx = pin_x + i * TASKBAR_SLOT_W;
            if (point_in(x, y, xx, button_y, TASKBAR_SLOT_W - 2, 46)) {
                toggle_window(taskbar_app_at(i));
                return;
            }
        }
        return;
    }

    if (handle_window_click(x, y)) return;
    const int desktop_icon = desktop_icon_at(x, y);
    if (desktop_icon >= 0) {
        static const AppIconId ids[5] = {
            ICON_BROWSER, ICON_FILES, ICON_EDITOR, ICON_APPCENTER, ICON_SETTINGS
        };
        if (desktop_icon == 2) cos_apps::editor_open_file("/home/user/welcome.txt");
        open_window(ids[desktop_icon]);
        return;
    }
    g_menu_open = false;
    g_quick_open = false;
}

static void move_dragged_window_to(int x, int y) {
    if (g_drag_app < 0 || g_drag_app >= APP_COUNT) return;
    WindowState& window = g_windows[g_drag_app];
    if (!window.open || window.minimized) return;

    const int old_x = window.x;
    const int old_y = window.y;
    const int old_w = window.w;
    const int old_h = window.h;
    cos_window_rect_t dragged = {window.x, window.y, window.w, window.h};
    dragged = cos_window_drag_rect(dragged, x, y, g_drag_dx, g_drag_dy,
                                   g_screen_w, g_screen_h, PANEL_H, 90);
    window.x = dragged.x;
    window.y = dragged.y;

    if (window.x != old_x || window.y != old_y) {
        g_drag_moved = true;
        invalidate_window_at(old_x, old_y, old_w, old_h);
        invalidate_window_at(window.x, window.y, window.w, window.h);
    }
}

static void handle_mouse() {
    mouse_state_t state;
    mouse_get_state(&state);
    cos_raylib_post_mouse_state(state.x, state.y, state.buttons, state.scroll_delta);
    const bool down = (state.buttons & MOUSE_LEFT) != 0;
    const bool was_down = (g_previous_buttons & MOUSE_LEFT) != 0;
    const bool moved = state.x != g_mouse_x || state.y != g_mouse_y;
    if (moved) {
        const int old_mouse_x = g_mouse_x;
        const int old_mouse_y = g_mouse_y;
        g_mouse_x = state.x;
        g_mouse_y = state.y;
        if (widgets_close_hover_at(old_mouse_x, old_mouse_y) !=
            widgets_close_hover_at(g_mouse_x, g_mouse_y))
            invalidate_widgets_close_button();
        if (taskbar_hover_target(old_mouse_x, old_mouse_y) !=
            taskbar_hover_target(g_mouse_x, g_mouse_y)) {
            invalidate_taskbar_hover_at(old_mouse_x, old_mouse_y);
            invalidate_taskbar_hover_at(g_mouse_x, g_mouse_y);
        }
        invalidate_hover_at(old_mouse_x, old_mouse_y);
        invalidate_hover_at(g_mouse_x, g_mouse_y);
    }

    /* Apply the final packet too: PS/2 may report the release and last delta together. */
    if (g_drag_app >= 0 && (down || was_down))
        move_dragged_window_to(state.x, state.y);

    if (state.scroll_delta && g_active_app >= 0) {
        WindowState& w = g_windows[g_active_app];
        if (!w.minimized && point_in(state.x, state.y, w.x + 1, w.y + WINDOW_TITLE_H,
                                     w.w - 2, w.h - WINDOW_TITLE_H)) {
            if ((AppIconId)g_active_app == ICON_BROWSER)
                cos_browser::scroll(state.scroll_delta);
            else
                cos_apps::scroll((AppIconId)g_active_app, state.scroll_delta);
            invalidate_window(g_active_app);
        }
    }
    if (down && !was_down) {
        bool menu_was_open = g_menu_open;
        bool quick_was_open = g_quick_open;
        bool widgets_was_open = g_widgets_open;
        bool menu_search_was_focused = g_menu_search_focused;
        handle_mouse_press(state.x, state.y);
        if (menu_search_was_focused != g_menu_search_focused) invalidate_menu_area();
        invalidate_overlay_transition(menu_was_open, quick_was_open, widgets_was_open);
    }
    if (!down && was_down) {
        if (g_drag_app >= 0 && g_drag_moved) {
            const cos_window_placement_t target = cos_window_drag_snap_target(
                state.x, state.y, g_screen_w, 16, 12);
            if (target != COS_WINDOW_PLACE_NORMAL)
                apply_window_placement(g_drag_app, target);
        }
        g_drag_app = -1;
        g_drag_moved = false;
    }
    g_previous_buttons = state.buttons;
}

static bool menu_key(const key_event_t& ev) {
    if (!ev.pressed) return false;
    if (ev.key == KEY_UP || ev.key == KEY_DOWN) {
        int count = filtered_app_count();
        if (!count) return false;
        const int direction = ev.key == KEY_UP ? -1 : 1;
        const int next = (int)cos_ran_ui_menu_selection_step(
            g_menu_selection, direction, count);
        if (next == g_menu_selection) return false;
        g_menu_selection = next;
        return true;
    }
    if (ev.key == KEY_DELETE || ev.ascii == '\b') {
        size_t n = strlen(g_menu_search);
        if (n) {
            g_menu_search[n - 1] = '\0';
            g_menu_selection = 0;
            return true;
        }
        return false;
    }
    if (ev.ascii == '\n' || ev.ascii == '\r') {
        int idx = filtered_app_at(g_menu_selection);
        if (idx >= 0) open_window(app_at(idx));
        return false;
    }
    if (ev.ascii == 27) {
        if (g_menu_search[0]) {
            g_menu_search[0] = '\0';
            g_menu_search_focused = false;
            g_menu_selection = 0;
            return true;
        }
        g_menu_open = false;
        g_menu_search_focused = false;
        return false;
    }
    if ((unsigned char)ev.ascii >= 32 && (unsigned char)ev.ascii < 127) {
        g_menu_search_focused = true;
        size_t n = strlen(g_menu_search);
        if (n + 1 < sizeof(g_menu_search)) {
            g_menu_search[n] = ev.ascii;
            g_menu_search[n + 1] = '\0';
            g_menu_selection = 0;
            return true;
        }
    }
    return false;
}

static void handle_key(const key_event_t& ev) {
    bool menu_was_open = g_menu_open;
    bool quick_was_open = g_quick_open;
    bool widgets_was_open = g_widgets_open;

    if (ev.pressed && ev.super && (ev.ascii == 'd' || ev.ascii == 'D')) {
        g_super_shortcut_used = true;
        toggle_show_desktop();
    } else if (ev.pressed && ev.super && (ev.ascii == 'e' || ev.ascii == 'E')) {
        g_super_shortcut_used = true;
        open_window(ICON_FILES);
        g_menu_open = false;
        g_quick_open = false;
        g_widgets_open = false;
    } else if (ev.pressed && ev.super && (ev.ascii == 'i' || ev.ascii == 'I')) {
        g_super_shortcut_used = true;
        open_window(ICON_SETTINGS);
        g_menu_open = false;
        g_quick_open = false;
        g_widgets_open = false;
    } else if (ev.pressed && ev.super && (unsigned char)ev.ascii == 27) {
        g_super_shortcut_used = true;
        g_menu_open = false;
        g_quick_open = false;
        g_widgets_open = false;
    } else if (ev.pressed && ev.super && (ev.ascii == 'q' || ev.ascii == 'Q')) {
        g_super_shortcut_used = true;
        close_window(g_active_app);
    } else if (ev.pressed && ev.super && ev.ascii >= '1' && ev.ascii <= '9') {
        g_super_shortcut_used = true;
        const int slot = ev.ascii - '1';
        if (slot < taskbar_pin_count()) toggle_window(taskbar_app_at(slot));
    } else if (ev.key == KEY_SUPER) {
        if (ev.pressed) {
            g_super_shortcut_used = false;
        } else if (!g_super_shortcut_used) {
            g_menu_open = !g_menu_open;
            g_quick_open = false;
            g_widgets_open = false;
            g_menu_search_focused = false;
        }
    } else if (ev.pressed && ev.super &&
               (ev.key == KEY_LEFT || ev.key == KEY_RIGHT ||
                ev.key == KEY_UP || ev.key == KEY_DOWN)) {
        g_super_shortcut_used = true;
        if (g_active_app >= 0 && g_windows[g_active_app].open) {
            if (ev.key == KEY_LEFT) {
                apply_window_placement(g_active_app, COS_WINDOW_PLACE_LEFT);
            } else if (ev.key == KEY_RIGHT) {
                apply_window_placement(g_active_app, COS_WINDOW_PLACE_RIGHT);
            } else if (ev.key == KEY_UP) {
                if (g_windows[g_active_app].placement == COS_WINDOW_PLACE_MAXIMIZED)
                    toggle_maximize(g_active_app);
                else
                    apply_window_placement(g_active_app, COS_WINDOW_PLACE_MAXIMIZED);
            } else if (g_windows[g_active_app].placement != COS_WINDOW_PLACE_NORMAL) {
                restore_window_geometry(g_active_app);
                invalidate_window(g_active_app);
            } else {
                minimize_window(g_active_app);
            }
        }
        g_menu_open = false;
        g_quick_open = false;
        g_widgets_open = false;
        g_menu_search_focused = false;
    } else if (ev.pressed && ev.ctrl && ev.alt &&
               (ev.ascii == 't' || ev.ascii == 'T')) {
        open_window(ICON_TERMINAL);
    } else if (g_menu_open) {
        if (menu_key(ev)) invalidate_menu_area();
    } else if ((g_quick_open || g_widgets_open) && ev.pressed && ev.ascii == 27) {
        g_quick_open = false;
        g_widgets_open = false;
    } else if (ev.pressed && ev.alt && ev.key == KEY_F4) {
        close_window(g_active_app);
    } else if (ev.pressed && g_active_app >= 0) {
        int target = g_active_app;
        if ((AppIconId)target == ICON_BROWSER) cos_browser::key_event(ev);
        else cos_apps::key_event((AppIconId)target, ev);
        invalidate_window(target);
    }

    invalidate_overlay_transition(menu_was_open, quick_was_open, widgets_was_open);
}

} // namespace

void open_or_focus_app(AppIconId app_id) {
    open_window(app_id);
}

int task_snapshot(DesktopTaskInfo* output, int capacity) {
    if (capacity < 0) capacity = 0;
    int total = 0;
    for (int z = g_zcount - 1; z >= 0; --z) {
        int idx = g_zorder[z];
        if (idx < 0 || idx >= APP_COUNT || !g_windows[idx].open) continue;
        if (output && total < capacity) {
            output[total].app = (AppIconId)idx;
            output[total].minimized = g_windows[idx].minimized;
            output[total].active = g_active_app == idx;
        }
        ++total;
    }
    return total;
}

void focus_task(AppIconId app_id) {
    int idx = app_index(app_id);
    if (idx < 0 || !g_windows[idx].open) return;
    bring_to_front(idx);
    invalidate_window(idx);
    invalidate_taskbar_app_slots();
}

bool end_task(AppIconId app_id) {
    int idx = app_index(app_id);
    if (idx < 0 || !g_windows[idx].open) return false;
    close_window(idx);
    return true;
}

void refresh_theme() {
    refresh_theme_internal();
}

void save_language_preference() {
    save_locale_config();
    save_theme_preferences();
    invalidate();
}

void init(int scr_w, int scr_h) {
    serial_log("GUI", "desktop-init-start");
    g_screen_w = scr_w > 0 ? scr_w : 1280;
    g_screen_h = scr_h > 0 ? scr_h : 720;
    const vbe_mode_t* mode = vbe_get_mode();
    if (!mode || !mode->fb_ptr) {
        serial_log("GUI", "desktop-init-renderer-failed");
        return;
    }
    InitWindow(g_screen_w, g_screen_h, "C_OS Desktop");
    if (!IsWindowReady()) {
        serial_log("GUI", "desktop-init-renderer-failed");
        return;
    }
    SetTargetFPS(60);
    load_theme_preferences();
    memset(g_windows, 0, sizeof(g_windows));
    g_zcount = 0;
    g_active_app = -1;
    g_previous_buttons = 0;
    g_drag_app = -1;
    g_drag_moved = false;
    g_last_title_click_app = -1;
    g_last_title_click_tick = 0;
    g_super_shortcut_used = false;
    g_show_desktop_active = false;
    g_show_desktop_active_app = -1;
    memset(g_show_desktop_minimized, 0, sizeof(g_show_desktop_minimized));
    g_menu_open = false;
    g_quick_open = false;
    g_widgets_open = false;
    g_clock_widget_enabled = false;
    g_system_widget_enabled = false;
    g_menu_search_focused = false;
    g_menu_all_apps = false;
    g_menu_selection = 0;
    g_menu_search[0] = '\0';
    g_last_clock_second = 0xFFFFFFFFU;
    g_last_system_status_second = 0xFFFFFFFFU;
    g_system_status_valid = false;
    memset(&g_system_status, 0, sizeof(g_system_status));
    g_last_sysmon_second = 0xFFFFFFFFU;
    g_last_settings_second = 0xFFFFFFFFU;
    (void)update_clock();
    g_initialized = true;
    cos_apps::init();
    cos_browser::init();
    (void)refresh_system_status();
    invalidate();
    serial_log("GUI", "desktop-init-done");
}

void run_loop() {
    if (!g_initialized) {
        serial_log("GUI", "desktop-loop-not-started");
        return;
    }
    serial_log("GUI", "desktop-loop-enter");
    bool first_frame = true;
    bool network_init_pending = true;
    uint32_t last_background_poll_tick = pit_get_ticks();
    for (;;) {
        /* Legacy NIC and ATA PIO polling is synchronous. Cap it at 100 Hz; with the
         * normal 60 FPS frame cap this runs once per frame, not on each PIT wake. */
        const uint32_t now = pit_get_ticks();
        if ((uint32_t)(now - last_background_poll_tick) >= 10U) {
            last_background_poll_tick = now;
            network_poll();
            storage_poll();
            const bool browser_changed = cos_browser::tick();
            cos_apps::tick();
            if (browser_changed) {
                invalidate_window(ICON_BROWSER);
                invalidate_pointer_at(g_mouse_x, g_mouse_y);
            }
        }
        uint32_t second = pit_get_seconds();
        if (second != g_last_clock_second && update_clock())
            invalidate_clock();
        const uint8_t system_changes = refresh_system_status();
        if (system_changes != SYSTEM_STATUS_UNCHANGED)
            invalidate_system_status(system_changes);

        bool monitor_changed = g_active_app == ICON_SYSMON && second != g_last_sysmon_second;
        if (monitor_changed) {
            g_last_sysmon_second = second;
            invalidate_window(ICON_SYSMON);
        }
        bool settings_changed = g_active_app == ICON_SETTINGS &&
                                second != g_last_settings_second;
        if (settings_changed) {
            g_last_settings_second = second;
            invalidate_window(ICON_SETTINGS);
        }
        (void)animate_wait_pointer();
        handle_mouse();
        key_event_t ev;
        while (keyboard_poll(&ev)) {
            cos_raylib_post_key_event(ev.key, (unsigned char)ev.ascii,
                                      ev.pressed, ev.super);
            handle_key(ev);
        }
        cos_raylib_sync_modifiers(keyboard_is_shift(), keyboard_is_ctrl(),
                                  keyboard_is_alt());
        BeginDrawing();
        cos_raylib_ui::paint_dirty(draw_scene, nullptr);
        EndDrawing();
        report_desktop_redraws();
        if (first_frame) {
            serial_log("GUI", "desktop-first-frame");
#ifdef VECTRAS_BOOT_TEST
            vectras_boot_test_report("desktop-first-frame");
#endif
            first_frame = false;
        }
        if (network_init_pending) {
            /* Paint the desktop before optional adapter probing/DHCP setup. */
            (void)network_init();
            serial_log("BOOT", "network-init-done");
            vectras_boot_test_report("network-init-done");
            network_init_pending = false;
        }
        __asm__ volatile("hlt");
    }
}

} // namespace cos_desktop
