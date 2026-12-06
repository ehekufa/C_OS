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
    ACCENT_PRISM,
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
static constexpr int SIDE_RAIL_W = 92;
static constexpr int PANEL_H = 52;
static constexpr int WINDOW_TITLE_H = 48;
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
static void invalidate_sidebar(void);
static void invalidate_start_button(void);
static void invalidate_quick_indicator(void);
static void invalidate_speaker_indicator(void);
static void invalidate_menu_area(void);
static void invalidate_quick_panel_area(void);
static void invalidate_overlay_transition(bool menu_was_open, bool quick_was_open);

static int min_i(int a, int b) { return a < b ? a : b; }

static int taskbar_tray_width() {
    int width = g_screen_w - (SIDE_RAIL_W + 12 + 128 + 12) - 16;
    if (width > 232) width = 232;
    return width > 0 ? width : 0;
}

static int taskbar_tray_x() { return g_screen_w - 16 - taskbar_tray_width(); }

static int taskbar_pin_count() {
    const int start = SIDE_RAIL_W + 148;
    int usable = taskbar_tray_x() - start - 12;
    if (usable <= 0) return 0;
    return min_i(6, usable / 44);
}

static int taskbar_pin_x() {
    const int start = SIDE_RAIL_W + 148;
    int group_w = taskbar_pin_count() * 44;
    int free_w = taskbar_tray_x() - start;
    return free_w > group_w ? start + (free_w - group_w) / 2 : start;
}

static const AppIconId g_app_order[APP_COUNT] = {
    ICON_SHOWCASE, ICON_BROWSER, ICON_FILES, ICON_MUSIC, ICON_EDITOR,
    ICON_APPCENTER, ICON_SETTINGS, ICON_TERMINAL, ICON_SYSMON
};

static const char* tr(const char* ru, const char* en) {
    return g_theme.russian_ui ? ru : en;
}

static uint32_t rgb(uint32_t c) { return c & 0x00FFFFFFU; }
static uint32_t panel_bg() { return g_theme.dark_mode ? 0x211D2AU : 0xFFFFFFFFU; }
static uint32_t text_primary() { return rgb(g_theme.text_color()); }
static uint32_t text_secondary() { return rgb(g_theme.muted_text()); }
static uint32_t accent() { return rgb(g_theme.accent_color()); }

static bool point_in(int x, int y, int rx, int ry, int rw, int rh) {
    return x >= rx && y >= ry && x < rx + rw && y < ry + rh;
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
        case ICON_SYSMON: return tr("Монитор системы", "System Monitor");
        default: return "Application";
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
        invalidate_sidebar();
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
    if (was_active) invalidate_sidebar();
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
        int work_w = g_screen_w - SIDE_RAIL_W;
        int default_w = work_w > 960 ? 900 : work_w - 48;
        int default_h = g_screen_h > 680 ? 520 : g_screen_h - PANEL_H - 56;
        if (default_w < 360) default_w = work_w - 24;
        if (default_h < 240) default_h = g_screen_h - PANEL_H - 24;
        int stagger = (idx % 4) * 24;
        w.w = default_w;
        w.h = default_h;
        w.x = SIDE_RAIL_W + (work_w - w.w) / 2 + stagger - 36;
        w.y = (g_screen_h - PANEL_H - w.h) / 2 + stagger - 12;
        if (w.x < SIDE_RAIL_W + 4) w.x = SIDE_RAIL_W + 4;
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
    if (was_active) invalidate_sidebar();
}

static void toggle_maximize(int idx) {
    if (idx < 0 || idx >= APP_COUNT) return;
    WindowState& w = g_windows[idx];
    const WindowState old = w;
    if (!w.maximized) {
        w.saved_x = w.x; w.saved_y = w.y; w.saved_w = w.w; w.saved_h = w.h;
        w.x = SIDE_RAIL_W + 8; w.y = 8;
        w.w = g_screen_w - SIDE_RAIL_W - 16; w.h = g_screen_h - PANEL_H - 16;
        w.maximized = true;
    } else {
        w.x = w.saved_x; w.y = w.saved_y; w.w = w.saved_w; w.h = w.saved_h;
        w.maximized = false;
    }
    invalidate_window_at(old.x, old.y, old.w, old.h);
    invalidate_window(idx);
}

static uint32_t blend_rgb(uint32_t a, uint32_t b, uint32_t t) {
    uint32_t inv = 255U - t;
    uint32_t r = (((a >> 16) & 255U) * inv + ((b >> 16) & 255U) * t) / 255U;
    uint32_t g = (((a >> 8) & 255U) * inv + ((b >> 8) & 255U) * t) / 255U;
    uint32_t bl = ((a & 255U) * inv + (b & 255U) * t) / 255U;
    return (r << 16) | (g << 8) | bl;
}

static void draw_sidebar() {
    const int rail_content_w = SIDE_RAIL_W - 6;
    const int divider_y = g_screen_h * 2 / 3;
    cos_gfx::fill_rect({0, 0, rail_content_w, g_screen_h}, 0xFFFFFFFFU);
    cos_gfx::fill_rect({rail_content_w, 0, 6, g_screen_h}, 0x000000U);
    cos_gfx::fill_rect({0, divider_y - 3, rail_content_w, 6}, 0x000000U);
    cos_gfx::draw_icon(cos_gfx::ICON_START, (rail_content_w - 42) / 2, 18, 42);

    const char* applications = tr("Приложения", "Applications");
    const int applications_size = 13;
    const int applications_width = cos_gfx::font_line_height(applications_size,
                                                              cos_gfx::FONT_MEDIUM);
    cos_gfx::draw_text_rotated_cw((rail_content_w - applications_width) / 2, 88,
                                  applications, applications_size, 0x111015U,
                                  cos_gfx::FONT_MEDIUM);

    const char* status = g_active_app >= 0
        ? app_title((AppIconId)g_active_app) : tr("Ожидание", "Ready");
    int status_size = g_active_app >= 0 ? 18 : 24;
    int status_w = cos_gfx::text_width(status, status_size, cos_gfx::FONT_MEDIUM);
    int max_status_h = divider_y - 244;
    while (status_w > max_status_h && status_size > 12) {
        --status_size;
        status_w = cos_gfx::text_width(status, status_size, cos_gfx::FONT_MEDIUM);
    }
    int rotated_width = cos_gfx::font_line_height(status_size, cos_gfx::FONT_MEDIUM);
    cos_gfx::draw_text_rotated_cw((rail_content_w - rotated_width) / 2, 218, status,
                                  status_size, 0x111015U, cos_gfx::FONT_MEDIUM);

    int clock_w = cos_gfx::text_width(g_clock, 16, cos_gfx::FONT_MEDIUM);
    cos_gfx::draw_text((rail_content_w - clock_w) / 2, divider_y + 30, g_clock, 16,
                       0x111015U, cos_gfx::FONT_MEDIUM);
    int date_w = cos_gfx::text_width(g_date, 9);
    cos_gfx::draw_text((rail_content_w - date_w) / 2, divider_y + 56, g_date, 9,
                       0x39333FU);
    cos_gfx::draw_line(16, divider_y + 86, rail_content_w - 16, divider_y + 86,
                       0x39333FU, 1);
    cos_gfx::draw_circle(rail_content_w / 2, divider_y + 108, 4,
                         network_is_ready() ? 0x21C84BU : 0xF15D59U);
    const char* network = network_is_ready() ? tr("СЕТЬ", "ONLINE") : tr("ОФЛАЙН", "OFFLINE");
    int network_w = cos_gfx::text_width(network, 9, cos_gfx::FONT_MEDIUM);
    cos_gfx::draw_text((rail_content_w - network_w) / 2, divider_y + 124, network, 9,
                       0x39333FU, cos_gfx::FONT_MEDIUM);
}

static void draw_wallpaper() {
    struct GradientPalette { uint32_t top, middle, bottom; };
    static const GradientPalette light_palettes[4] = {
        {0xEF86DEU, 0xAA83E9U, 0x2D8DF3U}, /* C_OS Prism */
        {0xF28CCFU, 0xA46DDFU, 0x466FEFU}, /* Pink Orbit */
        {0xD77CE3U, 0x8874EBU, 0x3B78ECU}, /* Violet Lift */
        {0xF0A0D0U, 0xA978E5U, 0x3269E4U}  /* Blue Hour */
    };
    static const GradientPalette dark_palettes[4] = {
        {0x59265EU, 0x403272U, 0x1D477FU}, /* C_OS Prism */
        {0x622950U, 0x543774U, 0x284575}, /* Pink Orbit */
        {0x4D285DU, 0x393676, 0x214778}, /* Violet Lift */
        {0x5A314F, 0x493779, 0x264273}  /* Blue Hour */
    };
    int palette_index = g_theme.wallpaper_idx;
    if (palette_index < 0 || palette_index >= 4) palette_index = 0;
    const GradientPalette& palette = g_theme.dark_mode
        ? dark_palettes[palette_index] : light_palettes[palette_index];
    const int h = g_screen_h - PANEL_H;
    const int half = h / 2;
    for (int y = 0; y < h; y += 4) {
        uint32_t color;
        if (y < half) {
            uint32_t t = (uint32_t)y * 255U / (uint32_t)(half ? half : 1);
            color = blend_rgb(palette.top, palette.middle, t);
        } else {
            uint32_t t = (uint32_t)(y - half) * 255U / (uint32_t)(h > half ? h - half : 1);
            color = blend_rgb(palette.middle, palette.bottom, t);
        }
        cos_gfx::fill_rect({SIDE_RAIL_W, y, g_screen_w - SIDE_RAIL_W,
                            min_i(4, h - y)}, color);
    }

    draw_sidebar();
    if (!g_theme.show_desktop_icons) return;
    struct DesktopIcon { const char* label; cos_gfx::IconId icon; };
    const DesktopIcon icons[4] = {
        {tr("Файлы", "Files"), cos_gfx::ICON_FILES},
        {tr("Браузер", "Browser"), cos_gfx::ICON_BROWSER},
        {tr("Заметки", "Welcome"), cos_gfx::ICON_EDITOR},
        {tr("Приложения", "Apps"), cos_gfx::ICON_STORE}
    };
    for (int i = 0; i < 4; ++i) {
        const int ix = SIDE_RAIL_W + 16;
        int iy = 28 + i * 92;
        cos_gfx::draw_icon(icons[i].icon, ix + 18, iy, 42);
        int tw = cos_gfx::text_width(icons[i].label, 10);
        int label_x = ix + 39 - tw / 2;
        cos_gfx::fill_rect({label_x - 3, iy + 46, tw + 6, 18}, 0xFFFFFFFFU, 224);
        cos_gfx::draw_text(label_x, iy + 49, icons[i].label, 10, 0x111015U);
    }
}

static void draw_window(int idx) {
    if (idx < 0 || idx >= APP_COUNT) return;
    WindowState& w = g_windows[idx];
    if (!w.open || w.minimized) return;
    const bool active = idx == g_active_app;
    uint32_t frame = rgb(g_theme.surface_color());
    uint32_t title_bg = frame;
    uint32_t title_fg = text_primary();
    cos_gfx::fill_round_rect({w.x + 5, w.y + 7, w.w, w.h}, 4, 0x30000000U, 88);
    cos_gfx::fill_round_rect({w.x, w.y, w.w, w.h}, 4, frame);
    cos_gfx::stroke_round_rect({w.x, w.y, w.w, w.h}, 4, 0x000000U, active ? 4 : 2);
    cos_gfx::fill_rect({w.x + 4, w.y + 4, w.w - 8, WINDOW_TITLE_H - 6}, title_bg);
    cos_gfx::fill_rect({w.x + 4, w.y + WINDOW_TITLE_H - 3, w.w - 8, 3}, 0x000000U);
    cos_gfx::draw_icon((cos_gfx::IconId)(idx + 1), w.x + 16, w.y + 12, 24);
    cos_gfx::draw_text(w.x + 50, w.y + 16, app_title((AppIconId)idx), 14,
                       title_fg, cos_gfx::FONT_MEDIUM);

    const int control_w = 48;
    const int control_gap = 6;
    int x_close = w.x + w.w - 16 - control_w;
    int x_max = x_close - control_w - control_gap;
    int x_min = x_max - control_w - control_gap;
    const int control_y = w.y + WINDOW_TITLE_H / 2;
    const uint32_t control_colors[3] = {0xFFFFC62FU, 0xFF22D04BU, 0xFFF35E5BU};
    const int control_x[3] = {x_min + control_w / 2, x_max + control_w / 2,
                              x_close + control_w / 2};
    for (int i = 0; i < 3; ++i) {
        cos_gfx::draw_circle(control_x[i], control_y, 14, 0x000000U);
        cos_gfx::draw_circle(control_x[i], control_y, 11, control_colors[i]);
    }

    int cx = w.x + 4;
    int cy = w.y + WINDOW_TITLE_H;
    int cw = w.w - 8;
    int ch = w.h - WINDOW_TITLE_H - 4;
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

static void menu_bounds(int* x_out, int* y_out, int* w_out, int* h_out) {
    int x = SIDE_RAIL_W + 12;
    int y = g_screen_h - PANEL_H - MENU_H - 12;
    int w = min_i(MENU_W, g_screen_w - 32);
    int h = min_i(MENU_H, g_screen_h - PANEL_H - 28);
    if (y < 8) y = 8;
    if (x_out) *x_out = x;
    if (y_out) *y_out = y;
    if (w_out) *w_out = w;
    if (h_out) *h_out = h;
}

static int menu_list_y(int y) { return y + 114; }

static int menu_row_height(int h) {
    int available = h - 46 - 114 - 8;
    if (available < 1) return 1;
    int row_height = available / APP_COUNT;
    return row_height < 31 ? row_height : 31;
}

static void draw_menu() {
    int x, y, w, h;
    menu_bounds(&x, &y, &w, &h);

    const uint32_t shell = g_theme.dark_mode ? 0xFF2B2336U : 0xFF3B2A46U;
    const uint32_t cobalt = 0xFF1724F4U;
    cos_gfx::fill_round_rect({x + 4, y + 6, w, h}, 7, 0x000000U, 150);
    cos_gfx::fill_round_rect({x, y, w, h}, shell, 248);
    int glow_radius = min_i(w / 2 - 12, h / 2 - 16);
    if (glow_radius > 0)
        cos_gfx::draw_circle(x + w / 2, y + h / 2, glow_radius, cobalt, 244);
    cos_gfx::stroke_round_rect({x, y, w, h}, 7, 0xFF08060CU, 2);

    cos_gfx::draw_icon(cos_gfx::ICON_START, x + 20, y + 18, 30);
    cos_gfx::draw_text(x + 60, y + 18, "C_OS", 18, 0xFFFDF9FFU,
                       cos_gfx::FONT_MEDIUM);
    cos_gfx::draw_text(x + 60, y + 41, tr("Рабочая среда", "Workspace"), 11,
                       0xFFE0D4E9U);

    const int sx = x + 18;
    const int sy = y + 68;
    const int sw = w - 36;
    const uint32_t search_bg = g_menu_search_focused ? 0xFFE6E7FFU : 0xFFFBFAFFU;
    cos_gfx::fill_round_rect({sx, sy, sw, 38}, 5, search_bg);
    cos_gfx::stroke_round_rect({sx, sy, sw, 38}, 5,
                               g_menu_search_focused ? cobalt : 0xFF17131DU,
                               g_menu_search_focused ? 2 : 1);
    const uint32_t search_ink = 0xFF292431U;
    cos_gfx::draw_circle(sx + 16, sy + 17, 6, search_ink);
    cos_gfx::draw_circle(sx + 16, sy + 17, 3, search_bg);
    cos_gfx::draw_line(sx + 20, sy + 21, sx + 25, sy + 26, search_ink, 2);
    const char* placeholder = tr("Найти приложение…", "Find an application…");
    cos_gfx::draw_text(sx + 34, sy + 11, g_menu_search[0] ? g_menu_search : placeholder,
                       13, g_menu_search[0] ? 0xFF17131DU : 0xFF635D69U);

    const int list_x = x + 16;
    const int list_y = menu_list_y(y);
    const int row_h = menu_row_height(h);
    const int row_w = w - 32;
    const int icon_size = row_h > 8 ? min_i(25, row_h - 6) : row_h;
    const int label_size = row_h >= 26 ? 12 : (row_h >= 22 ? 10 : 8);
    const int label_h = cos_gfx::font_line_height(label_size, cos_gfx::FONT_MEDIUM);
    int drawn = 0;
    for (int i = 0; i < APP_COUNT; ++i) {
        AppIconId id = app_at(i);
        if (!app_matches(id, g_menu_search)) continue;
        int row_y = list_y + drawn * row_h;
        bool selected = drawn == g_menu_selection;
        const int row_box_h = row_h > 2 ? row_h - 2 : row_h;
        cos_gfx::fill_round_rect({list_x, row_y, row_w, row_box_h}, 4,
                                  selected ? 0xFFDDE2FFU : 0xFFFBFAFFU);
        cos_gfx::stroke_round_rect({list_x, row_y, row_w, row_box_h}, 4,
                                   cobalt, selected ? 2 : 1);
        int icon_y = row_y + (row_h - icon_size) / 2;
        cos_gfx::draw_icon((cos_gfx::IconId)((int)id + 1), list_x + 5, icon_y,
                           icon_size);
        cos_gfx::draw_text(list_x + 40, row_y + (row_h - label_h) / 2,
                           app_title(id), label_size, 0xFF111015U,
                           cos_gfx::FONT_MEDIUM);
        if (g_windows[(int)id].open)
            cos_gfx::draw_circle(list_x + row_w - 12, row_y + row_h / 2, 3, cobalt);
        ++drawn;
    }
    if (drawn == 0) {
        cos_gfx::draw_text(list_x + 10, list_y + 10,
                           tr("Приложения не найдены", "No applications found"),
                           13, 0xFFF8F4FCU);
    }

    const int footer_y = y + h - 46;
    cos_gfx::draw_line(x + 16, footer_y, x + w - 16, footer_y,
                       0xFFB9ADC8U, 1);
    cos_gfx::draw_text(x + 20, footer_y + 16,
                       tr("C_OS • Приложения", "C_OS • Applications"),
                       11, 0xFFF1E8F7U, cos_gfx::FONT_MEDIUM);
    const int power_x = x + w - 130;
    cos_gfx::fill_round_rect({power_x, footer_y + 4, 116, 36}, 5, 0xFFFBFAFFU);
    cos_gfx::stroke_round_rect({power_x, footer_y + 4, 116, 36}, 5, 0xFF141018U, 1);
    cos_gfx::draw_text(power_x + 14, footer_y + 16,
                       tr("Выключить", "Power off"), 12, 0xFF17131DU,
                       cos_gfx::FONT_MEDIUM);
}

static void draw_panel_button(int x, int y, int w, int h, const char* label, bool active) {
    uint32_t bg = active ? rgb(g_theme.accent_tint()) : rgb(g_theme.surface_high());
    uint32_t fg = active ? rgb(g_theme.on_accent_tint()) : text_primary();
    cos_gfx::fill_round_rect({x, y, w, h}, 4, bg);
    cos_gfx::stroke_round_rect({x, y, w, h}, 4,
                               g_theme.dark_mode ? 0xFFF7F4FCU : 0xFF000000U, 1);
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
    cos_gfx::fill_round_rect({x + 4, y + 6, w, h}, 5, 0x30000000U, 170);
    cos_gfx::fill_round_rect({x, y, w, h}, rgb(g_theme.surface_color()), 255);
    cos_gfx::stroke_round_rect({x, y, w, h}, 5,
                               g_theme.dark_mode ? 0xFFF7F4FCU : 0xFF000000U, 2);
    cos_gfx::draw_text(x + 20, y + 18, tr("Быстрые настройки", "Quick settings"), 18,
                       text_primary(), cos_gfx::FONT_MEDIUM);
    char ip[32];
    bool ip_ok = network_get_ipv4(ip, sizeof(ip));
    cos_gfx::fill_round_rect({x + 16, y + 52, w - 32, 54}, 5,
                              ip_ok ? rgb(g_theme.accent_tint()) : rgb(g_theme.surface_raised()));
    cos_gfx::fill_rect({x + 16, y + 52, 3, 54}, ip_ok ? accent() : rgb(g_theme.outline_soft()));
    cos_gfx::draw_text(x + 30, y + 63, ip_ok ? tr("Сеть подключена", "Network connected") : network_status_text(),
                       13, ip_ok ? rgb(g_theme.on_accent_tint()) : text_primary(), cos_gfx::FONT_MEDIUM);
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
    const int y = g_screen_h - PANEL_H;
    const int btn_y = y + 6;
    const uint32_t ink = g_theme.dark_mode ? 0xFFF7F4FCU : 0xFF000000U;
    const uint32_t panel = panel_bg();
    cos_gfx::fill_rect({SIDE_RAIL_W, y, g_screen_w - SIDE_RAIL_W, PANEL_H}, panel);
    cos_gfx::fill_rect({SIDE_RAIL_W, y, g_screen_w - SIDE_RAIL_W, 4}, ink);

    const int start_x = SIDE_RAIL_W + 12;
    const int start_w = 128;
    cos_gfx::fill_round_rect({start_x, btn_y, start_w, 40}, 7,
                              g_menu_open ? rgb(g_theme.accent_tint()) : panel);
    cos_gfx::stroke_round_rect({start_x, btn_y, start_w, 40}, 7, ink, 2);
    cos_gfx::draw_icon(cos_gfx::ICON_START, start_x + 8, btn_y + 7, 26);
    cos_gfx::draw_text(start_x + 43, btn_y + 13,
                       tr("ПУСК", "START"), 14,
                       g_menu_open ? rgb(g_theme.on_accent_tint()) : text_primary(),
                       cos_gfx::FONT_MEDIUM);

    const int pin_x = taskbar_pin_x();
    const int pin_count = taskbar_pin_count();
    for (int i = 0; i < pin_count; ++i) {
        AppIconId id = g_app_order[i];
        bool running = g_windows[(int)id].open;
        bool active = g_active_app == (int)id;
        int xx = pin_x + i * 44;
        if (active) {
            cos_gfx::fill_rect({xx + 2, btn_y + 2, 40, 38}, rgb(g_theme.accent_tint()));
            cos_gfx::stroke_round_rect({xx + 2, btn_y + 2, 40, 38}, 4, ink, 1);
        }
        cos_gfx::draw_icon((cos_gfx::IconId)((int)id + 1), xx + 9, btn_y + 7, 26);
        if (running)
            cos_gfx::fill_rect({xx + 12, y + 46, 20, 3}, active ? accent() : ink);
    }

    const int tray_x = taskbar_tray_x();
    const int tray_w = taskbar_tray_width();
    cos_gfx::fill_rect({tray_x, btn_y, tray_w, 40}, panel);
    cos_gfx::stroke_round_rect({tray_x, btn_y, tray_w, 40}, 5, ink, 2);
    cos_gfx::draw_text(tray_x + 10, btn_y + 14, g_theme.russian_ui ? "RU" : "EN", 11,
                       text_primary(), cos_gfx::FONT_MEDIUM);
    cos_gfx::draw_circle(tray_x + 48, btn_y + 20, 6, ink);
    cos_gfx::draw_circle(tray_x + 48, btn_y + 20, 4,
                         network_is_ready() ? 0x22D04BU : 0xF35E5BU);
    cos_gfx::draw_text(tray_x + 66, btn_y + 13, speaker_is_muted() ? "M" : "♪", 14,
                       text_primary());
    cos_gfx::draw_text(tray_x + 94, btn_y + 5, g_clock, 13,
                       text_primary(), cos_gfx::FONT_MEDIUM);
    cos_gfx::draw_text(tray_x + 94, btn_y + 23, g_date, 9, text_secondary());
    cos_gfx::fill_round_rect({tray_x + 202, btn_y + 9, 20, 22}, 3,
                              g_quick_open ? accent() : rgb(g_theme.surface_high()));
    cos_gfx::stroke_round_rect({tray_x + 202, btn_y + 9, 20, 22}, 3, ink, 1);
}

static void draw_scene(void*) {
    cos_gfx::clear(0x2D8DF3U);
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
    cos_gfx::invalidate({g_screen_w - 160, g_screen_h - PANEL_H, 128, PANEL_H});
    invalidate_sidebar();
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
    cos_gfx::invalidate({SIDE_RAIL_W - 6, g_screen_h - PANEL_H, g_screen_w - SIDE_RAIL_W + 6, PANEL_H});
}

static void invalidate_sidebar(void) {
    cos_gfx::invalidate({0, 0, SIDE_RAIL_W, g_screen_h});
}

static void invalidate_start_button(void) {
    cos_gfx::invalidate({SIDE_RAIL_W + 6, g_screen_h - PANEL_H + 4, 136, 44});
}

static void invalidate_quick_indicator(void) {
    cos_gfx::invalidate({taskbar_tray_x() + 198, g_screen_h - PANEL_H + 6, 28, 40});
}

static void invalidate_speaker_indicator(void) {
    cos_gfx::invalidate({taskbar_tray_x() + 58, g_screen_h - PANEL_H + 6, 40, 40});
}

static void invalidate_menu_area(void) {
    int x, y, w, h;
    menu_bounds(&x, &y, &w, &h);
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
    int mx, my, mw, mh;
    menu_bounds(&mx, &my, &mw, &mh);
    if (!point_in(x, y, mx, my, mw, mh)) {
        g_menu_open = false;
        g_menu_search_focused = false;
        return false;
    }
    int sy = my + 68;
    if (point_in(x, y, mx + 18, sy, mw - 36, 38)) {
        bool focus_changed = !g_menu_search_focused;
        g_menu_search_focused = true;
        g_quick_open = false;
        if (focus_changed) invalidate_menu_area();
        return true;
    }
    int list_x = mx + 16;
    int list_y = menu_list_y(my);
    int row_h = menu_row_height(mh);
    int row_w = mw - 32;
    int drawn = 0;
    for (int i = 0; i < APP_COUNT; ++i) {
        AppIconId id = app_at(i);
        if (!app_matches(id, g_menu_search)) continue;
        int row_y = list_y + drawn * row_h;
        int row_hit_h = row_h > 2 ? row_h - 2 : row_h;
        if (point_in(x, y, list_x, row_y, row_w, row_hit_h)) {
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
        const int control_w = 48;
        const int control_gap = 6;
        int close_x = w.x + w.w - 16 - control_w;
        int max_x = close_x - control_w - control_gap;
        int min_x = max_x - control_w - control_gap;
        if (y < w.y + WINDOW_TITLE_H) {
            if (point_in(x, y, close_x, w.y + 4, control_w, WINDOW_TITLE_H - 8)) {
                close_window(idx);
            } else if (point_in(x, y, max_x, w.y + 4, control_w, WINDOW_TITLE_H - 8)) {
                toggle_maximize(idx);
            } else if (point_in(x, y, min_x, w.y + 4, control_w, WINDOW_TITLE_H - 8)) {
                minimize_window(idx);
            } else if (!w.maximized) {
                g_drag_app = idx;
                g_drag_dx = x - w.x;
                g_drag_dy = y - w.y;
            }
            return true;
        }
        int content_x = x - (w.x + 4);
        int content_y = y - (w.y + WINDOW_TITLE_H);
        int content_w = w.w - 8;
        int content_h = w.h - WINDOW_TITLE_H - 4;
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
        const int start_x = SIDE_RAIL_W + 12;
        if (point_in(x, y, start_x, panel_y + 6, 128, 40)) {
            g_menu_open = !g_menu_open;
            g_quick_open = false;
            g_menu_search_focused = false;
            return;
        }
        if (x >= taskbar_tray_x()) {
            g_quick_open = !g_quick_open;
            g_menu_open = false;
            return;
        }
        int pin_x = taskbar_pin_x();
        for (int i = 0; i < taskbar_pin_count(); ++i) {
            int xx = pin_x + i * 44;
            if (point_in(x, y, xx, panel_y + 6, 44, 40)) {
                toggle_window(g_app_order[i]);
                return;
            }
        }
        return;
    }

    if (handle_window_click(x, y)) return;
    if (g_theme.show_desktop_icons && x >= SIDE_RAIL_W + 16 &&
        x <= SIDE_RAIL_W + 96 && y >= 24 && y < 28 + 4 * 92) {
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
