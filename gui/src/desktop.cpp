#include "desktop.hpp"
#include "cos_gfx.hpp"
#include "native_apps.hpp"
#include "native_browser.hpp"
#include "network.h"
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

SystemTheme g_theme = {
    false, /* light appearance */
    ACCENT_INDIGO,
    0,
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
static constexpr int PANEL_H = 48;
static constexpr int WINDOW_TITLE_H = 38;
static constexpr int MENU_W = 430;
static constexpr int MENU_H = 470;
static constexpr int MAX_ZORDER = APP_COUNT;

struct WindowState {
    int x, y, w, h;
    int saved_x, saved_y, saved_w, saved_h;
    bool open;
    bool minimized;
    bool maximized;
};

static WindowState g_windows[APP_COUNT];
static int g_zorder[MAX_ZORDER];
static int g_zcount;
static int g_active_app = -1;
static int g_screen_w = 1280;
static int g_screen_h = 720;
static int g_mouse_x = -1;
static int g_mouse_y = -1;
static uint8_t g_previous_buttons;
static int g_drag_app = -1;
static int g_drag_dx;
static int g_drag_dy;
static bool g_menu_open;
static bool g_quick_open;
static bool g_menu_search_focused;
static int g_menu_selection;
static char g_menu_search[64];
static uint32_t g_last_clock_second = 0xFFFFFFFFU;
static uint32_t g_last_sysmon_second = 0xFFFFFFFFU;
static uint32_t g_desktop_redraw_count;
static uint32_t g_last_reported_redraw_count;
static uint32_t g_last_redraw_report_second = 0xFFFFFFFFU;
static char g_clock[32] = "00:00";
static char g_date[48] = "";
static bool g_initialized;

static void invalidate_window(int index);
static void invalidate_window_chrome(int index);
static void invalidate_window_at(int x, int y, int w, int h);
static void invalidate_taskbar(void);
static void invalidate_start_button(void);
static void invalidate_quick_indicator(void);
static void invalidate_speaker_indicator(void);
static void invalidate_menu_area(void);
static void invalidate_quick_panel_area(void);
static void invalidate_overlay_transition(bool menu_was_open, bool quick_was_open);

static int min_i(int a, int b) { return a < b ? a : b; }

static const AppIconId g_app_order[APP_COUNT] = {
    ICON_MATERIAL_YOU, ICON_BROWSER, ICON_FILES, ICON_MUSIC, ICON_EDITOR,
    ICON_APPCENTER, ICON_SETTINGS, ICON_TERMINAL, ICON_SYSMON
};

static const char* tr(const char* ru, const char* en) {
    return g_theme.russian_ui ? ru : en;
}

static uint32_t rgb(uint32_t c) { return c & 0x00FFFFFFU; }
static uint32_t panel_bg() { return g_theme.dark_mode ? 0x171B23U : 0xE9EDF3U; }
static uint32_t text_primary() { return rgb(g_theme.md_on_surface()); }
static uint32_t text_secondary() { return rgb(g_theme.md_on_surface_variant()); }
static uint32_t accent() { return rgb(g_theme.md_primary()); }

static bool point_in(int x, int y, int rx, int ry, int rw, int rh) {
    return x >= rx && y >= ry && x < rx + rw && y < ry + rh;
}

static const char* app_title(AppIconId id) {
    switch (id) {
        case ICON_MATERIAL_YOU: return tr("Материальный стиль", "Material You");
        case ICON_BROWSER: return tr("Браузер", "Browser");
        case ICON_FILES: return tr("Файлы", "Files");
        case ICON_MUSIC: return tr("Музыкальный синтезатор", "Music Synth");
        case ICON_EDITOR: return tr("Текстовый редактор", "Text Editor");
        case ICON_APPCENTER: return tr("Каталог приложений", "App Center");
        case ICON_SETTINGS: return tr("Настройки", "Settings");
        case ICON_TERMINAL: return tr("Терминал", "Terminal");
        case ICON_SYSMON: return tr("Монитор системы", "System Monitor");
        default: return "Application";
    }
}

static AppIconId app_at(int index) {
    if (index < 0 || index >= APP_COUNT) return ICON_MATERIAL_YOU;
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
    if (parse_config_integer(node, "WALLPAPER", 0, 3, &value)) g_theme.wallpaper_idx = value;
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

static void update_clock() {
    uint32_t second = pit_get_seconds();
    if (second == g_last_clock_second) return;
    g_last_clock_second = second;
    rtc_time_t now;
    rtc_read(&now);
    snprintf(g_clock, sizeof(g_clock), "%02u:%02u", now.hour, now.minute);
    snprintf(g_date, sizeof(g_date), "%04u-%02u-%02u", now.year, now.month, now.day);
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
        invalidate_taskbar();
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
    invalidate_taskbar();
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
    WindowState& w = g_windows[idx];
    if (!w.open) {
        int default_w = g_screen_w > 960 ? 900 : g_screen_w - 64;
        int default_h = g_screen_h > 680 ? 570 : g_screen_h - PANEL_H - 56;
        if (default_w < 360) default_w = g_screen_w - 24;
        if (default_h < 240) default_h = g_screen_h - PANEL_H - 24;
        int stagger = (idx % 4) * 24;
        w.w = default_w;
        w.h = default_h;
        w.x = (g_screen_w - w.w) / 2 + stagger - 36;
        w.y = (g_screen_h - PANEL_H - w.h) / 2 + stagger - 12;
        if (w.x < 4) w.x = 4;
        if (w.y < 4) w.y = 4;
        w.saved_x = w.x; w.saved_y = w.y; w.saved_w = w.w; w.saved_h = w.h;
        w.open = true;
        w.minimized = false;
        w.maximized = false;
        if (app == ICON_BROWSER) cos_browser::activate();
    }
    bring_to_front(idx);
    g_menu_open = false;
    g_quick_open = false;
    g_menu_search_focused = false;
    invalidate_window(idx);
    invalidate_taskbar();
    invalidate_overlay_transition(menu_was_open, quick_was_open);
}

static void toggle_window(AppIconId app) {
    int idx = app_index(app);
    if (idx < 0) return;
    WindowState& w = g_windows[idx];
    if (!w.open) { open_window(app); return; }
    if (w.minimized || g_active_app != idx) {
        bring_to_front(idx);
        invalidate_window(idx);
        invalidate_taskbar();
    } else {
        minimize_window(idx);
    }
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
    invalidate_taskbar();
}

static void toggle_maximize(int idx) {
    if (idx < 0 || idx >= APP_COUNT) return;
    WindowState& w = g_windows[idx];
    const WindowState old = w;
    if (!w.maximized) {
        w.saved_x = w.x; w.saved_y = w.y; w.saved_w = w.w; w.saved_h = w.h;
        w.x = 8; w.y = 8; w.w = g_screen_w - 16; w.h = g_screen_h - PANEL_H - 16;
        w.maximized = true;
    } else {
        w.x = w.saved_x; w.y = w.saved_y; w.w = w.saved_w; w.h = w.saved_h;
        w.maximized = false;
    }
    invalidate_window_at(old.x, old.y, old.w, old.h);
    invalidate_window(idx);
}

static void draw_wallpaper() {
    const bool dark = g_theme.dark_mode;
    const int h = g_screen_h - PANEL_H;
    uint32_t top = dark ? 0x071426U : 0x456FA9U;
    uint32_t bottom = dark ? 0x142C49U : 0x9CC7E2U;
    for (int y = 0; y < h; y += 4) {
        uint32_t t = (uint32_t)y * 255U / (uint32_t)(h ? h : 1);
        uint32_t r1 = (top >> 16) & 255U, g1 = (top >> 8) & 255U, b1 = top & 255U;
        uint32_t r2 = (bottom >> 16) & 255U, g2 = (bottom >> 8) & 255U, b2 = bottom & 255U;
        uint32_t r = (r1 * (255U - t) + r2 * t) / 255U;
        uint32_t g = (g1 * (255U - t) + g2 * t) / 255U;
        uint32_t b = (b1 * (255U - t) + b2 * t) / 255U;
        uint32_t color = (r << 16) | (g << 8) | b;
        cos_gfx::fill_rect({0, y, g_screen_w, min_i(4, h - y)}, color);
    }
    int cx = g_screen_w * 3 / 4;
    int cy = h * 2 / 5;
    cos_gfx::draw_circle(cx, cy, g_screen_h * 2 / 3, dark ? 0x255084U : 0x6BA7D3U, 22);
    cos_gfx::draw_circle(cx - 80, cy - 60, g_screen_h / 2, dark ? 0x3275A7U : 0xA7D9E9U, 22);
    cos_gfx::draw_circle(cx + 120, cy + 100, g_screen_h / 3, dark ? 0x4B6FB2U : 0xE8D4D2U, 17);

    if (!g_theme.show_desktop_icons) return;
    struct DesktopIcon { const char* label; AppIconId app; cos_gfx::IconId icon; };
    const DesktopIcon icons[4] = {
        {tr("Домашняя папка", "Home"), ICON_FILES, cos_gfx::ICON_FILES},
        {tr("Браузер", "Browser"), ICON_BROWSER, cos_gfx::ICON_BROWSER},
        {tr("Добро пожаловать", "Welcome"), ICON_EDITOR, cos_gfx::ICON_EDITOR},
        {tr("Каталог приложений", "App Center"), ICON_APPCENTER, cos_gfx::ICON_STORE}
    };
    for (int i = 0; i < 4; ++i) {
        int ix = 28, iy = 28 + i * 92;
        cos_gfx::draw_icon(icons[i].icon, ix + 14, iy, 42);
        int tw = cos_gfx::text_width(icons[i].label, 11);
        cos_gfx::draw_text(ix + 35 - tw / 2, iy + 48, icons[i].label, 11, 0xFFFFFFU);
    }
}

static void draw_window(int idx) {
    if (idx < 0 || idx >= APP_COUNT) return;
    WindowState& w = g_windows[idx];
    if (!w.open || w.minimized) return;
    const bool active = idx == g_active_app;
    uint32_t frame = rgb(g_theme.md_surface());
    uint32_t title_bg = rgb(g_theme.md_surface_container());
    uint32_t title_fg = text_primary();
    cos_gfx::fill_round_rect({w.x + 4, w.y + 6, w.w, w.h}, 13, 0x18000000U, 90);
    cos_gfx::fill_round_rect({w.x, w.y, w.w, w.h}, 13, frame);
    cos_gfx::stroke_round_rect({w.x, w.y, w.w, w.h}, 13,
                               active ? accent() : rgb(g_theme.md_outline_variant()), active ? 2 : 1);
    cos_gfx::fill_round_rect({w.x + 1, w.y + 1, w.w - 2, WINDOW_TITLE_H}, 12, title_bg);
    cos_gfx::fill_rect({w.x + 1, w.y + WINDOW_TITLE_H - 8, w.w - 2, 8}, title_bg);
    cos_gfx::draw_icon((cos_gfx::IconId)(idx + 1), w.x + 14, w.y + 7, 24);
    cos_gfx::draw_text(w.x + 48, w.y + 12, app_title((AppIconId)idx), 14,
                       title_fg, cos_gfx::FONT_MEDIUM);

    const int control_w = 42;
    int x_close = w.x + w.w - control_w - 4;
    int x_max = x_close - control_w;
    int x_min = x_max - control_w;
    cos_gfx::fill_round_rect({x_min, w.y + 3, control_w, WINDOW_TITLE_H - 5}, 6, title_bg);
    cos_gfx::fill_round_rect({x_max, w.y + 3, control_w, WINDOW_TITLE_H - 5}, 6, title_bg);
    cos_gfx::fill_round_rect({x_close, w.y + 3, control_w, WINDOW_TITLE_H - 5}, 6, title_bg);
    cos_gfx::draw_line(x_min + 15, w.y + 19, x_min + 27, w.y + 19, title_fg, 1);
    if (w.maximized) {
        cos_gfx::stroke_round_rect({x_max + 15, w.y + 12, 12, 12}, 2, title_fg, 1);
        cos_gfx::draw_line(x_max + 15, w.y + 15, x_max + 27, w.y + 15, title_fg, 1);
    } else {
        cos_gfx::stroke_round_rect({x_max + 15, w.y + 11, 12, 12}, 1, title_fg, 1);
    }
    cos_gfx::draw_line(x_close + 16, w.y + 11, x_close + 26, w.y + 21,
                       active ? 0xD64D57U : title_fg, 1);
    cos_gfx::draw_line(x_close + 26, w.y + 11, x_close + 16, w.y + 21,
                       active ? 0xD64D57U : title_fg, 1);

    int cx = w.x + 1;
    int cy = w.y + WINDOW_TITLE_H;
    int cw = w.w - 2;
    int ch = w.h - WINDOW_TITLE_H - 1;
    cos_gfx::fill_rect({cx, cy, cw, ch}, frame);
    if ((AppIconId)idx == ICON_BROWSER)
        cos_browser::draw(cx, cy, cw, ch);
    else
        cos_apps::draw((AppIconId)idx, cx, cy, cw, ch);
}

static bool app_matches(AppIconId id, const char* query) {
    if (!query || !query[0]) return true;
    const char* name = app_title(id);
    size_t query_len = strlen(query);
    if (query_len == 0) return true;
    for (const char* p = name; *p; ++p) {
        size_t i = 0;
        while (i < query_len && p[i] &&
               ((p[i] >= 'A' && p[i] <= 'Z' ? p[i] + ('a' - 'A') : p[i]) ==
                (query[i] >= 'A' && query[i] <= 'Z' ? query[i] + ('a' - 'A') : query[i]))) ++i;
        if (i == query_len) return true;
    }
    return false;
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

static void draw_menu() {
    int x = 16;
    int y = g_screen_h - PANEL_H - MENU_H - 12;
    int w = min_i(MENU_W, g_screen_w - 32);
    int h = min_i(MENU_H, g_screen_h - PANEL_H - 28);
    if (y < 8) y = 8;
    cos_gfx::fill_round_rect({x + 4, y + 6, w, h}, 20, 0x24000000U, 160);
    cos_gfx::fill_round_rect({x, y, w, h}, rgb(g_theme.md_surface()), 248);
    cos_gfx::stroke_round_rect({x, y, w, h}, 20, rgb(g_theme.md_outline_variant()), 1, 220);
    cos_gfx::draw_text(x + 22, y + 20, tr("Добро пожаловать", "Welcome"), 20,
                       text_primary(), cos_gfx::FONT_MEDIUM);
    cos_gfx::draw_text(x + 22, y + 48, tr("Приложения и поиск", "Apps and search"), 12,
                       text_secondary());
    int sx = x + 18, sy = y + 76, sw = w - 36;
    cos_gfx::fill_round_rect({sx, sy, sw, 40}, 12,
                              g_menu_search_focused ? rgb(g_theme.md_primary_container()) : rgb(g_theme.md_surface_container_high()));
    const char* placeholder = tr("Поиск приложений…", "Search apps…");
    cos_gfx::draw_text(sx + 14, sy + 12, g_menu_search[0] ? g_menu_search : placeholder,
                       13, g_menu_search[0] ? text_primary() : text_secondary());

    static const int cols = 3;
    int cell_w = (w - 44) / cols;
    int cell_h = 86;
    int grid_y = sy + 54;
    int drawn = 0;
    for (int i = 0; i < APP_COUNT; ++i) {
        AppIconId id = app_at(i);
        if (!app_matches(id, g_menu_search)) continue;
        int col = drawn % cols, row = drawn / cols;
        int xx = x + 18 + col * cell_w;
        int yy = grid_y + row * cell_h;
        bool selected = drawn == g_menu_selection;
        cos_gfx::fill_round_rect({xx, yy, cell_w - 8, cell_h - 8}, 14,
                                  selected ? rgb(g_theme.md_secondary_container()) : rgb(g_theme.md_surface_container()));
        cos_gfx::draw_icon((cos_gfx::IconId)((int)id + 1), xx + (cell_w - 8 - 38) / 2, yy + 7, 38);
        const char* title = app_title(id);
        int text_w = cos_gfx::text_width(title, 11);
        if (text_w > cell_w - 12) text_w = cell_w - 12;
        cos_gfx::draw_text(xx + ((cell_w - 8) - text_w) / 2, yy + 53, title, 11,
                           selected ? rgb(g_theme.md_on_secondary_container()) : text_primary());
        ++drawn;
    }
    if (drawn == 0) {
        cos_gfx::draw_text(x + 24, grid_y + 22, tr("Приложения не найдены", "No apps found"), 13,
                           text_secondary());
    }

    int footer_y = y + h - 46;
    cos_gfx::draw_line(x + 16, footer_y, x + w - 16, footer_y, rgb(g_theme.md_outline_variant()), 1);
    cos_gfx::draw_icon(cos_gfx::ICON_START, x + 22, footer_y + 10, 26);
    cos_gfx::draw_text(x + 58, footer_y + 16, "C_OS", 13, text_primary(), cos_gfx::FONT_MEDIUM);
    cos_gfx::draw_text(x + w - 112, footer_y + 16, tr("Питание", "Power"), 12,
                       text_secondary());
}

static void draw_panel_button(int x, int y, int w, int h, const char* label, bool active) {
    uint32_t bg = active ? rgb(g_theme.md_primary_container()) : rgb(g_theme.md_surface_container_high());
    uint32_t fg = active ? rgb(g_theme.md_on_primary_container()) : text_primary();
    cos_gfx::fill_round_rect({x, y, w, h}, 11, bg);
    cos_gfx::stroke_round_rect({x, y, w, h}, 11, rgb(g_theme.md_outline_variant()), 1);
    int tw = cos_gfx::text_width(label, 12);
    int th = cos_gfx::font_line_height(12);
    cos_gfx::draw_text(x + (w - tw) / 2, y + (h - th) / 2, label, 12, fg,
                       cos_gfx::FONT_MEDIUM);
}

static void draw_quick_panel() {
    int w = min_i(330, g_screen_w - 24);
    int h = 290;
    int x = g_screen_w - w - 12;
    int y = g_screen_h - PANEL_H - h - 10;
    if (y < 8) y = 8;
    cos_gfx::fill_round_rect({x + 4, y + 5, w, h}, 18, 0x26000000U, 170);
    cos_gfx::fill_round_rect({x, y, w, h}, rgb(g_theme.md_surface()), 248);
    cos_gfx::stroke_round_rect({x, y, w, h}, 18, rgb(g_theme.md_outline_variant()), 1, 220);
    cos_gfx::draw_text(x + 20, y + 18, tr("Быстрые настройки", "Quick settings"), 18,
                       text_primary(), cos_gfx::FONT_MEDIUM);
    char ip[32];
    bool ip_ok = network_get_ipv4(ip, sizeof(ip));
    cos_gfx::fill_round_rect({x + 16, y + 52, w - 32, 54}, 14,
                              ip_ok ? rgb(g_theme.md_primary_container()) : rgb(g_theme.md_surface_container()));
    cos_gfx::draw_text(x + 30, y + 63, ip_ok ? tr("Сеть подключена", "Network connected") : network_status_text(),
                       13, ip_ok ? rgb(g_theme.md_on_primary_container()) : text_primary(), cos_gfx::FONT_MEDIUM);
    cos_gfx::draw_text(x + 30, y + 83, ip_ok ? ip : tr("Проверьте адаптер VM", "Check the VM adapter"),
                       11, text_secondary());

    const char* dark = g_theme.dark_mode ? tr("Тёмная тема: вкл.", "Dark theme: on")
                                         : tr("Тёмная тема: выкл.", "Dark theme: off");
    const char* mute = speaker_is_muted() ? tr("Звук: выкл.", "Sound: muted")
                                          : tr("Звук: вкл.", "Sound: on");
    draw_panel_button(x + 16, y + 120, (w - 40) / 2, 46, dark, g_theme.dark_mode);
    draw_panel_button(x + 24 + (w - 40) / 2, y + 120, (w - 40) / 2, 46, mute, speaker_is_muted());
    draw_panel_button(x + 16, y + 176, (w - 40) / 2, 42,
                      g_theme.russian_ui ? "Русский" : "English", false);
    draw_panel_button(x + 24 + (w - 40) / 2, y + 176, (w - 40) / 2, 42,
                      tr("Настройки", "Settings"), false);
    draw_panel_button(x + 16, y + 230, w - 32, 42, tr("Перезапустить", "Restart"), false);
}

static void draw_panel() {
    int y = g_screen_h - PANEL_H;
    cos_gfx::fill_rect({0, y, g_screen_w, PANEL_H}, panel_bg(), 238);
    cos_gfx::draw_line(0, y, g_screen_w, y, g_theme.dark_mode ? 0x384250U : 0xD4DAE2U, 1);

    const int btn_y = y + 6;
    cos_gfx::fill_round_rect({8, btn_y, 38, 36}, 11,
                              g_menu_open ? rgb(g_theme.md_primary_container()) : rgb(g_theme.md_surface_container_high()));
    cos_gfx::draw_icon(cos_gfx::ICON_START, 15, btn_y + 5, 24);
    cos_gfx::fill_round_rect({52, btn_y, 180, 36}, 11, rgb(g_theme.md_surface_container_high()));
    cos_gfx::draw_text(66, btn_y + 11, tr("Поиск", "Search"), 12, text_secondary());

    int pin_x = 246;
    for (int i = 0; i < 6; ++i) {
        AppIconId id = g_app_order[i];
        bool running = g_windows[(int)id].open;
        int xx = pin_x + i * 44;
        cos_gfx::fill_round_rect({xx, btn_y, 40, 36}, 10,
                                  g_active_app == (int)id ? rgb(g_theme.md_secondary_container()) : panel_bg());
        cos_gfx::draw_icon((cos_gfx::IconId)((int)id + 1), xx + 8, btn_y + 5, 26);
        if (running) cos_gfx::fill_round_rect({xx + 17, y + 43, 7, 3}, 2,
                                               g_active_app == (int)id ? accent() : text_secondary());
    }

    int tray_w = 204;
    int tray_x = g_screen_w - tray_w - 8;
    cos_gfx::draw_text(tray_x, btn_y + 12, g_theme.russian_ui ? "RU" : "EN", 11,
                       text_secondary(), cos_gfx::FONT_MEDIUM);
    cos_gfx::draw_circle(tray_x + 34, btn_y + 18, 4,
                         network_is_ready() ? 0x4DAA78U : 0xA38A52U);
    cos_gfx::draw_text(tray_x + 49, btn_y + 12, speaker_is_muted() ? "M" : "♪", 13,
                       text_secondary());
    cos_gfx::draw_text(tray_x + 82, btn_y + 3, g_clock, 12, text_primary(), cos_gfx::FONT_MEDIUM);
    cos_gfx::draw_text(tray_x + 82, btn_y + 19, g_date, 10, text_secondary());
    cos_gfx::draw_circle(g_screen_w - 18, btn_y + 18, 4,
                         g_quick_open ? accent() : text_secondary());
}

static void draw_scene(void*) {
    cos_gfx::clear(0x071426U);
    draw_wallpaper();
    for (int i = 0; i < g_zcount; ++i) draw_window(g_zorder[i]);
    draw_panel();
    if (g_menu_open) draw_menu();
    if (g_quick_open) draw_quick_panel();
    cos_gfx::draw_pointer(g_mouse_x, g_mouse_y);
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
    cos_gfx::invalidate_all();
}

static void invalidate_clock() {
    /* Clock/date occupy only the right side of the taskbar; avoid repainting the wallpaper. */
    cos_gfx::invalidate({g_screen_w - 140, g_screen_h - PANEL_H, 84, PANEL_H});
}

static void invalidate_pointer_at(int x, int y) {
    cos_gfx::invalidate({x - 2, y - 2, 20, 26});
}

static void invalidate_window_at(int x, int y, int w, int h) {
    cos_gfx::invalidate({x - 8, y - 8, w + 16, h + 16});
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
    cos_gfx::invalidate({window.x - 2, window.y - 2,
                         window.w + 4, WINDOW_TITLE_H + 4});
    cos_gfx::invalidate({window.x - 2, window.y + WINDOW_TITLE_H - 2,
                         4, window.h - WINDOW_TITLE_H + 4});
    cos_gfx::invalidate({window.x + window.w - 2, window.y + WINDOW_TITLE_H - 2,
                         4, window.h - WINDOW_TITLE_H + 4});
    cos_gfx::invalidate({window.x - 2, window.y + window.h - 2,
                         window.w + 4, 4});
}

static void invalidate_taskbar(void) {
    cos_gfx::invalidate({0, g_screen_h - PANEL_H, g_screen_w, PANEL_H});
}

static void invalidate_start_button(void) {
    cos_gfx::invalidate({6, g_screen_h - PANEL_H + 4, 42, 40});
}

static void invalidate_quick_indicator(void) {
    cos_gfx::invalidate({g_screen_w - 26, g_screen_h - PANEL_H + 16, 16, 16});
}

static void invalidate_speaker_indicator(void) {
    int tray_x = g_screen_w - 204 - 8;
    cos_gfx::invalidate({tray_x + 44, g_screen_h - PANEL_H + 8, 30, 32});
}

static void invalidate_menu_area(void) {
    int x = 16;
    int y = g_screen_h - PANEL_H - MENU_H - 12;
    int w = min_i(MENU_W, g_screen_w - 32);
    int h = min_i(MENU_H, g_screen_h - PANEL_H - 28);
    if (y < 8) y = 8;
    cos_gfx::invalidate({x - 4, y - 6, w + 8, h + 12});
}

static void invalidate_quick_panel_area(void) {
    int w = min_i(330, g_screen_w - 24);
    int h = 290;
    int x = g_screen_w - w - 12;
    int y = g_screen_h - PANEL_H - h - 10;
    if (y < 8) y = 8;
    cos_gfx::invalidate({x - 2, y - 2, w + 8, h + 7});
}

static void invalidate_overlay_transition(bool menu_was_open, bool quick_was_open) {
    bool menu_changed = menu_was_open != g_menu_open;
    bool quick_changed = quick_was_open != g_quick_open;
    if (menu_changed) {
        invalidate_menu_area();
        invalidate_start_button();
    }
    if (quick_changed) {
        invalidate_quick_panel_area();
        invalidate_quick_indicator();
    }
}

static void refresh_theme_internal() {
    save_theme_preferences();
    invalidate();
}

static bool handle_menu_click(int x, int y) {
    int mx = 16;
    int my = g_screen_h - PANEL_H - MENU_H - 12;
    int mw = min_i(MENU_W, g_screen_w - 32);
    int mh = min_i(MENU_H, g_screen_h - PANEL_H - 28);
    if (my < 8) my = 8;
    if (!point_in(x, y, mx, my, mw, mh)) {
        g_menu_open = false;
        g_menu_search_focused = false;
        return false;
    }
    int sy = my + 76;
    if (point_in(x, y, mx + 18, sy, mw - 36, 40)) {
        bool focus_changed = !g_menu_search_focused;
        g_menu_search_focused = true;
        g_quick_open = false;
        if (focus_changed) invalidate_menu_area();
        return true;
    }
    int cols = 3;
    int cell_w = (mw - 44) / cols;
    int grid_y = sy + 54;
    int drawn = 0;
    for (int i = 0; i < APP_COUNT; ++i) {
        AppIconId id = app_at(i);
        if (!app_matches(id, g_menu_search)) continue;
        int col = drawn % cols, row = drawn / cols;
        int xx = mx + 18 + col * cell_w;
        int yy = grid_y + row * 86;
        if (point_in(x, y, xx, yy, cell_w - 8, 78)) {
            open_window(id);
            return true;
        }
        ++drawn;
    }
    if (point_in(x, y, mx + mw - 130, my + mh - 46, 116, 46)) {
        system_poweroff();
        return true;
    }
    return true;
}

static bool handle_quick_click(int x, int y) {
    int w = min_i(330, g_screen_w - 24);
    int h = 290;
    int px = g_screen_w - w - 12;
    int py = g_screen_h - PANEL_H - h - 10;
    if (py < 8) py = 8;
    if (!point_in(x, y, px, py, w, h)) {
        g_quick_open = false;
        return false;
    }
    if (point_in(x, y, px + 16, py + 120, (w - 40) / 2, 46)) {
        g_theme.dark_mode = !g_theme.dark_mode;
        refresh_theme_internal();
    } else if (point_in(x, y, px + 24 + (w - 40) / 2, py + 120, (w - 40) / 2, 46)) {
        speaker_set_muted(!speaker_is_muted());
        invalidate_quick_panel_area();
        invalidate_speaker_indicator();
    } else if (point_in(x, y, px + 16, py + 176, (w - 40) / 2, 42)) {
        g_theme.russian_ui = !g_theme.russian_ui;
        save_language_preference();
    } else if (point_in(x, y, px + 24 + (w - 40) / 2, py + 176, (w - 40) / 2, 42)) {
        open_window(ICON_SETTINGS);
    } else if (point_in(x, y, px + 16, py + 230, w - 32, 42)) {
        system_reboot();
    }
    return true;
}

static bool handle_window_click(int x, int y) {
    for (int z = g_zcount - 1; z >= 0; --z) {
        int idx = g_zorder[z];
        WindowState& w = g_windows[idx];
        if (!w.open || w.minimized || !point_in(x, y, w.x, w.y, w.w, w.h)) continue;
        if (g_active_app != idx) bring_to_front(idx);
        int close_x = w.x + w.w - 46;
        int max_x = close_x - 42;
        int min_x = max_x - 42;
        if (y < w.y + WINDOW_TITLE_H) {
            if (point_in(x, y, close_x, w.y + 3, 42, WINDOW_TITLE_H - 5)) {
                close_window(idx);
            } else if (point_in(x, y, max_x, w.y + 3, 42, WINDOW_TITLE_H - 5)) {
                toggle_maximize(idx);
            } else if (point_in(x, y, min_x, w.y + 3, 42, WINDOW_TITLE_H - 5)) {
                minimize_window(idx);
            } else if (!w.maximized) {
                g_drag_app = idx;
                g_drag_dx = x - w.x;
                g_drag_dy = y - w.y;
            }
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
    if (g_menu_open) {
        bool inside = handle_menu_click(x, y);
        if (inside) return;
    }
    if (g_quick_open) {
        bool inside = handle_quick_click(x, y);
        if (inside) return;
    }

    const int panel_y = g_screen_h - PANEL_H;
    if (y >= panel_y) {
        if (x < 48) {
            g_menu_open = !g_menu_open;
            g_quick_open = false;
            g_menu_search_focused = false;
            return;
        }
        if (x >= 52 && x < 232) {
            g_menu_open = true;
            g_quick_open = false;
            g_menu_search_focused = true;
            return;
        }
        int tray_x = g_screen_w - 212;
        if (x >= tray_x) {
            g_quick_open = !g_quick_open;
            g_menu_open = false;
            return;
        }
        int pin_x = 246;
        for (int i = 0; i < 6; ++i) {
            int xx = pin_x + i * 44;
            if (point_in(x, y, xx, panel_y + 6, 40, 36)) {
                toggle_window(g_app_order[i]);
                return;
            }
        }
        return;
    }

    if (handle_window_click(x, y)) return;
    if (g_theme.show_desktop_icons && x >= 20 && x <= 94 && y >= 24 && y < 28 + 4 * 92) {
        int icon = (y - 28) / 92;
        if (icon >= 0 && icon < 4) {
            const AppIconId ids[4] = {ICON_FILES, ICON_BROWSER, ICON_EDITOR, ICON_APPCENTER};
            if (icon == 2) cos_apps::editor_open_file("/home/user/welcome.txt");
            open_window(ids[icon]);
            return;
        }
    }
    g_menu_open = false;
    g_quick_open = false;
}

static void handle_mouse() {
    mouse_state_t state;
    mouse_get_state(&state);
    bool moved = state.x != g_mouse_x || state.y != g_mouse_y;
    if (moved) {
        const int old_mouse_x = g_mouse_x;
        const int old_mouse_y = g_mouse_y;
        g_mouse_x = state.x;
        g_mouse_y = state.y;
        invalidate_pointer_at(old_mouse_x, old_mouse_y);
        invalidate_pointer_at(g_mouse_x, g_mouse_y);
        if (g_drag_app >= 0 && (state.buttons & MOUSE_LEFT)) {
            WindowState& w = g_windows[g_drag_app];
            const int old_x = w.x;
            const int old_y = w.y;
            const int old_w = w.w;
            const int old_h = w.h;
            int nx = state.x - g_drag_dx;
            int ny = state.y - g_drag_dy;
            if (nx < -w.w + 90) nx = -w.w + 90;
            if (nx > g_screen_w - 90) nx = g_screen_w - 90;
            if (ny < 4) ny = 4;
            if (ny > g_screen_h - PANEL_H - 52) ny = g_screen_h - PANEL_H - 52;
            w.x = nx; w.y = ny;
            if (w.x != old_x || w.y != old_y) {
                invalidate_window_at(old_x, old_y, old_w, old_h);
                invalidate_window_at(w.x, w.y, w.w, w.h);
            }
        }
    }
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
    bool down = (state.buttons & MOUSE_LEFT) != 0;
    bool was_down = (g_previous_buttons & MOUSE_LEFT) != 0;
    if (down && !was_down) {
        bool menu_was_open = g_menu_open;
        bool quick_was_open = g_quick_open;
        bool menu_search_was_focused = g_menu_search_focused;
        handle_mouse_press(state.x, state.y);
        if (menu_search_was_focused != g_menu_search_focused) invalidate_menu_area();
        invalidate_overlay_transition(menu_was_open, quick_was_open);
    }
    if (!down && was_down) g_drag_app = -1;
    g_previous_buttons = state.buttons;
}

static bool menu_key(const key_event_t& ev) {
    if (!ev.pressed) return false;
    if (ev.key == KEY_UP) {
        int count = filtered_app_count();
        if (count && g_menu_selection > 0) {
            --g_menu_selection;
            return true;
        }
        return false;
    }
    if (ev.key == KEY_DOWN) {
        int count = filtered_app_count();
        if (count && g_menu_selection + 1 < count) {
            ++g_menu_selection;
            return true;
        }
        return false;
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
        g_menu_open = false;
        g_menu_search_focused = false;
        return false;
    }
    if (g_menu_search_focused && (unsigned char)ev.ascii >= 32 &&
        (unsigned char)ev.ascii < 127) {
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

    if (ev.pressed && ev.ctrl && ev.alt &&
        (ev.ascii == 't' || ev.ascii == 'T')) {
        open_window(ICON_TERMINAL);
    } else if (ev.pressed && ev.key == KEY_SUPER) {
        g_menu_open = !g_menu_open;
        g_quick_open = false;
        g_menu_search_focused = false;
    } else if (g_menu_open) {
        if (menu_key(ev)) invalidate_menu_area();
    } else if (g_quick_open && ev.pressed && ev.ascii == 27) {
        g_quick_open = false;
    } else if (ev.pressed && ev.alt && ev.key == KEY_F4) {
        close_window(g_active_app);
    } else if (ev.pressed && g_active_app >= 0) {
        int target = g_active_app;
        if ((AppIconId)target == ICON_BROWSER) cos_browser::key_event(ev);
        else cos_apps::key_event((AppIconId)target, ev);
        invalidate_window(target);
    }

    invalidate_overlay_transition(menu_was_open, quick_was_open);
}

} // namespace

void open_or_focus_app(AppIconId app_id) {
    open_window(app_id);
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
    if (!cos_gfx::init((void*)vbe_get_mode()->fb_ptr, g_screen_w, g_screen_h,
                       vbe_get_mode()->pitch, vbe_get_mode()->bpp,
                       vbe_get_mode()->is_bgr)) {
        serial_log("GUI", "desktop-init-renderer-failed");
        return;
    }
    load_theme_preferences();
    memset(g_windows, 0, sizeof(g_windows));
    g_zcount = 0;
    g_active_app = -1;
    g_previous_buttons = 0;
    g_drag_app = -1;
    g_menu_open = false;
    g_quick_open = false;
    g_menu_search_focused = false;
    g_menu_selection = 0;
    g_menu_search[0] = '\0';
    g_last_clock_second = 0xFFFFFFFFU;
    g_last_sysmon_second = 0xFFFFFFFFU;
    update_clock();
    g_initialized = true;
    cos_apps::init();
    cos_browser::init();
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
    for (;;) {
        network_poll();
        bool browser_changed = cos_browser::tick();
        cos_apps::tick();
        uint32_t second = pit_get_seconds();
        bool clock_changed = second != g_last_clock_second;
        if (clock_changed) {
            update_clock();
            invalidate_clock();
        }
        bool monitor_changed = g_active_app == ICON_SYSMON && second != g_last_sysmon_second;
        if (monitor_changed) {
            g_last_sysmon_second = second;
            invalidate_window(ICON_SYSMON);
        }
        if (browser_changed) invalidate_window(ICON_BROWSER);
        handle_mouse();
        key_event_t ev;
        while (keyboard_poll(&ev)) handle_key(ev);
        cos_gfx::paint_dirty(draw_scene, nullptr);
        report_desktop_redraws();
        if (first_frame) {
            serial_log("GUI", "desktop-first-frame");
#ifdef VECTRAS_BOOT_TEST
            vectras_boot_test_report("desktop-first-frame");
#endif
            first_frame = false;
        }
        __asm__ volatile("hlt");
    }
}

} // namespace cos_desktop
