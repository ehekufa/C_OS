#include "cos_raylib_ui.hpp"
#include "native_apps.hpp"
#include "cos_gfx.hpp"
#include "cos_game_logic.h"
#include "ran_minesweeper.h"
#include "ran_ui_logic.h"
#include "vfs.h"
#include "storage.h"
#include "cpu.h"
#include "pmm.h"
#include "network.h"
#include "rtc.h"
#include "speaker.h"
#include "pit.h"
#include "vbe.h"
#include "string.h"
#include "stdio.h"
#include "mini_python.h"
#include "process.h"
#include "cxe_format.h"

namespace cos_apps {
namespace {

using cos_desktop::DesktopTaskInfo;

static constexpr int LIST_MAX = 128;
static constexpr int TERM_BUFFER = 4096;
static constexpr int EDIT_BUFFER = 4096;
static constexpr int TEXT_LINES = 64;
static constexpr int TEXT_LINE_BYTES = 224;

struct FilesState {
    int cwd;
    int entries[LIST_MAX];
    int count;
    int selected;
    int scroll;
};

struct TerminalState {
    char input[192];
    size_t input_length;
    size_t input_cursor;
    char history[8][192];
    int history_count;
    int history_position;
    char output[TERM_BUFFER];
    size_t output_length;
    int scroll;
};

struct EditorState {
    char path[256];
    char buffer[EDIT_BUFFER];
    size_t length;
    size_t cursor;
    int scroll;
    bool dirty;
    char status[112];
};

struct DemoState {
    bool chips[3];
    bool notifications;
    bool dialog;
    int progress;
    int nav;
    char snack[96];
    uint32_t snack_until;
};

struct MusicState {
    uint32_t stop_at;
    uint32_t frequency;
    bool playing;
};

enum StoreView {
    STORE_VIEW_APPS = 0,
    STORE_VIEW_GAMES,
    STORE_VIEW_GAME
};

enum StoreGame {
    STORE_GAME_MINESWEEPER = 0,
    STORE_GAME_2048,
    STORE_GAME_TICTACTOE,
    STORE_GAME_COUNT
};

struct GameHubState {
    StoreView view;
    StoreGame selected_game;
    cos_2048_state_t game_2048;
    cos_tictactoe_state_t game_tictactoe;
    uint32_t mines_seed;
    uint8_t mines_revealed[81];
    uint8_t mines_flagged[81];
    int mines_safe_revealed;
    int mines_flag_count;
    bool mines_first_reveal;
    bool mines_lost;
    bool mines_won;
    bool mines_flag_mode;
};

static FilesState g_files = {-1, {}, 0, -1, 0};
static TerminalState g_term = {};
static EditorState g_editor = {"", "", 0, 0, 0, false, ""};
static DemoState g_demo = {{true, false, true}, true, false, 72, 0, "", 0};
static MusicState g_music = {0, 0, false};
static GameHubState g_game_hub = {};
static bool g_settings_about;
static uint32_t g_last_monitor_tick;
static char g_wrapped[TEXT_LINES][TEXT_LINE_BYTES];
static int g_wrapped_count;

static int min_i(int a, int b) { return a < b ? a : b; }
static int max_i(int a, int b) { return a > b ? a : b; }
static uint32_t rgb(uint32_t c) { return c & 0x00FFFFFFU; }
static uint32_t accent() { return rgb(g_theme.accent_color()); }
static uint32_t surface() { return rgb(g_theme.surface_color()); }
static uint32_t card() { return rgb(g_theme.surface_raised()); }
static uint32_t card_high() { return rgb(g_theme.surface_high()); }
static uint32_t text_primary() { return rgb(g_theme.text_color()); }
static uint32_t text_secondary() { return rgb(g_theme.muted_text()); }
static uint32_t outline() { return rgb(g_theme.outline_soft()); }
static uint32_t on_accent() { return rgb(g_theme.on_accent()); }

static const char* tr(const char* ru, const char* en) {
    return g_theme.russian_ui ? ru : en;
}

static void copy_text(char* out, size_t size, const char* value) {
    if (!out || !size) return;
    if (!value) value = "";
    size_t n = strlen(value);
    if (n >= size) n = size - 1;
    memcpy(out, value, n);
    out[n] = '\0';
}

static bool hit(int px, int py, int x, int y, int w, int h) {
    return cos_ran_ui_point_in_rect(px, py, x, y, w, h) != 0;
}

static void draw_text_center(int x, int y, int w, int h, const char* label,
                             int size, uint32_t color, cos_gfx::FontFace face = cos_gfx::FONT_REGULAR) {
    int tw = cos_raylib_ui::text_width(label, size, face);
    int th = cos_raylib_ui::font_line_height(size, face);
    cos_raylib_ui::draw_text(x + (w - tw) / 2, y + (h - th) / 2, label, size, color, face);
}

static void draw_button(int x, int y, int w, int h, const char* label,
                        bool primary = false, bool selected = false) {
    uint32_t fg = primary ? on_accent() : (selected ? rgb(g_theme.on_selection()) : text_primary());
    const int radius = min_i(5, h / 4);
    if (primary) {
        cos_raylib_ui::fill_round_rect({x, y, w, h}, radius, accent(), 210);
    } else {
        if (selected)
            cos_raylib_ui::fill_round_rect({x, y, w, h}, radius, rgb(g_theme.selection()), 120);
        cos_raylib_ui::stroke_round_rect({x, y, w, h}, radius, outline(), 1, 170);
    }
    draw_text_center(x, y, w, h, label, 13, fg, cos_gfx::FONT_MEDIUM);
}

static void draw_chip(int x, int y, int w, int h, const char* label, bool active) {
    const int radius = min_i(4, h / 5);
    cos_raylib_ui::fill_round_rect({x, y, w, h}, radius,
                             active ? rgb(g_theme.accent_tint()) : card_high());
    if (!active) cos_raylib_ui::stroke_round_rect({x, y, w, h}, radius, outline(), 1);
    draw_text_center(x, y, w, h, label, 12,
                     active ? rgb(g_theme.on_accent_tint()) : text_secondary());
}

static void wrap_text(const char* text, int width, int font_size) {
    g_wrapped_count = 0;
    if (!text) return;
    char line[TEXT_LINE_BYTES];
    size_t used = 0;
    line[0] = '\0';
    const char* p = text;
    auto push = [&]() {
        while (used && line[used - 1] == ' ') --used;
        line[used] = '\0';
        if (g_wrapped_count < TEXT_LINES) copy_text(g_wrapped[g_wrapped_count++], TEXT_LINE_BYTES, line);
        used = 0;
        line[0] = '\0';
    };
    while (*p && g_wrapped_count < TEXT_LINES) {
        if (*p == '\r') { ++p; continue; }
        if (*p == '\n') { push(); ++p; continue; }
        if (*p == ' ' || *p == '\t') {
            if (used && line[used - 1] != ' ') line[used++] = ' ';
            ++p;
            continue;
        }
        const char* word_start = p;
        while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') ++p;
        size_t word_length = (size_t)(p - word_start);
        if (word_length >= TEXT_LINE_BYTES) word_length = TEXT_LINE_BYTES - 1;
        char test[TEXT_LINE_BYTES];
        size_t test_len = used;
        if (test_len) test[test_len++] = ' ';
        if (test_len + word_length >= sizeof(test)) word_length = sizeof(test) - test_len - 1;
        memcpy(test + test_len, word_start, word_length);
        test[test_len + word_length] = '\0';
        if (used && cos_raylib_ui::text_width(test, font_size) > width) push();
        if (used) line[used++] = ' ';
        if (word_length > TEXT_LINE_BYTES - used - 1) word_length = TEXT_LINE_BYTES - used - 1;
        memcpy(line + used, word_start, word_length);
        used += word_length;
        line[used] = '\0';
    }
    if (used || g_wrapped_count == 0) push();
}

static void draw_paragraph(const char* text, int x, int y, int width, int height,
                           int font_size, uint32_t color, int scroll = 0,
                           cos_gfx::FontFace face = cos_gfx::FONT_REGULAR) {
    wrap_text(text, width, font_size);
    int line_h = cos_raylib_ui::font_line_height(font_size, face);
    int visible = height / line_h;
    if (visible < 1) return;
    int max_scroll = max_i(0, g_wrapped_count - visible);
    if (scroll > max_scroll) scroll = max_scroll;
    if (scroll < 0) scroll = 0;
    for (int i = 0; i < visible && scroll + i < g_wrapped_count; ++i)
        cos_raylib_ui::draw_text(x, y + i * line_h, g_wrapped[scroll + i], font_size, color, face);
}

static void path_for_node(int idx, char* out, size_t out_size) {
    if (idx < 0) { copy_text(out, out_size, "/"); return; }
    vfs_get_path(idx, out, out_size);
}

static void refresh_files() {
    if (g_files.cwd < 0) g_files.cwd = vfs_resolve("/home/user", 0);
    if (g_files.cwd < 0) g_files.cwd = 0;
    g_files.count = vfs_list_children(g_files.cwd, g_files.entries, LIST_MAX);
    if (g_files.count < 0) g_files.count = 0;
    if (g_files.selected >= g_files.count) g_files.selected = -1;
}

static void append_terminal(const char* text) {
    if (!text || !text[0]) return;
    size_t n = strlen(text);
    if (n >= sizeof(g_term.output)) {
        text += n - sizeof(g_term.output) + 1;
        n = sizeof(g_term.output) - 1;
    }
    if (g_term.output_length + n >= sizeof(g_term.output)) {
        size_t remove = g_term.output_length + n - sizeof(g_term.output) + 1;
        if (remove > g_term.output_length) remove = g_term.output_length;
        memmove(g_term.output, g_term.output + remove, g_term.output_length - remove);
        g_term.output_length -= remove;
    }
    memcpy(g_term.output + g_term.output_length, text, n);
    g_term.output_length += n;
    g_term.output[g_term.output_length] = '\0';
    g_term.scroll = 0;
}

static void terminal_line(const char* text) {
    append_terminal(text ? text : "");
    append_terminal("\n");
}

static void terminal_prompt_path(char* output, size_t capacity) {
    char path[192];
    path_for_node(g_files.cwd, path, sizeof(path));
    static const char home[] = "/home/user";
    if (strncmp(path, home, sizeof(home) - 1U) == 0 &&
        (path[sizeof(home) - 1U] == '\0' || path[sizeof(home) - 1U] == '/')) {
        snprintf(output, capacity, "~%s", path + sizeof(home) - 1U);
    } else {
        copy_text(output, capacity, path);
    }
}

static void append_terminal_prompt(void) {
    char path[192];
    terminal_prompt_path(path, sizeof(path));
    append_terminal("user@c_os:");
    append_terminal(path);
    append_terminal("$ ");
}

#ifdef COS_ENABLE_MINIPYTHON
static void mini_python_emit(void* context, const char* bytes, size_t length) {
    UNUSED(context);
    char chunk[128];
    while (length) {
        size_t amount = length < sizeof(chunk) - 1U ? length : sizeof(chunk) - 1U;
        memcpy(chunk, bytes, amount);
        chunk[amount] = '\0';
        append_terminal(chunk);
        bytes += amount;
        length -= amount;
    }
}
#endif

static bool terminal_console_write(uint32_t handle, const uint8_t* bytes,
                                    uint32_t length, void* context) {
    UNUSED(handle);
    UNUSED(context);
    if (!bytes && length != 0) return false;
    char chunk[128];
    while (length) {
        uint32_t amount = length < sizeof(chunk) - 1U
            ? length : (uint32_t)sizeof(chunk) - 1U;
        for (uint32_t i = 0; i < amount; ++i) {
            uint8_t value = bytes[i];
            chunk[i] = (value == '\n' || value == '\r' || value == '\t' ||
                        (value >= 0x20U && value <= 0x7EU))
                ? (char)value : '?';
        }
        chunk[amount] = '\0';
        append_terminal(chunk);
        bytes += amount;
        length -= amount;
    }
    return true;
}

static int resolve_relative(const char* path) {
    if (!path || !path[0]) return g_files.cwd;
    if (path[0] == '/') return vfs_resolve(path, 0);
    return vfs_resolve(path, g_files.cwd);
}

static bool create_vfs_path(const char* path, bool directory, const char* content) {
    if (!path || !path[0]) return false;
    char full[256];
    if (path[0] == '/') copy_text(full, sizeof(full), path);
    else {
        char cwd[192];
        path_for_node(g_files.cwd, cwd, sizeof(cwd));
        int n = snprintf(full, sizeof(full), "%s%s%s", cwd,
                         strcmp(cwd, "/") == 0 ? "" : "/", path);
        if (n < 0 || (size_t)n >= sizeof(full)) return false;
    }
    size_t length = strlen(full);
    while (length > 1 && full[length - 1] == '/') full[--length] = '\0';
    char* slash = strrchr(full, '/');
    if (!slash || !slash[1]) return false;
    char name[VFS_NAME_MAX];
    copy_text(name, sizeof(name), slash + 1);
    if (slash == full) slash[1] = '\0';
    else *slash = '\0';
    int parent = vfs_resolve(full, 0);
    if (parent < 0) return false;
    if (directory) return vfs_mkdir(parent, name) >= 0;
    return vfs_create_file(parent, name, content ? content : "") >= 0;
}

static const char* task_app_name(AppIconId app) {
    switch (app) {
        case ICON_SHOWCASE: return "Showcase";
        case ICON_BROWSER: return "Browser";
        case ICON_FILES: return "Files";
        case ICON_MUSIC: return "Music";
        case ICON_EDITOR: return "Editor";
        case ICON_APPCENTER: return "App Center";
        case ICON_SETTINGS: return "Settings";
        case ICON_TERMINAL: return "Terminal";
        case ICON_SYSMON: return "Task Manager";
        default: return "Application";
    }
}

static bool task_app_from_name(const char* name, AppIconId* app_out) {
    if (!name || !app_out) return false;
    if (strcmp(name, "showcase") == 0) *app_out = ICON_SHOWCASE;
    else if (strcmp(name, "browser") == 0) *app_out = ICON_BROWSER;
    else if (strcmp(name, "files") == 0) *app_out = ICON_FILES;
    else if (strcmp(name, "music") == 0) *app_out = ICON_MUSIC;
    else if (strcmp(name, "editor") == 0) *app_out = ICON_EDITOR;
    else if (strcmp(name, "store") == 0 || strcmp(name, "appcenter") == 0)
        *app_out = ICON_APPCENTER;
    else if (strcmp(name, "settings") == 0) *app_out = ICON_SETTINGS;
    else if (strcmp(name, "terminal") == 0) *app_out = ICON_TERMINAL;
    else if (strcmp(name, "monitor") == 0 || strcmp(name, "sysmon") == 0 ||
             strcmp(name, "taskmanager") == 0 || strcmp(name, "task-manager") == 0)
        *app_out = ICON_SYSMON;
    else return false;
    return true;
}

static void terminal_list_tasks(void) {
    DesktopTaskInfo tasks[16];
    int total = cos_desktop::task_snapshot(tasks, (int)(sizeof(tasks) / sizeof(tasks[0])));
    if (total == 0) terminal_line("No application windows are open.");
    int shown = total < (int)(sizeof(tasks) / sizeof(tasks[0]))
        ? total : (int)(sizeof(tasks) / sizeof(tasks[0]));
    char row[112];
    for (int i = 0; i < shown; ++i) {
        snprintf(row, sizeof(row), "%s  %s", task_app_name(tasks[i].app),
                 tasks[i].active ? "active" : (tasks[i].minimized ? "minimized" : "open"));
        terminal_line(row);
    }
    process_result_t last;
    process_get_last_result(&last);
    if (last.reason == PROCESS_STOP_NOT_STARTED) {
        terminal_line("CPL3 sandbox: idle (5 s tick watchdog; Ctrl+Alt+K cancels)");
    } else {
        const char* state = last.reason == PROCESS_STOP_EXITED ? "exited" :
            last.reason == PROCESS_STOP_FAULTED ? "faulted" :
            last.reason == PROCESS_STOP_TIMED_OUT ? "timed out" :
            last.reason == PROCESS_STOP_CANCELLED ? "cancelled" : "start failed";
        snprintf(row, sizeof(row), "Last CPL3 job: %s, exit %d, %u ticks",
                 state, last.exit_code, last.elapsed_ticks);
        terminal_line(row);
    }
}

static void terminal_report_native_result(const process_result_t& result) {
    char message[128];
    switch (result.reason) {
        case PROCESS_STOP_EXITED:
            snprintf(message, sizeof(message), "Sandbox exited with code %d after %u ticks.",
                     result.exit_code, result.elapsed_ticks);
            terminal_line(message);
            break;
        case PROCESS_STOP_TIMED_OUT:
            terminal_line("Sandbox stopped by the 5-second execution watchdog.");
            break;
        case PROCESS_STOP_CANCELLED:
            terminal_line("Sandbox cancelled by Ctrl+Alt+K.");
            break;
        case PROCESS_STOP_FAULTED:
            snprintf(message, sizeof(message), "Sandbox fault: vector %u, address 0x%08X.",
                     result.fault_vector, result.fault_address);
            terminal_line(message);
            break;
        case PROCESS_STOP_START_ERROR:
            if (result.start_error == PROCESS_START_ERROR_UNSUPPORTED_IMAGE) {
                terminal_line("Unsupported image: run-pe32 accepts i386 console PE files "
                              "up to 1 MiB; imports are limited to KERNEL32 ExitProcess, "
                              "GetStdHandle and WriteFile.");
            } else {
                snprintf(message, sizeof(message), "Sandbox could not start (setup error %u).",
                         (unsigned)result.start_error);
                terminal_line(message);
            }
            break;
        default:
            terminal_line("Sandbox returned without a result.");
            break;
    }
}

static void run_native_file(const char* path) {
    const vfs_node_t* node = vfs_get_node(resolve_relative(path));
    if (!node || node->type != VFS_TYPE_FILE || !(node->flags & VFS_NODE_FLAG_BINARY)) {
        terminal_line("run-native: expected a binary VFS file");
        return;
    }
    if (node->size == 0 || node->size > PROCESS_NATIVE_IMAGE_MAX) {
        terminal_line("run-native: image size is outside the 1 MiB sandbox limit");
        return;
    }
    process_result_t result;
    if (!process_run_native(node->data, node->size, 0, &result)) {
        terminal_report_native_result(result);
        return;
    }
    terminal_report_native_result(result);
}

static void run_pe32_file(const char* path) {
    if (!path || !path[0]) {
        terminal_line("usage: run-pe32 file.exe");
        return;
    }
    const vfs_node_t* node = vfs_get_node(resolve_relative(path));
    if (!node || node->type != VFS_TYPE_FILE || !(node->flags & VFS_NODE_FLAG_BINARY)) {
        terminal_line("run-pe32: expected a binary PE file in the VFS");
        return;
    }
    terminal_line("Loading limited i386 PE console image in the CPL3 sandbox...");
    process_result_t result;
    if (!process_run_pe32_console_with_output(node->data, node->size,
            terminal_console_write, nullptr, &result)) {
        terminal_report_native_result(result);
        return;
    }
    terminal_report_native_result(result);
}

static void run_cxe_file(const char* path) {
    if (!path || !path[0]) {
        terminal_line("usage: run-cxe file.cxe");
        return;
    }
    const vfs_node_t* node = vfs_get_node(resolve_relative(path));
    if (!node || node->type != VFS_TYPE_FILE || !(node->flags & VFS_NODE_FLAG_BINARY)) {
        terminal_line("run-cxe: expected a binary .cxe file in the VFS");
        return;
    }
    const size_t maximum_container_size = (size_t)CXE_HEADER_BYTES +
        (size_t)CXE_MANIFEST_MAX_BYTES + PROCESS_NATIVE_IMAGE_MAX;
    if ((size_t)node->size > maximum_container_size) {
        terminal_line("run-cxe: package exceeds the 1 MiB native-image/container limit");
        return;
    }

    cxe_package_view_t package;
    cxe_status_t status = cxe_open(node->data, node->size, &package);
    if (status != CXE_STATUS_OK) {
        char message[112];
        snprintf(message, sizeof(message),
                 "run-cxe: container header, lengths, or SHA-256 validation failed (code %u).",
                 (unsigned)status);
        terminal_line(message);
        return;
    }
    cxe_execution_target_t target = CXE_TARGET_UNKNOWN;
    status = cxe_manifest_target(&package, &target);
    if (status != CXE_STATUS_OK) {
        const char* reason = status == CXE_STATUS_UNSUPPORTED_TARGET
            ? "unsupported target" : "invalid or inconsistent JSON manifest";
        char message[112];
        snprintf(message, sizeof(message), "run-cxe: %s (code %u).",
                 reason, (unsigned)status);
        terminal_line(message);
        return;
    }
    if (target != CXE_TARGET_NATIVE_I386) {
        terminal_line("run-cxe: APK/EXE payloads remain wrapped-only; only native-i386 runs here.");
        return;
    }
    if (package.payload_size == 0 || package.payload_size > PROCESS_NATIVE_IMAGE_MAX) {
        terminal_line("run-cxe: native-i386 payload size is outside the 1 MiB sandbox limit");
        return;
    }

    terminal_line("Starting verified native-i386 CXE payload in the CPL3 sandbox...");
    process_result_t result;
    if (!process_run_native_with_output(package.payload, (uint32_t)package.payload_size,
            0, terminal_console_write, nullptr, &result)) {
        terminal_report_native_result(result);
        return;
    }
    terminal_report_native_result(result);
}

static void run_native_demo(void) {
    static const uint8_t image[] = {
        0xB8, 0x01, 0x00, 0x00, 0x00, /* mov eax, PROCESS_SYSCALL_EXIT */
        0xBB, 0x2A, 0x00, 0x00, 0x00, /* mov ebx, 42 */
        0xCD, 0x80                    /* int 0x80 */
    };
    terminal_line("Starting a 12-byte flat i386 program in CPL3...");
    process_result_t result;
    if (!process_run_native(image, sizeof(image), 0, &result)) {
        terminal_report_native_result(result);
        return;
    }
    terminal_report_native_result(result);
}

#ifdef COS_ENABLE_MINIPYTHON
static void run_python_file(const char* path) {
    if (!path || !path[0]) {
        terminal_line("usage: python script.py");
        return;
    }
    if (strcmp(path, "--version") == 0 || strcmp(path, "-V") == 0) {
        terminal_line("C_OS MiniPy 0.1 (safe subset; not CPython)");
        return;
    }
    const vfs_node_t* node = vfs_get_node(resolve_relative(path));
    if (!node || node->type != VFS_TYPE_FILE || (node->flags & VFS_NODE_FLAG_BINARY)) {
        terminal_line("python: script not found or is binary");
        return;
    }
    uint32_t error_line = 0;
    mini_python_status_t status = mini_python_run(node->data, node->size,
                                                   mini_python_emit, nullptr,
                                                   &error_line);
    if (status != MINI_PYTHON_OK) {
        char message[96];
        snprintf(message, sizeof(message), "MiniPy %s at line %u",
                 mini_python_status_name(status), error_line);
        terminal_line(message);
    }
}
#endif

static void terminal_remember_command(void) {
    if (!g_term.input_length) {
        g_term.history_position = g_term.history_count;
        return;
    }
    if (!g_term.history_count ||
        strcmp(g_term.history[g_term.history_count - 1], g_term.input) != 0) {
        if (g_term.history_count < (int)(sizeof(g_term.history) / sizeof(g_term.history[0]))) {
            copy_text(g_term.history[g_term.history_count], sizeof(g_term.history[0]), g_term.input);
            ++g_term.history_count;
        } else {
            for (int i = 0; i + 1 < g_term.history_count; ++i)
                copy_text(g_term.history[i], sizeof(g_term.history[i]), g_term.history[i + 1]);
            copy_text(g_term.history[g_term.history_count - 1],
                      sizeof(g_term.history[0]), g_term.input);
        }
    }
    g_term.history_position = g_term.history_count;
}

static void terminal_recall_history(int direction) {
    if (direction < 0) {
        if (g_term.history_position > 0) --g_term.history_position;
        if (g_term.history_count > 0 && g_term.history_position < g_term.history_count)
            copy_text(g_term.input, sizeof(g_term.input), g_term.history[g_term.history_position]);
    } else {
        if (g_term.history_position < g_term.history_count) ++g_term.history_position;
        if (g_term.history_position >= g_term.history_count) {
            g_term.history_position = g_term.history_count;
            g_term.input[0] = '\0';
        } else {
            copy_text(g_term.input, sizeof(g_term.input), g_term.history[g_term.history_position]);
        }
    }
    g_term.input_length = strlen(g_term.input);
    g_term.input_cursor = g_term.input_length;
}

static void run_terminal_command(const char* raw) {
    char line[192];
    copy_text(line, sizeof(line), raw);
    append_terminal("\n");
    append_terminal_prompt();
    terminal_line(line);
    char* cmd = line;
    while (*cmd == ' ' || *cmd == '\t') ++cmd;
    if (!*cmd) return;
    char* args = cmd;
    while (*args && *args != ' ' && *args != '\t') ++args;
    if (*args) { *args++ = '\0'; while (*args == ' ' || *args == '\t') ++args; }

    if (strcmp(cmd, "help") == 0) {
        terminal_line("help ls cd pwd cat touch mkdir rm date uname mem ip ps history echo clear open");
#ifdef COS_ENABLE_MINIPYTHON
        terminal_line("python script.py (rnython alias) | run-native file.bin | run-pe32 file.exe | run-cxe file.cxe | run-demo");
        terminal_line("kill <app|sandbox>");
#else
        terminal_line("run-native file.bin | run-pe32 file.exe | run-cxe file.cxe | run-demo | kill <app|sandbox>");
#endif
        terminal_line("reboot | poweroff");
    } else if (strcmp(cmd, "pwd") == 0) {
        char path[192]; path_for_node(g_files.cwd, path, sizeof(path)); terminal_line(path);
    } else if (strcmp(cmd, "cd") == 0) {
        int target = args[0] ? resolve_relative(args) : vfs_resolve("/home/user", 0);
        const vfs_node_t* node = vfs_get_node(target);
        if (node && node->type == VFS_TYPE_DIR) g_files.cwd = target;
        else terminal_line("cd: directory not found");
    } else if (strcmp(cmd, "ls") == 0) {
        int items[LIST_MAX]; int count = vfs_list_children(g_files.cwd, items, LIST_MAX);
        for (int i = 0; i < count; ++i) {
            const vfs_node_t* node = vfs_get_node(items[i]);
            if (!node) continue;
            char row[96];
            snprintf(row, sizeof(row), "%s%s", node->name,
                     node->type == VFS_TYPE_DIR ? "/" : "");
            terminal_line(row);
        }
    } else if (strcmp(cmd, "cat") == 0) {
        int idx = resolve_relative(args);
        const vfs_node_t* node = vfs_get_node(idx);
        if (!node || node->type != VFS_TYPE_FILE) terminal_line("cat: file not found");
        else if (node->flags & VFS_NODE_FLAG_BINARY) terminal_line("cat: binary file");
        else terminal_line(node->data ? node->data : "");
    } else if (strcmp(cmd, "touch") == 0) {
        terminal_line(create_vfs_path(args, false, "") ? "created" : "touch: unable to create file");
    } else if (strcmp(cmd, "mkdir") == 0) {
        terminal_line(create_vfs_path(args, true, nullptr) ? "created directory" : "mkdir: unable to create directory");
    } else if (strcmp(cmd, "rm") == 0) {
        int idx = resolve_relative(args);
        terminal_line(idx >= 0 && vfs_move_to_trash(idx) ? "moved to Trash" : "rm: item not found");
    } else if (strcmp(cmd, "date") == 0) {
        rtc_time_t now; rtc_read(&now);
        char date[64];
        snprintf(date, sizeof(date), "%04u-%02u-%02u %02u:%02u:%02u UTC",
                 now.year, now.month, now.day, now.hour, now.minute, now.second);
        terminal_line(date);
    } else if (strcmp(cmd, "uname") == 0) {
        terminal_line("C_OS 1.0 i386 (freestanding)");
    } else if (strcmp(cmd, "mem") == 0) {
        char mem[96];
        snprintf(mem, sizeof(mem), "RAM %u MiB · heap in use %u KiB",
                 memory_get_total_kb() / 1024U, memory_get_used_bytes() / 1024U);
        terminal_line(mem);
    } else if (strcmp(cmd, "ip") == 0) {
        char address[32];
        if (network_get_ipv4(address, sizeof(address))) terminal_line(address);
        else terminal_line(network_status_text());
    } else if (strcmp(cmd, "clear") == 0) {
        g_term.output_length = 0; g_term.output[0] = '\0';
    } else if (strcmp(cmd, "echo") == 0) {
        terminal_line(args);
    } else if (strcmp(cmd, "history") == 0 || strcmp(cmd, "ps") == 0) {
        if (strcmp(cmd, "ps") == 0) {
            terminal_list_tasks();
        } else {
            for (int i = 0; i < g_term.history_count; ++i) {
                char row[224];
                snprintf(row, sizeof(row), "%d  %s", i + 1, g_term.history[i]);
                terminal_line(row);
            }
        }
    } else if (strcmp(cmd, "kill") == 0) {
        if (strcmp(args, "sandbox") == 0 || strcmp(args, "process") == 0) {
            terminal_line(process_request_terminate()
                ? "Sandbox termination requested."
                : "No active sandbox job; Ctrl+Alt+K cancels one while it runs.");
        } else {
            AppIconId target;
            if (task_app_from_name(args, &target)) {
                terminal_line(cos_desktop::end_task(target)
                    ? "Application window closed."
                    : "kill: application window is not open");
            } else {
                terminal_line("usage: kill <app|sandbox> (apps: files, terminal, monitor, editor, browser, music, settings, store, showcase)");
            }
        }
    } else if (strcmp(cmd, "python") == 0 || strcmp(cmd, "python3") == 0 ||
               strcmp(cmd, "py") == 0 || strcmp(cmd, "rnython") == 0) {
#ifdef COS_ENABLE_MINIPYTHON
        run_python_file(args);
#else
        terminal_line("MiniPy is disabled; rebuild with ENABLE_MINIPYTHON=1.");
#endif
    } else if (strcmp(cmd, "lua") == 0) {
#ifdef COS_ENABLE_MINIPYTHON
        terminal_line("Lua runtime is not included; use python or rnython for MiniPy scripts.");
#else
        terminal_line("Lua and MiniPy are disabled in this build.");
#endif
    } else if (strcmp(cmd, "run-demo") == 0) {
        run_native_demo();
    } else if (strcmp(cmd, "run-native") == 0) {
        run_native_file(args);
    } else if (strcmp(cmd, "run-pe32") == 0) {
        run_pe32_file(args);
    } else if (strcmp(cmd, "run-cxe") == 0) {
        run_cxe_file(args);
    } else if (strcmp(cmd, "open") == 0) {
        if (strcmp(args, "files") == 0) cos_desktop::open_or_focus_app(ICON_FILES);
        else if (strcmp(args, "browser") == 0) cos_desktop::open_or_focus_app(ICON_BROWSER);
        else if (strcmp(args, "settings") == 0) cos_desktop::open_or_focus_app(ICON_SETTINGS);
        else if (strcmp(args, "editor") == 0) cos_desktop::open_or_focus_app(ICON_EDITOR);
        else if (strcmp(args, "music") == 0) cos_desktop::open_or_focus_app(ICON_MUSIC);
        else if (strcmp(args, "monitor") == 0) cos_desktop::open_or_focus_app(ICON_SYSMON);
        else terminal_line("open: try files, browser, settings, editor, music or monitor");
    } else if (strcmp(cmd, "reboot") == 0) {
        terminal_line("Rebooting...");
        system_reboot();
    } else if (strcmp(cmd, "poweroff") == 0) {
        terminal_line("Powering off...");
        system_poweroff();
    } else {
        terminal_line("command not found; type help");
    }
}

static void editor_set_status(const char* text) {
    copy_text(g_editor.status, sizeof(g_editor.status), text);
}

static void editor_save() {
    if (!g_editor.path[0]) {
        editor_set_status(tr("Нет открытого файла", "No file is open"));
        return;
    }
    int idx = vfs_resolve(g_editor.path, 0);
    if (idx < 0) {
        if (!create_vfs_path(g_editor.path, false, "")) {
            editor_set_status(tr("Не удалось создать файл", "Could not create the file"));
            return;
        }
        idx = vfs_resolve(g_editor.path, 0);
    }
    bool ok = idx >= 0 && vfs_write_file(idx, g_editor.buffer, (uint32_t)g_editor.length);
    g_editor.dirty = !ok;
    editor_set_status(ok ? tr("Сохранено в VFS", "Saved to VFS") : tr("Ошибка сохранения", "Save failed"));
}

static void editor_load(const char* path) {
    if (!path || !path[0]) return;
    int idx = vfs_resolve(path, 0);
    const vfs_node_t* node = vfs_get_node(idx);
    if (!node || node->type != VFS_TYPE_FILE || (node->flags & VFS_NODE_FLAG_BINARY)) {
        copy_text(g_editor.path, sizeof(g_editor.path), path);
        g_editor.length = 0;
        g_editor.cursor = 0;
        g_editor.buffer[0] = '\0';
        editor_set_status(tr("Новый текстовый документ", "New text document"));
        return;
    }
    g_editor.length = node->size < sizeof(g_editor.buffer) - 1
        ? node->size : sizeof(g_editor.buffer) - 1;
    if (g_editor.length && node->data) memcpy(g_editor.buffer, node->data, g_editor.length);
    g_editor.buffer[g_editor.length] = '\0';
    g_editor.cursor = g_editor.length;
    copy_text(g_editor.path, sizeof(g_editor.path), path);
    g_editor.scroll = 0;
    g_editor.dirty = false;
    editor_set_status(tr("Файл открыт", "File opened"));
}

static void set_demo_snack(const char* message) {
    copy_text(g_demo.snack, sizeof(g_demo.snack), message);
    g_demo.snack_until = pit_get_ticks() + 2200U;
}

static const char* app_name(AppIconId app) {
    switch (app) {
        case ICON_SHOWCASE: return tr("Витрина C_OS", "C_OS Showcase");
        case ICON_BROWSER: return tr("Браузер", "Browser");
        case ICON_FILES: return tr("Файлы", "Files");
        case ICON_MUSIC: return tr("Музыка", "Music Synth");
        case ICON_EDITOR: return tr("Редактор", "Text Editor");
        case ICON_APPCENTER: return tr("Магазин", "App Center");
        case ICON_SETTINGS: return tr("Настройки", "Settings");
        case ICON_TERMINAL: return tr("Терминал", "Terminal");
        case ICON_SYSMON: return tr("Диспетчер задач", "Task Manager");
        default: return "Application";
    }
}

static void draw_files(int x, int y, int w, int h) {
    refresh_files();
    char path[192]; path_for_node(g_files.cwd, path, sizeof(path));
    draw_button(x + 12, y + 10, 70, 34, "↑  Up", false);
    draw_button(x + 90, y + 10, 90, 34, "+  New", true);
    draw_button(x + 188, y + 10, 86, 34, "Delete", false, g_files.selected < 0);
    cos_raylib_ui::draw_text(x + 292, y + 20, path, 14, text_secondary(), cos_gfx::FONT_MEDIUM);

    int list_y = y + 56;
    int row_h = 38;
    int visible = max_i(1, (h - 66) / row_h);
    int max_scroll = max_i(0, g_files.count - visible);
    if (g_files.scroll > max_scroll) g_files.scroll = max_scroll;
    for (int i = 0; i < visible && i + g_files.scroll < g_files.count; ++i) {
        int index = i + g_files.scroll;
        const vfs_node_t* node = vfs_get_node(g_files.entries[index]);
        if (!node) continue;
        int row_y = list_y + i * row_h;
        bool selected = g_files.selected == index;
        cos_raylib_ui::fill_round_rect({x + 10, row_y, w - 20, 34}, 8,
                                 selected ? rgb(g_theme.selection()) : surface());
        cos_raylib_ui::draw_icon(node->type == VFS_TYPE_DIR ? cos_gfx::ICON_FILES : cos_gfx::ICON_EDITOR,
                           x + 20, row_y + 5, 24);
        cos_raylib_ui::draw_text(x + 56, row_y + 10, node->name, 13,
                           selected ? rgb(g_theme.on_selection()) : text_primary(),
                           cos_gfx::FONT_MEDIUM);
        if (node->type == VFS_TYPE_DIR) {
            cos_raylib_ui::draw_text(x + w - 46, row_y + 10, ">", 13, text_secondary());
        } else {
            char bytes[40]; snprintf(bytes, sizeof(bytes), "%u B", node->size);
            int bw = cos_raylib_ui::text_width(bytes, 11);
            cos_raylib_ui::draw_text(x + w - bw - 28, row_y + 11, bytes, 11, text_secondary());
        }
    }
    if (g_files.count == 0) cos_raylib_ui::draw_text(x + 20, list_y + 12,
                                                tr("Папка пуста", "This folder is empty"), 14,
                                                text_secondary());
    (void)h;
}

static void draw_terminal(int x, int y, int w, int h) {
    cos_raylib_ui::fill_rect({x, y, w, h}, 0x191624U, 112);
    int input_h = 38;
    cos_raylib_ui::fill_round_rect({x + 12, y + h - input_h - 10, w - 24, input_h},
                                   4, 0x2A2238U, 196);

    char path[192];
    char prompt[224];
    terminal_prompt_path(path, sizeof(path));
    snprintf(prompt, sizeof(prompt), "user@c_os:%s$ ", path);
    cos_raylib_ui::draw_text(x + 22, y + h - input_h, prompt, 13, accent(), cos_gfx::FONT_MONO);
    int prompt_w = cos_raylib_ui::text_width(prompt, 13, cos_gfx::FONT_MONO);
    int input_x = x + 22 + prompt_w;
    int available_w = w - prompt_w - 54;
    if (available_w < 20) available_w = 20;

    size_t visible_start = g_term.input_cursor;
    while (visible_start > 0) {
        char prefix[192];
        size_t count = g_term.input_cursor - visible_start + 1U;
        if (count >= sizeof(prefix)) count = sizeof(prefix) - 1U;
        memcpy(prefix, g_term.input + visible_start - 1U, count);
        prefix[count] = '\0';
        if (cos_raylib_ui::text_width(prefix, 13, cos_gfx::FONT_MONO) > available_w - 8) break;
        --visible_start;
    }
    size_t visible_end = visible_start;
    while (visible_end < g_term.input_length) {
        char preview[192];
        size_t count = visible_end - visible_start + 1U;
        if (count >= sizeof(preview)) break;
        memcpy(preview, g_term.input + visible_start, count);
        preview[count] = '\0';
        if (cos_raylib_ui::text_width(preview, 13, cos_gfx::FONT_MONO) > available_w) break;
        ++visible_end;
    }
    char visible_input[192];
    size_t visible_count = visible_end - visible_start;
    memcpy(visible_input, g_term.input + visible_start, visible_count);
    visible_input[visible_count] = '\0';
    cos_raylib_ui::draw_text(input_x, y + h - input_h, visible_input, 13, 0xF7F4FCU,
                       cos_gfx::FONT_MONO);
    if ((pit_get_ticks() / 500U) % 2U == 0 &&
        g_term.input_cursor >= visible_start && g_term.input_cursor <= visible_end) {
        char before_cursor[192];
        size_t count = g_term.input_cursor - visible_start;
        memcpy(before_cursor, g_term.input + visible_start, count);
        before_cursor[count] = '\0';
        int cursor_x = input_x + cos_raylib_ui::text_width(before_cursor, 13, cos_gfx::FONT_MONO);
        cos_raylib_ui::fill_rect({cursor_x, y + h - input_h + 1, 1, 18}, 0xF7F4FCU);
    }
    int output_h = h - input_h - 30;
    draw_paragraph(g_term.output, x + 18, y + 16, w - 36, output_h, 12, 0xCBC3D2U,
                   g_term.scroll, cos_gfx::FONT_MONO);
}

static void draw_editor(int x, int y, int w, int h) {
    draw_button(x + 10, y + 8, 88, 32, "Save  Ctrl+S", true);
    draw_button(x + 106, y + 8, 82, 32, "Open demo", false);
    cos_raylib_ui::draw_text(x + 202, y + 18, g_editor.path[0] ? g_editor.path : "untitled.txt",
                       12, text_secondary(), cos_gfx::FONT_MONO);
    if (g_editor.dirty) cos_raylib_ui::draw_circle(x + w - 18, y + 24, 4, accent());

    int area_y = y + 48;
    int area_h = h - 78;
    cos_raylib_ui::fill_round_rect({x + 10, area_y, w - 20, area_h}, 4,
                             g_theme.dark_mode ? 0x211D2AU : 0xFFFFFFFFU);
    cos_raylib_ui::stroke_round_rect({x + 10, area_y, w - 20, area_h}, 4, outline(), 1);
    uint32_t editor_fg = g_theme.dark_mode ? 0xF7F4FCU : 0x111015U;
    int size = 13;
    int line_h = cos_raylib_ui::font_line_height(size, cos_gfx::FONT_MONO);
    int max_lines = max_i(1, (area_h - 22) / line_h);
    int line_number = 1;
    int shown = 0;
    int start = 0;
    for (size_t i = 0; i <= g_editor.length && shown < max_lines; ++i) {
        if (i == g_editor.length || g_editor.buffer[i] == '\n') {
            if (line_number > g_editor.scroll) {
                char line[256];
                size_t count = i - start;
                if (count >= sizeof(line)) count = sizeof(line) - 1;
                memcpy(line, g_editor.buffer + start, count); line[count] = '\0';
                char number[12]; snprintf(number, sizeof(number), "%3d", line_number);
                cos_raylib_ui::draw_text(x + 22, area_y + 12 + shown * line_h, number,
                                   size, g_theme.dark_mode ? 0xA69AB5U : 0x7A7184U,
                                   cos_gfx::FONT_MONO);
                cos_raylib_ui::draw_text(x + 60, area_y + 12 + shown * line_h, line,
                                   size, editor_fg, cos_gfx::FONT_MONO);
                ++shown;
            }
            ++line_number;
            start = (int)i + 1;
        }
    }
    cos_raylib_ui::draw_text(x + 12, y + h - 20, g_editor.status, 11, text_secondary());
    (void)w;
}

static void draw_about_system(int x, int y, int w) {
    const cpu_info_t* cpu = cpu_get_info();
    const vbe_mode_t* mode = vbe_get_mode();
    const int full_w = w - 28;
    const int half_w = (full_w - 10) / 2;
    const int left_x = x + 14;
    const int right_x = left_x + half_w + 10;
    char value[192];

    cos_raylib_ui::draw_text(x + 18, y + 82, tr("Сведения о компьютере", "System information"),
                       15, text_primary(), cos_gfx::FONT_MEDIUM);

    int row_y = y + 106;
    cos_raylib_ui::fill_round_rect({left_x, row_y, full_w, 76}, 7, card());
    cos_raylib_ui::draw_text(left_x + 14, row_y + 10, "CPU", 11,
                       text_secondary(), cos_gfx::FONT_MEDIUM);
    const char* cpu_name = cpu && cpu->brand[0]
        ? cpu->brand : tr("Неизвестный процессор x86", "Unknown x86 processor");
    draw_paragraph(cpu_name, left_x + 14, row_y + 29, full_w - 28, 18, 12,
                   text_primary(), 0, cos_gfx::FONT_MEDIUM);
    snprintf(value, sizeof(value), "%s  ·  family %u / model %u",
             cpu && cpu->vendor[0] ? cpu->vendor : "x86",
             cpu ? cpu->family : 0U, cpu ? cpu->model : 0U);
    cos_raylib_ui::draw_text(left_x + 14, row_y + 52, value, 10, text_secondary());

    row_y += 86;
    cos_raylib_ui::fill_round_rect({left_x, row_y, half_w, 74}, 7, card());
    cos_raylib_ui::draw_text(left_x + 14, row_y + 11, tr("Память", "Memory"), 11,
                       text_secondary(), cos_gfx::FONT_MEDIUM);
    if (g_theme.russian_ui)
        snprintf(value, sizeof(value), "%u МиБ ОЗУ · %u МиБ в куче",
                 memory_get_total_kb() / 1024U,
                 memory_get_used_bytes() / (1024U * 1024U));
    else
        snprintf(value, sizeof(value), "%u MiB RAM · %u MiB heap used",
                 memory_get_total_kb() / 1024U,
                 memory_get_used_bytes() / (1024U * 1024U));
    draw_paragraph(value, left_x + 14, row_y + 34, half_w - 28, 32, 10,
                   text_primary());

    cos_raylib_ui::fill_round_rect({right_x, row_y, half_w, 74}, 7, card());
    cos_raylib_ui::draw_text(right_x + 14, row_y + 11, tr("Экран", "Display"), 11,
                       text_secondary(), cos_gfx::FONT_MEDIUM);
    if (mode) snprintf(value, sizeof(value), "%u × %u · %u bpp",
                       mode->width, mode->height, mode->bpp);
    else copy_text(value, sizeof(value), tr("Недоступен", "Unavailable"));
    cos_raylib_ui::draw_text(right_x + 14, row_y + 35, value, 12, text_primary());

    row_y += 84;
    cos_raylib_ui::fill_round_rect({left_x, row_y, full_w, 76}, 7, card());
    cos_raylib_ui::draw_text(left_x + 14, row_y + 10, tr("Сеть", "Network"), 11,
                       text_secondary(), cos_gfx::FONT_MEDIUM);
    char ip[40];
    if (network_get_ipv4(ip, sizeof(ip)))
        snprintf(value, sizeof(value), "%s · %s", network_status_text(), ip);
    else
        copy_text(value, sizeof(value), network_status_text());
    draw_paragraph(value, left_x + 14, row_y + 31, full_w - 28, 36, 11,
                   text_primary());

    row_y += 86;
    cos_raylib_ui::fill_round_rect({left_x, row_y, full_w, 56}, 7, card());
    cos_raylib_ui::draw_text(left_x + 14, row_y + 9, tr("Система и хранилище", "System and storage"),
                       11, text_secondary(), cos_gfx::FONT_MEDIUM);
#if defined(__x86_64__)
    const char* architecture = "x86_64";
#else
    const char* architecture = "i386";
#endif
    snprintf(value, sizeof(value), "C_OS 1.0 · %s · %s / generation %u",
             architecture, storage_state_string(storage_get_state()), storage_get_generation());
    cos_raylib_ui::draw_text(left_x + 14, row_y + 32, value, 11, text_primary());
}

static void draw_settings(int x, int y, int w, int h) {
    cos_raylib_ui::draw_text(x + 16, y + 8, tr("Настройки C_OS", "C_OS Settings"), 20,
                       text_primary(), cos_gfx::FONT_MEDIUM);
    draw_button(x + 14, y + 38, 130, 30, tr("Внешний вид", "Appearance"),
                false, !g_settings_about);
    draw_button(x + 152, y + 38, 140, 30, tr("О системе", "About system"),
                false, g_settings_about);

    if (g_settings_about) {
        draw_about_system(x, y, w);
        return;
    }

    int cy = y + 82;
    const int row_h = 58;
    const char* mode = g_theme.dark_mode ? tr("Включена", "On") : tr("Выключена", "Off");
    const char* language = g_theme.russian_ui ? "Русский" : "English";
    const char* wallpaper_names[5] = {"C_OS Prism", "Pink Orbit", "Violet Lift", "C_OS Orbit", "C_OS Gradient"};
    const char* accent_names[ACCENT_COUNT] = {
        "Prism", "Fuchsia", "Lavender", "Cobalt", "Coral", "Crimson", "Gold", "Graphite", "Cyan"
    };
    const char* lines[4];
    char dark_line[128], accent_line[128], wp_line[128], lang_line[128];
    snprintf(dark_line, sizeof(dark_line), "%s  ·  %s", tr("Тёмная тема", "Dark theme"), mode);
    snprintf(accent_line, sizeof(accent_line), "%s  ·  %s", tr("Цвет системы", "System accent"), accent_names[g_theme.accent_idx]);
    snprintf(wp_line, sizeof(wp_line), "%s  ·  %s", tr("Обои", "Wallpaper"), wallpaper_names[g_theme.wallpaper_idx % 5]);
    snprintf(lang_line, sizeof(lang_line), "%s  ·  %s", tr("Язык оболочки", "Interface language"), language);
    lines[0] = dark_line; lines[1] = accent_line; lines[2] = wp_line; lines[3] = lang_line;
    for (int i = 0; i < 4; ++i) {
        cos_raylib_ui::fill_round_rect({x + 14, cy + i * row_h, w - 28, 48}, 5, card());
        cos_raylib_ui::draw_text(x + 28, cy + i * row_h + 16, lines[i], 14, text_primary());
        cos_raylib_ui::draw_text(x + w - 52, cy + i * row_h + 14, ">", 18, accent(), cos_gfx::FONT_MEDIUM);
    }
    cy += 4 * row_h + 14;
    cos_raylib_ui::draw_text(x + 18, cy, tr("Звук", "Sound"), 15, text_primary(), cos_gfx::FONT_MEDIUM);
    const char* mute = speaker_is_muted() ? tr("Выкл.", "Muted") : tr("Вкл.", "On");
    char volume[96]; snprintf(volume, sizeof(volume), "%s  ·  %d%%", mute, speaker_get_volume());
    draw_button(x + 14, cy + 26, 180, 42, volume, false);
    const char* note = tr("Щелкните по строкам выше, чтобы изменить параметры.",
                          "Click a row above to change its setting.");
    cos_raylib_ui::draw_text(x + 18, min_i(y + h - 30, cy + 86), note, 12, text_secondary());
}

static void draw_music(int x, int y, int w, int h) {
    cos_raylib_ui::draw_text(x + 16, y + 12, tr("Музыкальный синтезатор", "Music Synth"), 20,
                       text_primary(), cos_gfx::FONT_MEDIUM);
    cos_raylib_ui::draw_text(x + 18, y + 46, tr("Нажмите на клавишу, чтобы сыграть ноту.",
                                          "Tap a key to play a note."), 13, text_secondary());
    static const char* names[8] = {"C", "D", "E", "F", "G", "A", "B", "C5"};
    static const uint32_t colors[8] = {
        0xE6DBCBU, 0xFFFCF8U, 0xFFFCF8U, 0xE6DBCBU,
        0xFFFCF8U, 0xFFFCF8U, 0xE6DBCBU, 0xFFFCF8U
    };
    int gap = 6;
    int key_w = (w - 36 - gap * 7) / 8;
    int key_y = y + 102;
    for (int i = 0; i < 8; ++i) {
        int xx = x + 18 + i * (key_w + gap);
        cos_raylib_ui::fill_round_rect({xx, key_y, key_w, 128}, 5,
                                  g_music.playing && g_music.frequency == (uint32_t)(261 + i * 38)
                                      ? rgb(g_theme.accent_tint()) : colors[i]);
        cos_raylib_ui::stroke_round_rect({xx, key_y, key_w, 128}, 5, outline(), 1);
        draw_text_center(xx, key_y + 80, key_w, 32, names[i], 14, text_primary(), cos_gfx::FONT_MEDIUM);
    }
    draw_button(x + 18, key_y + 150, 90, 38, tr("Остановить", "Stop"), false);
    char volume[48]; snprintf(volume, sizeof(volume), "%d%%", speaker_get_volume());
    draw_button(x + 118, key_y + 150, 74, 38, "−", false);
    draw_button(x + 198, key_y + 150, 74, 38, "+", false);
    cos_raylib_ui::draw_text(x + 284, key_y + 164, volume, 13, text_secondary());
    (void)h;
}

static void draw_showcase(int x, int y, int w, int h) {
    cos_raylib_ui::fill_rect({x, y, w, h}, surface(), 128);
    cos_raylib_ui::fill_rect({x, y, w, 50}, card(), 224);
    cos_raylib_ui::fill_rect({x, y + 48, w, 2}, accent());
    cos_raylib_ui::draw_text(x + 18, y + 16, tr("C_OS  /  СИСТЕМНЫЙ СТИЛЬ", "C_OS  /  SYSTEM CHARACTER"), 16,
                       text_primary(), cos_gfx::FONT_MEDIUM);

    cos_raylib_ui::fill_rect({x + 18, y + 66, w - 36, 96}, card_high());
    cos_raylib_ui::fill_rect({x + 18, y + 66, 4, 96}, accent());
    cos_raylib_ui::draw_text(x + 34, y + 82, tr("Своя система. Понятная среда.", "A system of our own. A workspace that feels familiar."), 19,
                       text_primary(), cos_gfx::FONT_MEDIUM);
    cos_raylib_ui::draw_text(x + 34, y + 116, tr("Нативная графика, ясная навигация, никаких чужих шаблонов.",
                                            "Native graphics, clear navigation, no borrowed visual template."),
                       13, text_secondary());

    draw_chip(x + 20, y + 178, 96, 30, tr("Система", "System"), g_demo.chips[0]);
    draw_chip(x + 126, y + 178, 98, 30, tr("Окна", "Windows"), g_demo.chips[1]);
    draw_chip(x + 234, y + 178, 82, 30, tr("Задачи", "Tasks"), g_demo.chips[2]);
    cos_raylib_ui::draw_text(x + 20, y + 222, tr("Элементы рабочего стола", "Workspace controls"), 14,
                       text_primary(), cos_gfx::FONT_MEDIUM);
    draw_button(x + 18, y + 248, 136, 40, tr("Уведомления", "Notifications"),
                g_demo.notifications, g_demo.notifications);
    draw_button(x + 164, y + 248, 142, 40, tr("Показать окно", "Show dialog"), false);
    draw_button(x + 316, y + 248, 136, 40, tr("Открыть настройки", "Open Settings"), false);

    cos_raylib_ui::draw_text(x + 20, y + 310, tr("Состояние задачи", "Task status"), 13, text_secondary());
    cos_raylib_ui::fill_rect({x + 20, y + 334, max_i(100, w - 120), 8}, rgb(g_theme.accent_tint()));
    int progress_w = (max_i(100, w - 120) * g_demo.progress) / 100;
    cos_raylib_ui::fill_rect({x + 20, y + 334, progress_w, 8}, accent());
    char pct[16]; snprintf(pct, sizeof(pct), "%d%%", g_demo.progress);
    cos_raylib_ui::draw_text(x + w - 76, y + 330, pct, 13, text_primary(), cos_gfx::FONT_MEDIUM);
    draw_button(x + 20, y + 360, 114, 38, "− 10%", false);
    draw_button(x + 144, y + 360, 114, 38, "+ 10%", false);
    draw_button(x + 268, y + 360, 130, 38, tr("Показать заметку", "Show notice"), false);

    if (g_demo.dialog) {
        int dw = min_i(360, w - 36);
        int dx = x + (w - dw) / 2;
        int dy = y + max_i(36, (h - 220) / 2);
        cos_raylib_ui::fill_rect({x, y, w, h}, 0x66000000U, 120);
        cos_raylib_ui::fill_round_rect({dx, dy, dw, 220}, 6, surface());
        cos_raylib_ui::fill_rect({dx, dy, dw, 4}, accent());
        cos_raylib_ui::stroke_round_rect({dx, dy, dw, 220}, 6, outline(), 1);
        cos_raylib_ui::draw_text(dx + 22, dy + 22, tr("Подтверждение", "Confirmation"), 18,
                           text_primary(), cos_gfx::FONT_MEDIUM);
        draw_paragraph(tr("Это окно отрисовано C_OS через Raylib в кадровый буфер.",
                          "This window is rendered by C_OS through Raylib into the framebuffer."),
                       dx + 22, dy + 64, dw - 44, 80, 14, text_secondary());
        draw_button(dx + dw - 112, dy + 160, 88, 38, tr("Готово", "Done"), true);
    }
    if (g_demo.snack[0] && pit_get_ticks() < g_demo.snack_until) {
        int sw = min_i(360, w - 32);
        int sx = x + (w - sw) / 2;
        int sy = y + h - 58;
        uint32_t notice_bg = g_theme.dark_mode ? 0xFF302A38U : 0xFFFFFFFFU;
        uint32_t notice_fg = g_theme.dark_mode ? 0xFFF7F4FCU : 0xFF111015U;
        cos_raylib_ui::fill_rect({sx, sy, sw, 42}, notice_bg);
        cos_raylib_ui::fill_rect({sx, sy, 4, 42}, accent());
        cos_raylib_ui::draw_text(sx + 16, sy + 14, g_demo.snack, 13, notice_fg);
    }
}

static uint32_t make_game_seed(uint32_t salt) {
    uint32_t seed = pit_get_ticks() ^ salt;
    return seed ? seed : 0xC05A2026U;
}

static const char* game_title(StoreGame game) {
    switch (game) {
        case STORE_GAME_MINESWEEPER: return tr("Сапёр", "Minesweeper");
        case STORE_GAME_2048: return "2048";
        case STORE_GAME_TICTACTOE: return tr("Крестики-нолики", "Tic-Tac-Toe");
        default: return tr("Игра", "Game");
    }
}

static const char* game_summary(StoreGame game) {
    switch (game) {
        case STORE_GAME_MINESWEEPER:
            return tr("Открой безопасные клетки и не попади на мину.",
                      "Reveal safe cells and avoid the hidden mines.");
        case STORE_GAME_2048:
            return tr("Соединяй плитки и набери 2048.",
                      "Merge tiles and build your way to 2048.");
        case STORE_GAME_TICTACTOE:
            return tr("Сыграй против компьютера.", "Play against the computer.");
        default: return "";
    }
}

static void reset_store_game() {
    if (g_game_hub.selected_game == STORE_GAME_MINESWEEPER) {
        for (int i = 0; i < 81; ++i) {
            g_game_hub.mines_revealed[i] = 0;
            g_game_hub.mines_flagged[i] = 0;
        }
        g_game_hub.mines_seed = make_game_seed(0x51A9U);
        g_game_hub.mines_safe_revealed = 0;
        g_game_hub.mines_flag_count = 0;
        g_game_hub.mines_first_reveal = true;
        g_game_hub.mines_lost = false;
        g_game_hub.mines_won = false;
        g_game_hub.mines_flag_mode = false;
    } else if (g_game_hub.selected_game == STORE_GAME_2048) {
        cos_2048_reset(&g_game_hub.game_2048, make_game_seed(0x2048U));
    } else if (g_game_hub.selected_game == STORE_GAME_TICTACTOE) {
        cos_tictactoe_reset(&g_game_hub.game_tictactoe);
    }
}

static void open_store_game(StoreGame game) {
    if (game < STORE_GAME_MINESWEEPER || game >= STORE_GAME_COUNT) return;
    g_game_hub.selected_game = game;
    g_game_hub.view = STORE_VIEW_GAME;
    reset_store_game();
}

static int mines_is_mine(int cell) {
    return cos_ran_minesweeper_is_mine((int64_t)g_game_hub.mines_seed, cell) != 0;
}

static int mines_adjacent_count(int cell) {
    return (int)cos_ran_minesweeper_adjacent_mines(
        (int64_t)g_game_hub.mines_seed, cell);
}

static void mines_toggle_flag(int cell) {
    if (cell < 0 || cell >= 81 || g_game_hub.mines_lost || g_game_hub.mines_won ||
        g_game_hub.mines_revealed[cell]) return;
    if (g_game_hub.mines_flagged[cell]) {
        g_game_hub.mines_flagged[cell] = 0;
        --g_game_hub.mines_flag_count;
    } else if (g_game_hub.mines_flag_count < 10) {
        g_game_hub.mines_flagged[cell] = 1;
        ++g_game_hub.mines_flag_count;
    }
}

static void mines_reveal(int cell) {
    if (cell < 0 || cell >= 81 || g_game_hub.mines_lost || g_game_hub.mines_won ||
        g_game_hub.mines_revealed[cell] || g_game_hub.mines_flagged[cell]) return;
    if (g_game_hub.mines_first_reveal) {
        /* Keep the first open forgiving without changing the ten-mine count. */
        for (int attempt = 0; attempt < 256 && mines_is_mine(cell); ++attempt)
            g_game_hub.mines_seed += 0x9E3779B9U;
        g_game_hub.mines_first_reveal = false;
    }
    if (mines_is_mine(cell)) {
        g_game_hub.mines_revealed[cell] = 1;
        g_game_hub.mines_lost = true;
        return;
    }

    int queue[81];
    int read_index = 0;
    int write_index = 0;
    g_game_hub.mines_revealed[cell] = 1;
    ++g_game_hub.mines_safe_revealed;
    queue[write_index++] = cell;
    while (read_index < write_index) {
        const int current = queue[read_index++];
        if (mines_adjacent_count(current) != 0) continue;
        const int row = current / 9;
        const int column = current % 9;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const int next_row = row + dy;
                const int next_column = column + dx;
                if (next_row < 0 || next_row >= 9 || next_column < 0 || next_column >= 9)
                    continue;
                const int next = next_row * 9 + next_column;
                if (g_game_hub.mines_revealed[next] || g_game_hub.mines_flagged[next] ||
                    mines_is_mine(next)) continue;
                g_game_hub.mines_revealed[next] = 1;
                ++g_game_hub.mines_safe_revealed;
                if (mines_adjacent_count(next) == 0 && write_index < 81)
                    queue[write_index++] = next;
            }
        }
    }
    if (g_game_hub.mines_safe_revealed >= 71) g_game_hub.mines_won = true;
}

static void game_card_rect(int x, int y, int width, int height, int index,
                           int* x_out, int* y_out, int* w_out, int* h_out) {
    const int columns = width >= 500 ? 2 : 1;
    const bool compact = height < 340 || width < 500;
    const int gap = 12;
    const int cell_w = (width - 36 - gap * (columns - 1)) / columns;
    const int cell_h = compact ? (columns == 2 ? 56 : 38)
                               : (columns == 2 ? 88 : 74);
    const int pitch_y = compact ? (columns == 2 ? 60 : 42)
                                : (columns == 2 ? 100 : 78);
    const int start_y = compact ? 84 : 102;
    const int column = index % columns;
    const int row = index / columns;
    if (x_out) *x_out = x + 18 + column * (cell_w + gap);
    if (y_out) *y_out = y + start_y + row * pitch_y;
    if (w_out) *w_out = cell_w;
    if (h_out) *h_out = cell_h;
}

static void draw_game_badge(StoreGame game, int x, int y, int size) {
    const uint32_t backgrounds[STORE_GAME_COUNT] = {0x624A7BU, 0x9C72CFU, 0x47788AU};
    cos_raylib_ui::fill_round_rect({x, y, size, size}, max_i(4, size / 6), backgrounds[game]);
    const int center = size / 2;
    if (game == STORE_GAME_MINESWEEPER) {
        const int ray = size * 17 / 48;
        cos_raylib_ui::draw_circle(x + center, y + center, max_i(3, size / 5), 0x1E1A27U);
        for (int i = 0; i < 9; ++i) {
            const int dx = (i % 3 - 1) * ray;
            const int dy = (i / 3 - 1) * ray;
            if (dx || dy) cos_raylib_ui::draw_line(x + center, y + center,
                                                    x + center + dx, y + center + dy,
                                                    0x1E1A27U, 2);
        }
        cos_raylib_ui::draw_circle(x + center - size / 12, y + center - size / 12,
                                   max_i(2, size / 16), 0xFFF7FFU);
    } else if (game == STORE_GAME_2048) {
        draw_text_center(x + 1, y + 1, size - 2, size - 2, "2048",
                         size >= 40 ? 10 : 6, 0xFFFFFFU, cos_gfx::FONT_MEDIUM);
    } else {
        cos_raylib_ui::draw_text(x + size / 7, y + size / 9, "X",
                                 size >= 40 ? 17 : 10, 0xFFFFFFU, cos_gfx::FONT_MEDIUM);
        const int outer = max_i(4, size / 6);
        cos_raylib_ui::draw_circle(x + size * 2 / 3, y + size * 2 / 3,
                                   outer, 0xD7F2FFU);
        cos_raylib_ui::draw_circle(x + size * 2 / 3, y + size * 2 / 3,
                                   max_i(2, outer - 4), backgrounds[game]);
    }
}

static void draw_game_catalog(int x, int y, int width, int height) {
    const bool compact = height < 340 || width < 500;
    if (!compact) {
        cos_raylib_ui::draw_text(x + 18, y + 82,
            tr("Выберите игру — откройте карточку.", "Choose a game by selecting its card."),
            10, text_secondary());
    }
    for (int i = 0; i < STORE_GAME_COUNT; ++i) {
        int card_x, card_y, card_w, card_h;
        game_card_rect(x, y, width, height, i, &card_x, &card_y, &card_w, &card_h);
        cos_raylib_ui::fill_round_rect({card_x, card_y, card_w, card_h}, 8, card());
        cos_raylib_ui::stroke_round_rect({card_x, card_y, card_w, card_h}, 8, outline(), 1);
        const int badge_size = compact ? min_i(48, card_h - 10) : 48;
        const int badge_x = card_x + 12;
        const int badge_y = card_y + (card_h - badge_size) / 2;
        draw_game_badge((StoreGame)i, badge_x, badge_y, badge_size);
        const int label_x = badge_x + badge_size + 12;
        if (compact) {
            const int title_size = card_h < 48 ? 11 : 13;
            cos_raylib_ui::draw_text(label_x, card_y + (card_h - title_size) / 2,
                                    game_title((StoreGame)i), title_size,
                                    text_primary(), cos_gfx::FONT_MEDIUM);
        } else {
            cos_raylib_ui::draw_text(label_x, card_y + 15, game_title((StoreGame)i),
                                    15, text_primary(), cos_gfx::FONT_MEDIUM);
            draw_paragraph(game_summary((StoreGame)i), label_x, card_y + 42,
                           card_w - (label_x - card_x) - 16, card_h - 44,
                           9, text_secondary());
            cos_raylib_ui::draw_text(card_x + card_w - 27, card_y + card_h / 2 - 9,
                                    ">", 18, accent(), cos_gfx::FONT_MEDIUM);
        }
    }
}

static void draw_store_tabs(int x, int y, StoreView active) {
    draw_button(x + 14, y + 44, 132, 32, tr("Приложения", "Apps"),
                active == STORE_VIEW_APPS, active == STORE_VIEW_APPS);
    draw_button(x + 154, y + 44, 104, 32, tr("Игры", "Games"),
                active == STORE_VIEW_GAMES, active == STORE_VIEW_GAMES);
}

static void game_navigation(int x, int y, int width, const char* title) {
    draw_button(x + 14, y + 8, 90, 32, tr("Игры", "Games"));
    const int title_x = x + 116;
    const int title_right = x + width - 122;
    const int title_width = title_right - title_x;
    int title_size = 16;
    while (title_size > 8 &&
           cos_raylib_ui::text_width(title, title_size, cos_gfx::FONT_MEDIUM) > title_width)
        --title_size;
    if (title_width > 0 &&
        cos_raylib_ui::text_width(title, title_size, cos_gfx::FONT_MEDIUM) <= title_width)
        cos_raylib_ui::draw_text(title_x, y + (40 - title_size) / 2, title,
                                 title_size, text_primary(), cos_gfx::FONT_MEDIUM);
    draw_button(x + width - 110, y + 8, 96, 32, tr("Сначала", "Restart"), true);
}

static uint32_t tile_2048_color(uint16_t value) {
    switch (value) {
        case 2: return 0xEEE4DAU;
        case 4: return 0xEDE0C8U;
        case 8: return 0xF2B179U;
        case 16: return 0xF59563U;
        case 32: return 0xF67C5FU;
        case 64: return 0xF65E3BU;
        case 128: return 0xEDCF72U;
        case 256: return 0xEDCC61U;
        case 512: return 0xEDC850U;
        case 1024: return 0xEDC53FU;
        default: return 0xEDC22EU;
    }
}

static void game_2048_geometry(int x, int y, int width, int height,
                               int* board_x, int* board_y, int* cell_size, int* gap_out) {
    int limit = min_i(width - 36, height - 112);
    if (limit > 360) limit = 360;
    const int gap = 6;
    int cell = (limit - gap * 3) / 4;
    if (cell < 24) cell = 24;
    const int size = cell * 4 + gap * 3;
    int bx = x + (width - size) / 2;
    int by = y + 92;
    if (by + size > y + height - 6) by = y + height - size - 6;
    if (board_x) *board_x = bx;
    if (board_y) *board_y = by;
    if (cell_size) *cell_size = cell;
    if (gap_out) *gap_out = gap;
}

static void draw_2048(int x, int y, int width, int height) {
    game_navigation(x, y, width, tr("2048", "2048"));
    char score[48];
    snprintf(score, sizeof(score), tr("Очки: %u", "Score: %u"),
             g_game_hub.game_2048.score);
    cos_raylib_ui::draw_text(x + 18, y + 50, score, 11, text_primary(), cos_gfx::FONT_MEDIUM);
    const char* hint = g_game_hub.game_2048.won
        ? tr("2048 достигнуто! Можно продолжать.", "2048 reached! Keep playing if you like.")
        : (g_game_hub.game_2048.game_over
            ? tr("Ходов больше нет — нажми «Сначала».", "No moves left — choose Restart.")
            : tr("Стрелки — двигать плитки · R — новая игра",
                  "Arrow keys move tiles · R starts a new game"));
    cos_raylib_ui::draw_text(x + 18, y + 69, hint, 10, text_secondary());

    int bx, by, cell, gap;
    game_2048_geometry(x, y, width, height, &bx, &by, &cell, &gap);
    cos_raylib_ui::fill_round_rect({bx - 8, by - 8, cell * 4 + gap * 3 + 16,
                                    cell * 4 + gap * 3 + 16}, 9, 0x776A5FU);
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            const int index = row * 4 + column;
            const int cx = bx + column * (cell + gap);
            const int cy = by + row * (cell + gap);
            const uint16_t value = g_game_hub.game_2048.tiles[index];
            const uint32_t background = value ? tile_2048_color(value) : 0x9C9186U;
            cos_raylib_ui::fill_round_rect({cx, cy, cell, cell}, 5, background);
            if (value) {
                char label[8];
                snprintf(label, sizeof(label), "%u", (unsigned)value);
                const int font_size = value >= 1024U ? 14 : (value >= 128U ? 17 : 21);
                const uint32_t foreground = value <= 4U ? 0x5C534AU : 0xFFFFFFU;
                draw_text_center(cx, cy, cell, cell, label, font_size,
                                 foreground, cos_gfx::FONT_MEDIUM);
            }
        }
    }
}

static void tictactoe_geometry(int x, int y, int width, int height,
                               int* board_x, int* board_y, int* cell_size, int* gap_out) {
    int limit = min_i(width - 64, height - 126);
    if (limit > 330) limit = 330;
    const int gap = 6;
    int cell = (limit - gap * 2) / 3;
    if (cell < 32) cell = 32;
    const int size = cell * 3 + gap * 2;
    int bx = x + (width - size) / 2;
    int by = y + 88;
    if (by + size > y + height - 6) by = y + height - size - 6;
    if (board_x) *board_x = bx;
    if (board_y) *board_y = by;
    if (cell_size) *cell_size = cell;
    if (gap_out) *gap_out = gap;
}

static void draw_tictactoe(int x, int y, int width, int height) {
    game_navigation(x, y, width, tr("Крестики-нолики", "Tic-Tac-Toe"));
    const char* status = tr("Твой ход — X. Компьютер играет O.",
                            "Your turn is X; the computer plays O.");
    if (g_game_hub.game_tictactoe.status == COS_TICTACTOE_PLAYER_WON)
        status = tr("Ты выиграл! Нажми «Сначала» для повтора.",
                    "You win! Choose Restart to play again.");
    else if (g_game_hub.game_tictactoe.status == COS_TICTACTOE_COMPUTER_WON)
        status = tr("Компьютер выиграл. Попробуй ещё раз.",
                    "The computer won. Try again.");
    else if (g_game_hub.game_tictactoe.status == COS_TICTACTOE_DRAW)
        status = tr("Ничья. Можно сыграть ещё раз.", "Draw. Start another round.");
    cos_raylib_ui::draw_text(x + 18, y + 53, status, 10, text_secondary());

    int bx, by, cell, gap;
    tictactoe_geometry(x, y, width, height, &bx, &by, &cell, &gap);
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 3; ++column) {
            const int index = row * 3 + column;
            const int cx = bx + column * (cell + gap);
            const int cy = by + row * (cell + gap);
            cos_raylib_ui::fill_round_rect({cx, cy, cell, cell}, 7, card());
            cos_raylib_ui::stroke_round_rect({cx, cy, cell, cell}, 7, outline(), 1);
            if (g_game_hub.game_tictactoe.cells[index] == 1) {
                const int inset = cell / 4;
                cos_raylib_ui::draw_line(cx + inset, cy + inset, cx + cell - inset,
                                         cy + cell - inset, accent(), 5);
                cos_raylib_ui::draw_line(cx + cell - inset, cy + inset, cx + inset,
                                         cy + cell - inset, accent(), 5);
            } else if (g_game_hub.game_tictactoe.cells[index] == 2) {
                cos_raylib_ui::draw_circle(cx + cell / 2, cy + cell / 2,
                                           cell / 3, 0x5AB6C9U);
                cos_raylib_ui::draw_circle(cx + cell / 2, cy + cell / 2,
                                           cell / 3 - 5, card());
            }
        }
    }
}

static void mines_board_geometry(int x, int y, int width, int height,
                                 int* board_x, int* board_y, int* cell_size) {
    int cell = min_i((width - 32) / 9, (height - 120) / 9);
    if (cell < 12) cell = 12;
    const int size = cell * 9;
    int bx = x + (width - size) / 2;
    int by = y + 92;
    if (by + size > y + height - 5) by = y + height - size - 5;
    if (board_x) *board_x = bx;
    if (board_y) *board_y = by;
    if (cell_size) *cell_size = cell;
}

static void draw_minesweeper(int x, int y, int width, int height) {
    game_navigation(x, y, width, game_title(STORE_GAME_MINESWEEPER));
    char flags[64];
    snprintf(flags, sizeof(flags), tr("Метки: %d / 10", "Flags: %d / 10"),
             g_game_hub.mines_flag_count);
    draw_button(x + 14, y + 47, 126, 28,
                g_game_hub.mines_flag_mode
                    ? tr("Метки: вкл.", "Flags: on")
                    : tr("Метки: выкл.", "Flags: off"),
                g_game_hub.mines_flag_mode, g_game_hub.mines_flag_mode);
    cos_raylib_ui::draw_text(x + 152, y + 53, flags, 11, text_secondary());
    const char* status = tr("Нажимай клетки. Первая открытая клетка безопасна.",
                            "Click cells. Your first reveal is always safe.");
    const char* compact_status = tr("Первый ход безопасен.", "First reveal is safe.");
    if (g_game_hub.mines_lost) {
        status = tr("Мина! Нажми «Сначала», чтобы начать заново.",
                    "Mine hit! Choose Restart to try again.");
        compact_status = tr("Мина! Перезапусти игру.", "Mine hit! Restart to retry.");
    } else if (g_game_hub.mines_won) {
        status = tr("Поле очищено! Отличная работа.", "Board cleared! Nice work.");
        compact_status = tr("Поле очищено!", "Board cleared!");
    }
    if (width < 520)
        cos_raylib_ui::draw_text(x + 18, y + 76, compact_status, 8, text_secondary());
    else
        cos_raylib_ui::draw_text(x + 152, y + 72, status, 9, text_secondary());

    int bx, by, cell;
    mines_board_geometry(x, y, width, height, &bx, &by, &cell);
    static const uint32_t number_colors[9] = {
        0x000000U, 0x306AC6U, 0x3E8A50U, 0xC14942U, 0x5940A6U,
        0xA35327U, 0x347F88U, 0x6C4252U, 0x41414AU
    };
    for (int row = 0; row < 9; ++row) {
        for (int column = 0; column < 9; ++column) {
            const int index = row * 9 + column;
            const int cx = bx + column * cell;
            const int cy = by + row * cell;
            const bool revealed = g_game_hub.mines_revealed[index] != 0;
            const bool flagged = g_game_hub.mines_flagged[index] != 0;
            const uint32_t background = revealed ? surface() : card_high();
            cos_raylib_ui::fill_round_rect({cx + 1, cy + 1, cell - 2, cell - 2}, 3,
                                            background);
            if (revealed && mines_is_mine(index)) {
                cos_raylib_ui::draw_circle(cx + cell / 2, cy + cell / 2,
                                           max_i(3, cell / 4), 0xD84F5FU);
            } else if (flagged) {
                draw_text_center(cx, cy, cell, cell, "F", 12, 0xD84F5FU,
                                 cos_gfx::FONT_MEDIUM);
            } else if (revealed) {
                const int adjacent = mines_adjacent_count(index);
                if (adjacent > 0) {
                    char number[2] = {(char)('0' + adjacent), '\0'};
                    draw_text_center(cx, cy, cell, cell, number, 12,
                                     number_colors[adjacent], cos_gfx::FONT_MEDIUM);
                }
            }
        }
    }
}

static void draw_store_game(int x, int y, int width, int height) {
    switch (g_game_hub.selected_game) {
        case STORE_GAME_MINESWEEPER:
            draw_minesweeper(x, y, width, height);
            break;
        case STORE_GAME_2048:
            draw_2048(x, y, width, height);
            break;
        case STORE_GAME_TICTACTOE:
            draw_tictactoe(x, y, width, height);
            break;
        default:
            g_game_hub.view = STORE_VIEW_GAMES;
            break;
    }
}

static void draw_store(int x, int y, int width, int height) {
    if (g_game_hub.view == STORE_VIEW_GAME) {
        draw_store_game(x, y, width, height);
        return;
    }

    cos_raylib_ui::draw_text(x + 16, y + 14, tr("Каталог приложений", "App Center"), 21,
                             text_primary(), cos_gfx::FONT_MEDIUM);
    draw_store_tabs(x, y, g_game_hub.view);
    if (g_game_hub.view == STORE_VIEW_GAMES) {
        draw_game_catalog(x, y, width, height);
        return;
    }

    cos_raylib_ui::draw_text(x + 18, y + 82,
        tr("Встроенные приложения C_OS", "Built-in C_OS applications"),
        10, text_secondary());
    static const AppIconId ids[8] = {ICON_SHOWCASE, ICON_BROWSER, ICON_FILES, ICON_MUSIC,
                                     ICON_EDITOR, ICON_SETTINGS, ICON_TERMINAL, ICON_SYSMON};
    const int columns = width > 620 ? 2 : 1;
    const int cell_w = (width - 42 - (columns - 1) * 12) / columns;
    for (int i = 0; i < 8; ++i) {
        const int column = i % columns;
        const int row = i / columns;
        const int xx = x + 14 + column * (cell_w + 12);
        const int yy = y + 100 + row * 58;
        cos_raylib_ui::fill_round_rect({xx, yy, cell_w, 50}, 6, card());
        cos_raylib_ui::draw_icon((cos_gfx::IconId)(ids[i] + 1), xx + 10, yy + 9, 32);
        cos_raylib_ui::draw_text(xx + 52, yy + 7, app_name(ids[i]), 13,
                                 text_primary(), cos_gfx::FONT_MEDIUM);
        cos_raylib_ui::draw_text(xx + 52, yy + 28, tr("Запустить", "Launch"), 11,
                                 text_secondary());
        cos_raylib_ui::draw_text(xx + cell_w - 30, yy + 16, ">", 18,
                                 accent(), cos_gfx::FONT_MEDIUM);
    }
}

static void draw_monitor(int x, int y, int w, int h) {
    const cpu_info_t* cpu = cpu_get_info();
    char value[192];
    cos_raylib_ui::draw_text(x + 16, y + 12, tr("Диспетчер задач", "Task Manager"), 21,
                       text_primary(), cos_gfx::FONT_MEDIUM);
    cos_raylib_ui::draw_text(x + 18, y + 36,
                       tr("Приложения и песочница CPL3", "Apps and the CPL3 sandbox"),
                       10, text_secondary());

    int row_y = y + 58;
    int box_w = (w - 44) / 2;
    cos_raylib_ui::fill_round_rect({x + 14, row_y, box_w, 86}, 6, card());
    cos_raylib_ui::draw_text(x + 28, row_y + 14, "CPU", 12, text_secondary(), cos_gfx::FONT_MEDIUM);
    copy_text(value, sizeof(value), cpu && cpu->brand[0] ? cpu->brand : "Unknown x86 CPU");
    draw_paragraph(value, x + 28, row_y + 38, box_w - 30, 38, 13, text_primary());

    cos_raylib_ui::fill_round_rect({x + 24 + box_w, row_y, box_w, 86}, 6, card());
    cos_raylib_ui::draw_text(x + 38 + box_w, row_y + 14, tr("Память", "Memory"), 12,
                       text_secondary(), cos_gfx::FONT_MEDIUM);
    uint32_t total = memory_get_total_kb();
    uint32_t used = memory_get_used_bytes() / 1024U;
    snprintf(value, sizeof(value), "%u MiB total · %u MiB used",
             total / 1024U, used / 1024U);
    cos_raylib_ui::draw_text(x + 38 + box_w, row_y + 42, value, 13, text_primary());
    cos_raylib_ui::fill_round_rect({x + 38 + box_w, row_y + 65, box_w - 28, 7}, 4,
                              rgb(g_theme.accent_tint()));
    if (total) {
        int filled = (int)(((uint64_t)used * (uint64_t)(box_w - 28)) / total);
        cos_raylib_ui::fill_round_rect({x + 38 + box_w, row_y + 65,
                                  min_i(box_w - 28, filled), 7}, 4, accent());
    }

    row_y += 96;
    cos_raylib_ui::fill_round_rect({x + 14, row_y, box_w, 64}, 6, card());
    cos_raylib_ui::draw_text(x + 28, row_y + 10, tr("Сеть", "Network"), 11,
                       text_secondary(), cos_gfx::FONT_MEDIUM);
    char ip[40];
    if (network_get_ipv4(ip, sizeof(ip))) snprintf(value, sizeof(value), "%s · %s", ip, network_status_text());
    else copy_text(value, sizeof(value), network_status_text());
    cos_raylib_ui::draw_text(x + 28, row_y + 34, value, 10, text_primary());

    cos_raylib_ui::fill_round_rect({x + 24 + box_w, row_y, box_w, 64}, 6, card());
    cos_raylib_ui::draw_text(x + 38 + box_w, row_y + 10, "ATA / C_OSFS", 11,
                       text_secondary(), cos_gfx::FONT_MEDIUM);
    snprintf(value, sizeof(value), "%s · gen %u",
             storage_state_string(storage_get_state()), storage_get_generation());
    cos_raylib_ui::draw_text(x + 38 + box_w, row_y + 34, value, 10, text_primary());

    row_y += 72;
    process_result_t last;
    process_get_last_result(&last);
    const char* sandbox_state = process_is_running() ? "CPL3 running · Ctrl+Alt+K cancels" :
        (last.reason == PROCESS_STOP_NOT_STARTED ? "CPL3 ready · 5 s watchdog · Ctrl+Alt+K cancels" :
         last.reason == PROCESS_STOP_CANCELLED ? "Last CPL3 task: cancelled" :
         last.reason == PROCESS_STOP_TIMED_OUT ? "Last CPL3 task: timed out safely" :
         last.reason == PROCESS_STOP_FAULTED ? "Last CPL3 task: isolated fault" :
         last.reason == PROCESS_STOP_EXITED ? "Last CPL3 task: exited" :
         "Last CPL3 task: setup failed");
    cos_raylib_ui::fill_round_rect({x + 14, row_y, w - 28, 42}, 6,
                             rgb(g_theme.accent_tint()));
    cos_raylib_ui::draw_text(x + 26, row_y + 13, sandbox_state, 11,
                       rgb(g_theme.on_accent_tint()), cos_gfx::FONT_MEDIUM);

    const int tasks_y = row_y + 50;
    cos_raylib_ui::draw_text(x + 16, tasks_y, tr("Открытые окна", "Open windows"), 12,
                       text_primary(), cos_gfx::FONT_MEDIUM);
    DesktopTaskInfo tasks[16];
    int task_count = cos_desktop::task_snapshot(tasks, (int)(sizeof(tasks) / sizeof(tasks[0])));
    int visible_rows = (h - (tasks_y - y) - 26) / 28;
    if (visible_rows < 0) visible_rows = 0;
    if (task_count < visible_rows) visible_rows = task_count;
    for (int i = 0; i < visible_rows; ++i) {
        const int item_y = tasks_y + 20 + i * 28;
        cos_raylib_ui::fill_round_rect({x + 14, item_y, w - 28, 25}, 5, card());
        cos_raylib_ui::draw_text(x + 24, item_y + 7, task_app_name(tasks[i].app), 10,
                           text_primary(), cos_gfx::FONT_MEDIUM);
        const char* state = tasks[i].active ? tr("активно", "active") :
            (tasks[i].minimized ? tr("свёрнуто", "minimized") : tr("открыто", "open"));
        cos_raylib_ui::draw_text(x + w - 145, item_y + 7, state, 9, text_secondary());
        cos_raylib_ui::fill_round_rect({x + w - 72, item_y + 2, 58, 21}, 4,
                                 rgb(g_theme.error_color()), 48);
        cos_raylib_ui::draw_text(x + w - 63, item_y + 7,
                           tr("Закрыть", "Close"), 9,
                           rgb(g_theme.error_color()), cos_gfx::FONT_MEDIUM);
    }
    if (task_count == 0)
        cos_raylib_ui::draw_text(x + 18, tasks_y + 22, tr("Нет окон", "No open windows"),
                           10, text_secondary());
    else if (task_count > visible_rows) {
        snprintf(value, sizeof(value), tr("+ ещё %d", "+ %d more"), task_count - visible_rows);
        cos_raylib_ui::draw_text(x + 18, tasks_y + 22 + visible_rows * 28, value, 9,
                           text_secondary());
    }
}

} // namespace

void init() {
    g_files.cwd = vfs_resolve("/home/user", 0);
    g_files.selected = -1;
    refresh_files();
    memset(&g_term, 0, sizeof(g_term));
    copy_text(g_term.output, sizeof(g_term.output),
              "C_OS shell. Type help to list commands.\n");
    g_term.output_length = strlen(g_term.output);
    g_term.history_position = 0;
    editor_load("/home/user/welcome.txt");
    g_game_hub.view = STORE_VIEW_APPS;
    g_game_hub.selected_game = STORE_GAME_MINESWEEPER;
    g_last_monitor_tick = pit_get_ticks();
}

void draw(AppIconId app, int x, int y, int width, int height) {
    if (width <= 0 || height <= 0) return;
    switch (app) {
        case ICON_SHOWCASE: draw_showcase(x, y, width, height); break;
        case ICON_FILES: draw_files(x, y, width, height); break;
        case ICON_MUSIC: draw_music(x, y, width, height); break;
        case ICON_EDITOR: draw_editor(x, y, width, height); break;
        case ICON_APPCENTER: draw_store(x, y, width, height); break;
        case ICON_SETTINGS: draw_settings(x, y, width, height); break;
        case ICON_TERMINAL: draw_terminal(x, y, width, height); break;
        case ICON_SYSMON: draw_monitor(x, y, width, height); break;
        case ICON_BROWSER: break;
        default: break;
    }
}

bool mouse_down(AppIconId app, int x, int y, int width, int height) {
    if (app == ICON_FILES) {
        if (hit(x, y, 12, 10, 70, 34)) {
            const vfs_node_t* node = vfs_get_node(g_files.cwd);
            if (node && node->parent >= 0) g_files.cwd = node->parent;
            g_files.selected = -1; g_files.scroll = 0; refresh_files();
            return true;
        }
        if (hit(x, y, 90, 10, 90, 34)) {
            for (int i = 0; i < 100; ++i) {
                char name[32];
                if (i == 0) copy_text(name, sizeof(name), "New document.txt");
                else snprintf(name, sizeof(name), "New document %d.txt", i + 1);
                if (vfs_create_file(g_files.cwd, name, "") >= 0) break;
            }
            refresh_files(); return true;
        }
        if (hit(x, y, 188, 10, 86, 34)) {
            if (g_files.selected >= 0 && g_files.selected < g_files.count)
                (void)vfs_move_to_trash(g_files.entries[g_files.selected]);
            g_files.selected = -1; refresh_files(); return true;
        }
        int list_y = 56, row_h = 38;
        if (y >= list_y) {
            int index = g_files.scroll + (y - list_y) / row_h;
            if (index >= 0 && index < g_files.count) {
                g_files.selected = index;
                const vfs_node_t* node = vfs_get_node(g_files.entries[index]);
                if (node && node->type == VFS_TYPE_DIR) {
                    g_files.cwd = g_files.entries[index];
                    g_files.selected = -1; g_files.scroll = 0; refresh_files();
                } else if (node) {
                    char path[256]; path_for_node(g_files.entries[index], path, sizeof(path));
                    editor_open_file(path);
                    cos_desktop::open_or_focus_app(ICON_EDITOR);
                }
                return true;
            }
        }
    } else if (app == ICON_SETTINGS) {
        if (hit(x, y, 14, 38, 130, 30)) {
            g_settings_about = false;
            return true;
        }
        if (hit(x, y, 152, 38, 140, 30)) {
            g_settings_about = true;
            return true;
        }
        if (g_settings_about) return false;

        int base_y = 82;
        int row = (y - base_y) / 58;
        if (x < 14 || x > width - 14 || row < 0 || row > 3 || y < base_y) {
            int sound_y = base_y + 4 * 58 + 40;
            if (hit(x, y, 14, sound_y, 180, 42)) {
                speaker_set_muted(!speaker_is_muted());
                return true;
            }
            return false;
        }
        if (row == 0) g_theme.dark_mode = !g_theme.dark_mode;
        else if (row == 1) g_theme.accent_idx = (g_theme.accent_idx + 1) % ACCENT_COUNT;
        else if (row == 2) g_theme.wallpaper_idx = (g_theme.wallpaper_idx + 1) % 5;
        else {
            g_theme.russian_ui = !g_theme.russian_ui;
            cos_desktop::save_language_preference();
        }
        cos_desktop::refresh_theme();
        return true;
    } else if (app == ICON_TERMINAL) {
        int ih = 38;
        if (y >= height - ih - 10) return true;
        return false;
    } else if (app == ICON_EDITOR) {
        if (hit(x, y, 10, 8, 88, 32)) { editor_save(); return true; }
        if (hit(x, y, 106, 8, 82, 32)) { editor_load("/home/user/welcome.txt"); return true; }
        return hit(x, y, 10, 48, width - 20, height - 78);
    } else if (app == ICON_MUSIC) {
        int key_y = 102;
        int key_w = (width - 36 - 7 * 6) / 8;
        if (y >= key_y && y < key_y + 128 && x >= 18 && x < width - 18) {
            int index = (x - 18) / (key_w + 6);
            if (index >= 0 && index < 8) {
                static const uint32_t frequencies[8] = {262, 294, 330, 349, 392, 440, 494, 523};
                g_music.frequency = frequencies[index];
                speaker_play_tone(g_music.frequency);
                g_music.stop_at = pit_get_ticks() + 650U;
                g_music.playing = true;
                return true;
            }
        }
        int controls_y = key_y + 150;
        if (hit(x, y, 18, controls_y, 90, 38)) { speaker_stop(); g_music.playing = false; return true; }
        if (hit(x, y, 118, controls_y, 74, 38)) {
            speaker_set_volume(max_i(0, speaker_get_volume() - 10)); return true;
        }
        if (hit(x, y, 198, controls_y, 74, 38)) {
            speaker_set_volume(min_i(100, speaker_get_volume() + 10)); return true;
        }
        return false;
    } else if (app == ICON_APPCENTER) {
        if (g_game_hub.view == STORE_VIEW_GAME) {
            if (hit(x, y, 14, 8, 90, 32)) {
                g_game_hub.view = STORE_VIEW_GAMES;
                return true;
            }
            if (hit(x, y, width - 110, 8, 96, 32)) {
                reset_store_game();
                return true;
            }
            if (g_game_hub.selected_game == STORE_GAME_MINESWEEPER) {
                if (hit(x, y, 14, 47, 126, 28)) {
                    g_game_hub.mines_flag_mode = !g_game_hub.mines_flag_mode;
                    return true;
                }
                int bx, by, cell;
                mines_board_geometry(0, 0, width, height, &bx, &by, &cell);
                if (x >= bx && x < bx + cell * 9 && y >= by && y < by + cell * 9) {
                    const int column = (x - bx) / cell;
                    const int row = (y - by) / cell;
                    const int index = row * 9 + column;
                    if (g_game_hub.mines_flag_mode) mines_toggle_flag(index);
                    else mines_reveal(index);
                    return true;
                }
            } else if (g_game_hub.selected_game == STORE_GAME_TICTACTOE) {
                int bx, by, cell, gap;
                tictactoe_geometry(0, 0, width, height, &bx, &by, &cell, &gap);
                const int pitch = cell + gap;
                if (x >= bx && x < bx + pitch * 3 - gap &&
                    y >= by && y < by + pitch * 3 - gap) {
                    const int column = (x - bx) / pitch;
                    const int row = (y - by) / pitch;
                    if ((x - bx) % pitch < cell && (y - by) % pitch < cell)
                        (void)cos_tictactoe_play(&g_game_hub.game_tictactoe,
                                                 row * 3 + column);
                    return true;
                }
            }
            return true;
        }

        if (hit(x, y, 14, 44, 132, 32)) {
            g_game_hub.view = STORE_VIEW_APPS;
            return true;
        }
        if (hit(x, y, 154, 44, 104, 32)) {
            g_game_hub.view = STORE_VIEW_GAMES;
            return true;
        }

        if (g_game_hub.view == STORE_VIEW_GAMES) {
            for (int i = 0; i < STORE_GAME_COUNT; ++i) {
                int card_x, card_y, card_w, card_h;
                game_card_rect(0, 0, width, height, i,
                               &card_x, &card_y, &card_w, &card_h);
                if (hit(x, y, card_x, card_y, card_w, card_h)) {
                    open_store_game((StoreGame)i);
                    return true;
                }
            }
            return false;
        }

        static const AppIconId ids[8] = {ICON_SHOWCASE, ICON_BROWSER, ICON_FILES, ICON_MUSIC,
                                         ICON_EDITOR, ICON_SETTINGS, ICON_TERMINAL, ICON_SYSMON};
        const int columns = width > 620 ? 2 : 1;
        const int cell_w = (width - 42 - (columns - 1) * 12) / columns;
        if (x < 14 || x >= width - 14 || y < 100) return false;
        const int row = (y - 100) / 58;
        const int col = columns == 1 ? 0 : (x < 14 + cell_w ? 0 : 1);
        const int index = row * columns + col;
        if (index >= 0 && index < 8 &&
            hit(x, y, 14 + col * (cell_w + 12), 100 + row * 58, cell_w, 50)) {
            cos_desktop::open_or_focus_app(ids[index]);
            return true;
        }
    } else if (app == ICON_SHOWCASE) {
        if (hit(x, y, 20, 178, 96, 30)) { g_demo.chips[0] = !g_demo.chips[0]; return true; }
        if (hit(x, y, 126, 178, 98, 30)) { g_demo.chips[1] = !g_demo.chips[1]; return true; }
        if (hit(x, y, 234, 178, 82, 30)) { g_demo.chips[2] = !g_demo.chips[2]; return true; }
        if (hit(x, y, 18, 248, 136, 40)) { g_demo.notifications = !g_demo.notifications; set_demo_snack("Notifications updated"); return true; }
        if (hit(x, y, 164, 248, 142, 40)) { g_demo.dialog = true; return true; }
        if (hit(x, y, 316, 248, 136, 40)) { cos_desktop::open_or_focus_app(ICON_SETTINGS); return true; }
        if (hit(x, y, 20, 360, 114, 38)) { g_demo.progress = max_i(0, g_demo.progress - 10); return true; }
        if (hit(x, y, 144, 360, 114, 38)) { g_demo.progress = min_i(100, g_demo.progress + 10); return true; }
        if (hit(x, y, 268, 360, 130, 38)) { set_demo_snack("Changes applied"); return true; }
        if (g_demo.dialog && hit(x, y, width / 2 - 180, height / 2 - 70, 360, 220)) {
            g_demo.dialog = false; return true;
        }
        if (g_demo.dialog) { g_demo.dialog = false; return true; }
    } else if (app == ICON_SYSMON) {
        DesktopTaskInfo tasks[16];
        int task_count = cos_desktop::task_snapshot(tasks,
            (int)(sizeof(tasks) / sizeof(tasks[0])));
        if (task_count > (int)(sizeof(tasks) / sizeof(tasks[0])))
            task_count = (int)(sizeof(tasks) / sizeof(tasks[0]));
        int visible_rows = (height - 302) / 28;
        if (visible_rows < 0) visible_rows = 0;
        if (visible_rows > task_count) visible_rows = task_count;
        const int first_row_y = 296;
        if (y < first_row_y) return false;
        int row = (y - first_row_y) / 28;
        if (row < 0 || row >= visible_rows || y >= first_row_y + row * 28 + 25)
            return false;
        if (x >= width - 72 && x < width - 14) {
            (void)cos_desktop::end_task(tasks[row].app);
        } else {
            cos_desktop::focus_task(tasks[row].app);
        }
        return true;
    }
    return false;
}

void key_event(AppIconId app, const key_event_t& event) {
    if (!event.pressed) return;
    if (app == ICON_TERMINAL) {
        if (event.ctrl && (event.ascii == 'l' || event.ascii == 'L')) {
            g_term.output_length = 0;
            g_term.output[0] = '\0';
            return;
        }
        if (event.ctrl && (event.ascii == 'c' || event.ascii == 'C')) {
            g_term.input_length = 0;
            g_term.input_cursor = 0;
            g_term.input[0] = '\0';
            return;
        }
        if (event.key == KEY_UP) { terminal_recall_history(-1); return; }
        if (event.key == KEY_DOWN) { terminal_recall_history(1); return; }
        if (event.key == KEY_HOME) { g_term.input_cursor = 0; return; }
        if (event.key == KEY_END) { g_term.input_cursor = g_term.input_length; return; }
        if (event.key == KEY_LEFT) {
            if (g_term.input_cursor) --g_term.input_cursor;
            return;
        }
        if (event.key == KEY_RIGHT) {
            if (g_term.input_cursor < g_term.input_length) ++g_term.input_cursor;
            return;
        }
        if (event.ascii == '\n' || event.ascii == '\r') {
            terminal_remember_command();
            run_terminal_command(g_term.input);
            g_term.input_length = 0;
            g_term.input_cursor = 0;
            g_term.history_position = g_term.history_count;
            g_term.input[0] = '\0';
            return;
        }
        if (event.ascii == '\b') {
            if (g_term.input_cursor) {
                memmove(g_term.input + g_term.input_cursor - 1,
                        g_term.input + g_term.input_cursor,
                        g_term.input_length - g_term.input_cursor + 1);
                --g_term.input_cursor;
                --g_term.input_length;
            }
            return;
        }
        if (event.key == KEY_DELETE) {
            if (g_term.input_cursor < g_term.input_length) {
                memmove(g_term.input + g_term.input_cursor,
                        g_term.input + g_term.input_cursor + 1,
                        g_term.input_length - g_term.input_cursor);
                --g_term.input_length;
            }
            return;
        }
        if ((unsigned char)event.ascii >= 32 && (unsigned char)event.ascii < 127 &&
            g_term.input_length + 1 < sizeof(g_term.input)) {
            memmove(g_term.input + g_term.input_cursor + 1,
                    g_term.input + g_term.input_cursor,
                    g_term.input_length - g_term.input_cursor + 1);
            g_term.input[g_term.input_cursor++] = event.ascii;
            ++g_term.input_length;
        }
    } else if (app == ICON_EDITOR) {
        if (event.ctrl && (event.ascii == 's' || event.ascii == 'S')) { editor_save(); return; }
        if (event.ctrl && (event.ascii == 'o' || event.ascii == 'O')) {
            editor_load("/home/user/welcome.txt"); return;
        }
        if (event.key == KEY_HOME) {
            while (g_editor.cursor && g_editor.buffer[g_editor.cursor - 1] != '\n') --g_editor.cursor;
            return;
        }
        if (event.key == KEY_END) {
            while (g_editor.cursor < g_editor.length && g_editor.buffer[g_editor.cursor] != '\n') ++g_editor.cursor;
            return;
        }
        if (event.ascii == '\b' || event.key == KEY_DELETE) {
            if (g_editor.cursor) {
                memmove(g_editor.buffer + g_editor.cursor - 1, g_editor.buffer + g_editor.cursor,
                        g_editor.length - g_editor.cursor + 1);
                --g_editor.cursor; --g_editor.length; g_editor.dirty = true;
            }
            return;
        }
        if (event.ascii == '\n' || event.ascii == '\r') {
            if (g_editor.length + 1 < sizeof(g_editor.buffer)) {
                memmove(g_editor.buffer + g_editor.cursor + 1, g_editor.buffer + g_editor.cursor,
                        g_editor.length - g_editor.cursor + 1);
                g_editor.buffer[g_editor.cursor++] = '\n'; ++g_editor.length; g_editor.dirty = true;
            }
            return;
        }
        if (event.ascii == '\t') {
            for (int i = 0; i < 4; ++i) {
                if (g_editor.length + 1 >= sizeof(g_editor.buffer)) break;
                memmove(g_editor.buffer + g_editor.cursor + 1, g_editor.buffer + g_editor.cursor,
                        g_editor.length - g_editor.cursor + 1);
                g_editor.buffer[g_editor.cursor++] = ' '; ++g_editor.length;
            }
            g_editor.dirty = true; return;
        }
        if ((unsigned char)event.ascii >= 32 && (unsigned char)event.ascii < 127 &&
            g_editor.length + 1 < sizeof(g_editor.buffer)) {
            memmove(g_editor.buffer + g_editor.cursor + 1, g_editor.buffer + g_editor.cursor,
                    g_editor.length - g_editor.cursor + 1);
            g_editor.buffer[g_editor.cursor++] = event.ascii;
            ++g_editor.length; g_editor.dirty = true;
        }
    } else if (app == ICON_APPCENTER && g_game_hub.view == STORE_VIEW_GAME) {
        if ((unsigned char)event.ascii == 27U) {
            g_game_hub.view = STORE_VIEW_GAMES;
        } else if (event.ascii == 'r' || event.ascii == 'R') {
            reset_store_game();
        } else if (g_game_hub.selected_game == STORE_GAME_2048) {
            if (event.key == KEY_LEFT)
                (void)cos_2048_move(&g_game_hub.game_2048, COS_2048_LEFT);
            else if (event.key == KEY_RIGHT)
                (void)cos_2048_move(&g_game_hub.game_2048, COS_2048_RIGHT);
            else if (event.key == KEY_UP)
                (void)cos_2048_move(&g_game_hub.game_2048, COS_2048_UP);
            else if (event.key == KEY_DOWN)
                (void)cos_2048_move(&g_game_hub.game_2048, COS_2048_DOWN);
        } else if (g_game_hub.selected_game == STORE_GAME_MINESWEEPER &&
                   (event.ascii == 'f' || event.ascii == 'F')) {
            g_game_hub.mines_flag_mode = !g_game_hub.mines_flag_mode;
        }
    } else if (app == ICON_MUSIC && event.ascii >= '1' && event.ascii <= '8') {
        int index = event.ascii - '1';
        static const uint32_t frequencies[8] = {262, 294, 330, 349, 392, 440, 494, 523};
        g_music.frequency = frequencies[index];
        speaker_play_tone(g_music.frequency);
        g_music.stop_at = pit_get_ticks() + 650U;
        g_music.playing = true;
    }
}

void scroll(AppIconId app, int delta) {
    if (app == ICON_FILES) {
        g_files.scroll += delta > 0 ? -3 : 3;
        if (g_files.scroll < 0) g_files.scroll = 0;
    } else if (app == ICON_TERMINAL) {
        g_term.scroll += delta > 0 ? -3 : 3;
        if (g_term.scroll < 0) g_term.scroll = 0;
    } else if (app == ICON_EDITOR) {
        g_editor.scroll += delta > 0 ? -3 : 3;
        if (g_editor.scroll < 0) g_editor.scroll = 0;
    }
}

void tick() {
    uint32_t now = pit_get_ticks();
    if (g_music.playing && (int32_t)(now - g_music.stop_at) >= 0) {
        speaker_stop();
        g_music.playing = false;
    }
    if (now - g_last_monitor_tick >= 1000U) g_last_monitor_tick = now;
    if (g_demo.snack[0] && (int32_t)(now - g_demo.snack_until) >= 0) g_demo.snack[0] = '\0';
}

void editor_open_file(const char* path) {
    editor_load(path);
}

} // namespace cos_apps
