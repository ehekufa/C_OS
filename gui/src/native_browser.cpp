#include "cos_raylib_ui.hpp"
#include "native_browser.hpp"
#include "cos_gfx.hpp"
#include "theme.hpp"
#include "web_page.hpp"
#include "http_client.h"
#include "network.h"
#include "pit.h"
#include "string.h"
#include "stdio.h"

namespace cos_browser {
namespace {

static constexpr int HISTORY_MAX = 20;
static constexpr int LINE_MAX = 192;
static constexpr int LINES_MAX = 96;

struct BrowserState {
    char address[768];
    char history[HISTORY_MAX][768];
    int history_count;
    int history_index;
    int scroll_line;
    int selected_link;
    int last_generation;
    int last_state;
    uint32_t handled_generation;
    bool initialized;
    bool address_focused;
    bool select_address;
    bool home_page;
    bool dirty;
};

static BrowserState g_browser;
static char g_lines[LINES_MAX][LINE_MAX];
static int g_line_count;

static int min_i(int a, int b) { return a < b ? a : b; }
static int max_i(int a, int b) { return a > b ? a : b; }
static uint32_t rgb(uint32_t c) { return c & 0x00FFFFFFU; }

static void copy_text(char* out, size_t size, const char* in) {
    if (!out || !size) return;
    if (!in) in = "";
    size_t n = strlen(in);
    if (n >= size) n = size - 1;
    memcpy(out, in, n);
    out[n] = '\0';
}

static bool contains_scheme(const char* text) {
    return text && strstr(text, "://") != nullptr;
}

static void trim(char* text) {
    if (!text) return;
    size_t n = strlen(text);
    size_t start = 0;
    while (start < n && (text[start] == ' ' || text[start] == '\t')) ++start;
    while (n > start && (text[n - 1] == ' ' || text[n - 1] == '\t')) --n;
    if (start) memmove(text, text + start, n - start);
    text[n - start] = '\0';
}

static bool has_dot_or_localhost(const char* text) {
    if (!text) return false;
    if (strstr(text, "localhost")) return true;
    for (const char* p = text; *p; ++p) if (*p == '.') return true;
    return false;
}

static void normalize_url(const char* raw, char* out, size_t out_size) {
    if (!out || out_size == 0) return;
    out[0] = '\0';
    char input[768];
    copy_text(input, sizeof(input), raw);
    trim(input);
    if (!input[0]) return;

    if (contains_scheme(input)) {
        copy_text(out, out_size, input);
        return;
    }

    if (strncmp(input, "www.", 4) == 0 || has_dot_or_localhost(input) ||
        strncmp(input, "localhost", 9) == 0 || input[0] == '/') {
        const char* prefix = input[0] == '/' ? "http://" : "http://";
        size_t used = strlen(prefix);
        if (used >= out_size) return;
        memcpy(out, prefix, used);
        copy_text(out + used, out_size - used, input);
        return;
    }

    /* Bare words become a URL-encoded DuckDuckGo HTML search request. */
    static const char prefix[] = "http://duckduckgo.com/html/?q=";
    size_t used = sizeof(prefix) - 1;
    if (used >= out_size) return;
    memcpy(out, prefix, used);
    for (size_t i = 0; input[i] && used + 4 < out_size; ++i) {
        unsigned char c = (unsigned char)input[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out[used++] = (char)c;
        } else if (c == ' ') {
            out[used++] = '+';
        } else {
            static const char hex[] = "0123456789ABCDEF";
            out[used++] = '%';
            out[used++] = hex[c >> 4];
            out[used++] = hex[c & 15U];
        }
    }
    out[used] = '\0';
}

static void add_history(const char* url) {
    if (!url || !url[0]) return;
    if (g_browser.history_index >= 0 && g_browser.history_index < g_browser.history_count &&
        strcmp(g_browser.history[g_browser.history_index], url) == 0) return;
    if (g_browser.history_index + 1 < g_browser.history_count)
        g_browser.history_count = g_browser.history_index + 1;
    if (g_browser.history_count == HISTORY_MAX) {
        for (int i = 1; i < HISTORY_MAX; ++i)
            copy_text(g_browser.history[i - 1], sizeof(g_browser.history[i - 1]), g_browser.history[i]);
        g_browser.history_count = HISTORY_MAX - 1;
    }
    copy_text(g_browser.history[g_browser.history_count], sizeof(g_browser.history[0]), url);
    g_browser.history_index = g_browser.history_count++;
}

static bool start_url(const char* raw, bool push_history) {
    char url[768];
    normalize_url(raw, url, sizeof(url));
    if (!url[0]) return false;
    http_client_cancel();
    cos_web::begin(url);
    bool started = http_client_start(url);
    cos_web::set_http_generation(http_client_generation());
    copy_text(g_browser.address, sizeof(g_browser.address), url);
    g_browser.address_focused = false;
    g_browser.select_address = false;
    g_browser.home_page = false;
    g_browser.scroll_line = 0;
    g_browser.selected_link = 0;
    g_browser.handled_generation = 0xFFFFFFFFU;
    g_browser.last_generation = (int)http_client_generation();
    g_browser.last_state = (int)http_client_state();
    if (push_history) add_history(url);
    g_browser.dirty = true;
    return started;
}

static void go_home() {
    http_client_cancel();
    cos_web::begin(nullptr);
    g_browser.address[0] = '\0';
    g_browser.address_focused = false;
    g_browser.select_address = false;
    g_browser.home_page = true;
    g_browser.scroll_line = 0;
    g_browser.selected_link = 0;
    g_browser.dirty = true;
}

static void navigate_history(int direction) {
    int target = g_browser.history_index + direction;
    if (target < 0 || target >= g_browser.history_count) return;
    g_browser.history_index = target;
    (void)start_url(g_browser.history[target], false);
}

static void reload() {
    if (g_browser.address[0]) (void)start_url(g_browser.address, false);
    else go_home();
}

static void wrap_document_text(const char* text, int max_width, int font_size) {
    g_line_count = 0;
    if (!text) return;
    char line[LINE_MAX];
    char word[LINE_MAX];
    size_t line_used = 0;
    size_t word_used = 0;
    const char* p = text;
    auto flush_line = [&]() {
        while (line_used && line[line_used - 1] == ' ') --line_used;
        line[line_used] = '\0';
        if (g_line_count < LINES_MAX) copy_text(g_lines[g_line_count++], LINE_MAX, line);
        line_used = 0;
        line[0] = '\0';
    };
    auto add_word = [&]() {
        if (!word_used) return;
        word[word_used] = '\0';
        size_t needed = line_used + (line_used ? 1U : 0U) + word_used;
        char candidate[LINE_MAX];
        size_t c = 0;
        if (line_used) { memcpy(candidate, line, line_used); c = line_used; candidate[c++] = ' '; }
        size_t copy = word_used;
        if (copy > LINE_MAX - c - 1) copy = LINE_MAX - c - 1;
        memcpy(candidate + c, word, copy);
        candidate[c + copy] = '\0';
        if (line_used && cos_raylib_ui::text_width(candidate, font_size) > max_width) {
            flush_line();
            copy = word_used;
            if (copy >= LINE_MAX) copy = LINE_MAX - 1;
            memcpy(line, word, copy);
            line_used = copy;
        } else {
            if (line_used) line[line_used++] = ' ';
            if (word_used > LINE_MAX - line_used - 1) word_used = LINE_MAX - line_used - 1;
            memcpy(line + line_used, word, word_used);
            line_used += word_used;
        }
        word_used = 0;
        if (needed > LINE_MAX - 1 && !line_used) line_used = 0;
    };

    while (*p && g_line_count < LINES_MAX) {
        if (*p == '\n' || *p == '\r') {
            add_word();
            flush_line();
            while (*p == '\n' || *p == '\r') ++p;
            continue;
        }
        if (*p == ' ' || *p == '\t') {
            add_word();
            ++p;
            continue;
        }
        size_t bytes = 1;
        unsigned char c = (unsigned char)*p;
        if ((c & 0xE0U) == 0xC0U && p[1]) bytes = 2;
        else if ((c & 0xF0U) == 0xE0U && p[1] && p[2]) bytes = 3;
        else if ((c & 0xF8U) == 0xF0U && p[1] && p[2] && p[3]) bytes = 4;
        if (word_used + bytes >= LINE_MAX) add_word();
        if (word_used + bytes < LINE_MAX) {
            memcpy(word + word_used, p, bytes);
            word_used += bytes;
        }
        p += bytes;
    }
    add_word();
    if (line_used || g_line_count == 0) flush_line();
}

static void draw_wrapped_document(const char* text, int x, int y, int width,
                                 int height, int scroll) {
    const int size = 14;
    const int line_h = cos_raylib_ui::font_line_height(size);
    wrap_document_text(text, width, size);
    int visible = height / line_h;
    if (visible < 1) return;
    int max_scroll = max_i(0, g_line_count - visible);
    if (scroll > max_scroll) scroll = max_scroll;
    if (scroll < 0) scroll = 0;
    for (int i = 0; i < visible && scroll + i < g_line_count; ++i)
        cos_raylib_ui::draw_text(x, y + i * line_h, g_lines[scroll + i], size,
                           rgb(g_theme.text_color()));
}

static void draw_button(int x, int y, int width, int height, const char* label,
                        bool active, bool disabled = false) {
    uint32_t bg = active ? rgb(g_theme.accent_tint()) : rgb(g_theme.surface_high());
    if (disabled) bg = rgb(g_theme.surface_raised());
    const int radius = 5;
    cos_raylib_ui::fill_round_rect({x, y, width, height}, radius, bg);
    cos_raylib_ui::stroke_round_rect({x, y, width, height}, radius, rgb(g_theme.outline_soft()), 1);
    int tw = cos_raylib_ui::text_width(label, 13);
    int th = cos_raylib_ui::font_line_height(13);
    cos_raylib_ui::draw_text(x + (width - tw) / 2, y + (height - th) / 2,
                       label, 13, disabled ? rgb(g_theme.muted_text()) : rgb(g_theme.text_color()),
                       cos_gfx::FONT_MEDIUM);
}

static void draw_home(int x, int y, int width, int height) {
    cos_raylib_ui::draw_text(x, y, "Welcome to C_OS Browser", 24,
                       rgb(g_theme.text_color()), cos_gfx::FONT_MEDIUM);
    cos_raylib_ui::draw_text(x, y + 40, "A lightweight native browser for the C_OS live session.",
                       14, rgb(g_theme.muted_text()));
    cos_raylib_ui::draw_text(x, y + 84, "Type an HTTP or HTTPS address above, or enter a search phrase.",
                       14, rgb(g_theme.text_color()));
    cos_raylib_ui::draw_text(x, y + 132, "Examples", 15, rgb(g_theme.text_color()), cos_gfx::FONT_MEDIUM);
    cos_raylib_ui::fill_round_rect({x, y + 160, min_i(width - 4, 430), 40}, 4,
                              rgb(g_theme.surface_high()));
    cos_raylib_ui::draw_text(x + 12, y + 171, "http://example.com", 14, rgb(g_theme.accent_color()));
    cos_raylib_ui::fill_round_rect({x, y + 211, min_i(width - 4, 430), 40}, 4,
                              rgb(g_theme.surface_high()));
    cos_raylib_ui::draw_text(x + 12, y + 222, "http://neverssl.com", 14, rgb(g_theme.accent_color()));
    cos_raylib_ui::draw_text(x, y + 278, "Note: network access depends on the Vectras/QEMU network device.",
                       13, rgb(g_theme.muted_text()));
    (void)height;
}

} // namespace

void init() {
    memset(&g_browser, 0, sizeof(g_browser));
    g_browser.history_index = -1;
    g_browser.last_generation = -1;
    g_browser.last_state = -1;
    g_browser.handled_generation = 0xFFFFFFFFU;
    g_browser.home_page = true;
    g_browser.initialized = true;
}

void activate() {
    if (!g_browser.initialized) init();
    g_browser.dirty = true;
}

bool tick() {
    if (!g_browser.initialized) return false;
    http_client_poll();
    bool changed = false;
    uint32_t generation = http_client_generation();
    http_client_state_t state = http_client_state();
    bool terminal = state == HTTP_CLIENT_COMPLETE || state == HTTP_CLIENT_ERROR ||
                    state == HTTP_CLIENT_HTTPS_UNSUPPORTED || state == HTTP_CLIENT_REDIRECT;
    if (terminal && generation != g_browser.handled_generation && !g_browser.home_page) {
        if (state == HTTP_CLIENT_REDIRECT) {
            char target[768];
            copy_text(target, sizeof(target), http_client_redirect_target());
            g_browser.handled_generation = generation;
            if (target[0]) (void)start_url(target, false);
            else {
                size_t body_length = 0;
                const char* body = http_client_response_body(&body_length);
                cos_web::on_http_result(generation, state, http_client_current_url(),
                                        http_client_content_type(), body, body_length,
                                        http_client_response_truncated());
            }
        } else {
            size_t body_length = 0;
            const char* body = http_client_response_body(&body_length);
            cos_web::on_http_result(generation, state, http_client_current_url(),
                                    http_client_content_type(), body, body_length,
                                    http_client_response_truncated());
            g_browser.handled_generation = generation;
        }
        changed = true;
    }

    char resource[1024];
    if (!g_browser.home_page && cos_web::next_resource_url(resource, sizeof(resource))) {
        (void)http_client_start(resource);
        cos_web::set_http_generation(http_client_generation());
        g_browser.handled_generation = 0xFFFFFFFFU;
        changed = true;
    }
    if ((int)generation != g_browser.last_generation || (int)state != g_browser.last_state) {
        g_browser.last_generation = (int)generation;
        g_browser.last_state = (int)state;
        changed = true;
    }
    if (changed) g_browser.dirty = true;
    return changed;
}

bool is_loading() {
    if (!g_browser.initialized || g_browser.home_page) return false;
    http_client_state_t state = http_client_state();
    return state == HTTP_CLIENT_WAIT_NETWORK || state == HTTP_CLIENT_RESOLVING ||
           state == HTTP_CLIENT_CONNECTING || state == HTTP_CLIENT_RECEIVING;
}

void draw(int x, int y, int width, int height) {
    if (!g_browser.initialized) init();
    if (width < 100 || height < 100) return;
    uint32_t surface = g_theme.surface_color();
    uint32_t ink = g_theme.text_color();
    uint32_t muted = g_theme.muted_text();
    cos_raylib_ui::fill_rect({x, y, width, height}, rgb(surface));

    const int pad = 10;
    const int row_y = y + 8;
    const int button_h = 36;
    const int button_w = 38;
    draw_button(x + pad, row_y, button_w, button_h, "<", false,
                g_browser.history_index <= 0);
    draw_button(x + pad + 44, row_y, button_w, button_h, ">", false,
                g_browser.history_index < 0 || g_browser.history_index + 1 >= g_browser.history_count);
    draw_button(x + pad + 88, row_y, button_w, button_h, "R", false);
    draw_button(x + pad + 132, row_y, button_w, button_h, "Home", false);

    const int address_x = x + pad + 180;
    const int address_w = max_i(80, width - (pad * 2 + 180 + 54));
    cos_raylib_ui::fill_round_rect({address_x, row_y, address_w, button_h}, 5,
                              g_browser.address_focused ? rgb(g_theme.accent_tint())
                                                       : rgb(g_theme.surface_high()));
    cos_raylib_ui::stroke_round_rect({address_x, row_y, address_w, button_h}, 5,
                                g_browser.address_focused ? rgb(g_theme.accent_color())
                                                         : rgb(g_theme.outline_soft()), 1);
    const char* address = g_browser.address[0] ? g_browser.address : "Search or enter an address";
    cos_raylib_ui::draw_text(address_x + 12, row_y + 10, address, 13,
                       g_browser.address[0] ? rgb(ink) : rgb(muted));
    if (g_browser.address_focused && (pit_get_ticks() / 500U) % 2U == 0) {
        int caret_x = address_x + 12 + cos_raylib_ui::text_width(g_browser.address, 13);
        cos_raylib_ui::fill_rect({caret_x, row_y + 8, 1, 19}, rgb(g_theme.accent_color()));
    }
    draw_button(x + width - pad - 42, row_y, 42, button_h, "Go", true);

    const int status_y = y + 54;
    char status[192];
    if (g_browser.home_page) {
        copy_text(status, sizeof(status), network_is_ready() ? network_status_text() : "Offline or waiting for network");
    } else {
        snprintf(status, sizeof(status), "%s  ·  %s", http_client_state_text(), cos_web::status_text());
    }
    cos_raylib_ui::draw_text(x + pad + 2, status_y, status, 12, rgb(muted));

    const int card_y = y + 76;
    const int card_h = height - 86;
    const int card_x = x + pad;
    const int card_w = width - pad * 2;
    cos_raylib_ui::fill_round_rect({card_x, card_y, card_w, card_h}, 6,
                              rgb(g_theme.surface_raised()));
    cos_raylib_ui::stroke_round_rect({card_x, card_y, card_w, card_h}, 6,
                                rgb(g_theme.outline_soft()), 1);
    int inner_x = card_x + 18;
    int inner_y = card_y + 16;
    int inner_w = card_w - 36;

    if (g_browser.home_page) {
        draw_home(inner_x, inner_y, inner_w, card_h - 32);
    } else if (cos_web::has_document()) {
        cos_raylib_ui::draw_text(inner_x, inner_y, cos_web::title(), 18, rgb(ink), cos_gfx::FONT_MEDIUM);
        int text_y = inner_y + 32;
        int links_h = min_i(120, cos_web::link_count() * 25 + 2);
        int text_h = card_h - 70 - links_h;
        if (text_h < 56) text_h = card_h - 58;
        draw_wrapped_document(cos_web::document_text(), inner_x, text_y,
                              inner_w, text_h, g_browser.scroll_line);
        int link_y = text_y + text_h + 10;
        for (int i = 0; i < cos_web::link_count() && i < 4; ++i) {
            bool selected = i == g_browser.selected_link;
            cos_raylib_ui::fill_round_rect({inner_x, link_y + i * 25, inner_w, 22}, 4,
                                      selected ? rgb(g_theme.accent_tint())
                                               : rgb(g_theme.surface_high()));
            char link_line[128];
            snprintf(link_line, sizeof(link_line), "%u. %s", (unsigned)(i + 1), cos_web::link_text(i));
            cos_raylib_ui::draw_text(inner_x + 8, link_y + i * 25 + 4, link_line, 12,
                               selected ? rgb(g_theme.on_accent_tint())
                                        : rgb(g_theme.accent_color()));
        }
    } else {
        cos_raylib_ui::draw_text(inner_x, inner_y, "No page loaded", 18, rgb(ink), cos_gfx::FONT_MEDIUM);
        const char* status_text = http_client_state_text();
        draw_wrapped_document(status_text, inner_x, inner_y + 36, inner_w,
                              card_h - 90, 0);
        if (http_client_is_secure()) {
            cos_raylib_ui::draw_text(inner_x, inner_y + 90,
                               "HTTPS requires the TLS/network profile to be available in this VM.",
                               12, rgb(g_theme.error_color()));
        }
    }
}

bool mouse_down(int x, int y, int width, int height) {
    if (!g_browser.initialized) init();
    const int pad = 10;
    const int row_y = 8;
    const int button_h = 36;
    if (y >= row_y && y < row_y + button_h) {
        if (x >= pad && x < pad + 38) navigate_history(-1);
        else if (x >= pad + 44 && x < pad + 82) navigate_history(1);
        else if (x >= pad + 88 && x < pad + 126) reload();
        else if (x >= pad + 132 && x < pad + 176) go_home();
        else if (x >= width - pad - 42) {
            if (g_browser.address[0]) (void)start_url(g_browser.address, true);
        } else {
            int address_x = pad + 180;
            if (x >= address_x && x < width - pad - 48) {
                g_browser.address_focused = true;
                g_browser.select_address = true;
                g_browser.dirty = true;
            }
        }
        return true;
    }

    if (g_browser.home_page && y >= 236 && y < 277 && x >= 28 && x < 500) {
        (void)start_url("http://example.com", true);
        return true;
    }
    if (g_browser.home_page && y >= 287 && y < 328 && x >= 28 && x < 500) {
        (void)start_url("http://neverssl.com", true);
        return true;
    }

    if (cos_web::has_document()) {
        const int card_y = 76;
        int link_start_y = height - 86 - 16;
        int links = min_i(4, cos_web::link_count());
        int links_h = min_i(120, cos_web::link_count() * 25 + 2);
        link_start_y = card_y + 16 + 32 + (height - 86 - 32 - 70 - links_h) + 10;
        if (y >= link_start_y && y < link_start_y + links * 25) {
            int index = (y - link_start_y) / 25;
            if (index >= 0 && index < cos_web::link_count())
                (void)start_url(cos_web::link_url(index), true);
        }
    }
    (void)height;
    return false;
}

void key_event(const key_event_t& event) {
    if (!g_browser.initialized || !event.pressed) return;
    if (event.ctrl && (event.ascii == 'l' || event.ascii == 'L')) {
        g_browser.address_focused = true;
        g_browser.select_address = true;
        g_browser.dirty = true;
        return;
    }
    if (event.ctrl && (event.ascii == 'r' || event.ascii == 'R')) { reload(); return; }
    if (event.alt && event.key == KEY_LEFT) { navigate_history(-1); return; }
    if (event.alt && event.key == KEY_RIGHT) { navigate_history(1); return; }

    if (g_browser.address_focused) {
        size_t length = strlen(g_browser.address);
        if (event.key == KEY_DELETE || event.ascii == '\b') {
            if (g_browser.select_address) g_browser.address[0] = '\0';
            else if (length) g_browser.address[length - 1] = '\0';
            g_browser.select_address = false;
            g_browser.dirty = true;
            return;
        }
        if (event.key == KEY_HOME || event.key == KEY_END) return;
        if (event.ascii == '\n' || event.ascii == '\r') {
            (void)start_url(g_browser.address, true);
            return;
        }
        if (event.key == 27) {
            g_browser.address_focused = false;
            g_browser.dirty = true;
            return;
        }
        if ((unsigned char)event.ascii >= 32 && (unsigned char)event.ascii < 127) {
            if (g_browser.select_address) { g_browser.address[0] = '\0'; length = 0; }
            if (length + 1 < sizeof(g_browser.address)) {
                g_browser.address[length] = event.ascii;
                g_browser.address[length + 1] = '\0';
            }
            g_browser.select_address = false;
            g_browser.dirty = true;
        }
        return;
    }

    if (event.key == KEY_UP) {
        if (g_browser.selected_link > 0) --g_browser.selected_link;
        else if (g_browser.scroll_line > 0) --g_browser.scroll_line;
        g_browser.dirty = true;
    } else if (event.key == KEY_DOWN) {
        if (g_browser.selected_link + 1 < cos_web::link_count()) ++g_browser.selected_link;
        else ++g_browser.scroll_line;
        g_browser.dirty = true;
    } else if (event.key == KEY_PGUP) {
        g_browser.scroll_line = max_i(0, g_browser.scroll_line - 12);
        g_browser.dirty = true;
    } else if (event.key == KEY_PGDN) {
        g_browser.scroll_line += 12;
        g_browser.dirty = true;
    } else if (event.ascii == '\n' || event.ascii == '\r') {
        if (g_browser.selected_link >= 0 && g_browser.selected_link < cos_web::link_count())
            (void)start_url(cos_web::link_url(g_browser.selected_link), true);
    }
}

void scroll(int delta) {
    if (!delta) return;
    g_browser.scroll_line += delta > 0 ? -3 : 3;
    if (g_browser.scroll_line < 0) g_browser.scroll_line = 0;
    g_browser.dirty = true;
}

} // namespace cos_browser
