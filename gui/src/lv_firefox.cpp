#include "cos_lvgl.hpp"
#include "desktop.hpp"
#include "vfs.h"
#include "pmm.h"
#include "vbe.h"
#include "string.h"
#include "stdio.h"
#include "network.h"
#include "http_client.h"
#include "web_page.hpp"

namespace cos_apps {

struct FfTab {
    char title[48];
    char url[256];
    char history[8][256];
    int  hist_cnt;
    int  hist_pos;
    bool bookmarked;
};

struct FfState {
    lv_obj_t* root;
    lv_obj_t* tab_strip;
    lv_obj_t* nav_bar;
    lv_obj_t* bm_bar;
    lv_obj_t* url_pill;
    lv_obj_t* url_ta;
    lv_obj_t* star_img;
    lv_obj_t* viewport;
    lv_obj_t* home_search_ta;

    FfTab tabs[5];
    int   tab_count;
    int   active_tab;
    int   gh_stars;
    bool  gh_starred;
    bool  cfg_hw_accel;
    bool  cfg_strict_etp;
    bool  cfg_svg_aa;
};

static FfState g_ff = {};

static void ff_render_all();

static bool url_has_host(const char* url, const char* prefix) {
    size_t len = strlen(prefix);
    if (strncmp(url, prefix, len) != 0) return false;
    char next = url[len];
    return next == '\0' || next == '/' || next == '?' || next == '#';
}

static bool is_google_url(const char* url) {
    return url && (url_has_host(url, "https://www.google.com") ||
                   url_has_host(url, "https://google.com") ||
                   url_has_host(url, "http://www.google.com") ||
                   url_has_host(url, "http://google.com"));
}

static char ascii_lower(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c + ('a' - 'A')) : c;
}

static bool input_has_host(const char* input, size_t input_len, const char* host) {
    size_t len = strlen(host);
    if (input_len < len) return false;
    for (size_t i = 0; i < len; i++) {
        if (ascii_lower(input[i]) != host[i]) return false;
    }
    if (input_len == len) return true;
    char next = input[len];
    return next == '/' || next == '?' || next == '#';
}

static const char* title_for_url(const char* url) {
    if (!url || !url[0] || strcmp(url, "about:home") == 0 || strcmp(url, "about:newtab") == 0)
        return "Firefox Home";
    if (is_google_url(url))
        return strstr(url, "/search?") ? "Google Search" : "Google";
    if (strncmp(url, "https://www.mozilla.org", 23) == 0)
        return "Mozilla — Internet for People";
    if (strncmp(url, "https://ubuntu.com", 18) == 0)
        return "Enterprise Open Source | Ubuntu";
    if (strncmp(url, "https://github.com", 18) == 0)
        return "ehekufa/C_OS · GitHub";
    if (strncmp(url, "file://", 7) == 0)
        return "Local VFS HTML Page";
    if (strcmp(url, "about:config") == 0)
        return "Advanced Preferences";
    if (strcmp(url, "about:support") == 0)
        return "Troubleshooting Information";
    if (strncmp(url, "search://", 9) == 0)
        return "Google Search";
    return url;
}

static bool is_web_url(const char* url) {
    return url && (strncmp(url, "http://", 7) == 0 || strncmp(url, "https://", 8) == 0);
}

static void start_or_cancel_web_request(const char* url) {
    if (is_web_url(url)) {
        cos_web::begin(url);
        (void)http_client_start(url);
        cos_web::set_http_generation(http_client_generation());
    } else {
        http_client_cancel();
        cos_web::begin(nullptr);
    }
}

static void append_char(char* out, size_t out_sz, size_t* used, char c) {
    if (*used + 1 >= out_sz) return;
    out[(*used)++] = c;
    out[*used] = '\0';
}

static void normalize_input_url(const char* raw, char* out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    out[0] = '\0';
    if (!raw) raw = "";

    while (*raw == ' ' || *raw == '\t') raw++;
    size_t raw_len = strlen(raw);
    while (raw_len && (raw[raw_len - 1] == ' ' || raw[raw_len - 1] == '\t')) raw_len--;
    if (!raw_len) {
        strncpy(out, "about:home", out_sz - 1);
        out[out_sz - 1] = '\0';
        return;
    }

    if (strncmp(raw, "about:", 6) == 0 ||
        strncmp(raw, "https://", 8) == 0 ||
        strncmp(raw, "http://", 7) == 0 ||
        strncmp(raw, "file://", 7) == 0 ||
        strncmp(raw, "search://", 9) == 0) {
        size_t n = raw_len < out_sz - 1 ? raw_len : out_sz - 1;
        memcpy(out, raw, n);
        out[n] = '\0';
        return;
    }

    if (input_has_host(raw, raw_len, "www.google.com") || input_has_host(raw, raw_len, "google.com")) {
        const char* host = input_has_host(raw, raw_len, "www.google.com") ? "www.google.com" : "google.com";
        size_t host_len = strlen(host);
        static const char canonical[] = "https://www.google.com";
        size_t used = 0;
        for (size_t i = 0; canonical[i]; i++) append_char(out, out_sz, &used, canonical[i]);
        for (size_t i = host_len; i < raw_len; i++) append_char(out, out_sz, &used, raw[i]);
        return;
    }

    if (input_has_host(raw, raw_len, "www.mozilla.org") || input_has_host(raw, raw_len, "mozilla.org")) {
        strncpy(out, "https://www.mozilla.org", out_sz - 1);
        out[out_sz - 1] = '\0';
    } else if (input_has_host(raw, raw_len, "www.ubuntu.com") || input_has_host(raw, raw_len, "ubuntu.com")) {
        strncpy(out, "https://ubuntu.com", out_sz - 1);
        out[out_sz - 1] = '\0';
    } else if (input_has_host(raw, raw_len, "www.github.com") || input_has_host(raw, raw_len, "github.com")) {
        strncpy(out, "https://github.com/ehekufa/C_OS", out_sz - 1);
        out[out_sz - 1] = '\0';
    } else if (raw[0] == '/') {
        size_t used = 0;
        static const char prefix[] = "file://";
        for (size_t i = 0; prefix[i]; i++) append_char(out, out_sz, &used, prefix[i]);
        for (size_t i = 0; i < raw_len; i++) append_char(out, out_sz, &used, raw[i]);
    } else {
        static const char prefix[] = "https://www.google.com/search?q=";
        static const char hex[] = "0123456789ABCDEF";
        size_t used = 0;
        for (size_t i = 0; prefix[i]; i++) append_char(out, out_sz, &used, prefix[i]);
        for (size_t i = 0; i < raw_len && used + 1 < out_sz; i++) {
            unsigned char c = (unsigned char)raw[i];
            bool unreserved = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                              (c >= '0' && c <= '9') || c == '-' || c == '_' ||
                              c == '.' || c == '~';
            if (c == ' ') {
                append_char(out, out_sz, &used, '+');
            } else if (unreserved) {
                append_char(out, out_sz, &used, (char)c);
            } else {
                if (used + 3 >= out_sz) break;
                append_char(out, out_sz, &used, '%');
                append_char(out, out_sz, &used, hex[c >> 4]);
                append_char(out, out_sz, &used, hex[c & 0x0F]);
            }
        }
    }
}

static void ff_push_url(int tab_idx, const char* raw_url, bool push_hist = true) {
    if (tab_idx < 0 || tab_idx >= g_ff.tab_count) return;
    FfTab& t = g_ff.tabs[tab_idx];

    char norm[sizeof(t.url)];
    normalize_input_url(raw_url, norm, sizeof(norm));
    strncpy(t.url, norm, sizeof(t.url) - 1);
    t.url[sizeof(t.url) - 1] = '\0';

    strncpy(t.title, title_for_url(t.url), sizeof(t.title) - 1);
    t.title[sizeof(t.title) - 1] = '\0';
    if (tab_idx == g_ff.active_tab) start_or_cancel_web_request(t.url);

    if (push_hist) {
        if (t.hist_pos + 1 < 8) {
            t.hist_pos++;
            strncpy(t.history[t.hist_pos], t.url, sizeof(t.history[t.hist_pos]) - 1);
            t.history[t.hist_pos][sizeof(t.history[t.hist_pos]) - 1] = '\0';
            t.hist_cnt = t.hist_pos + 1;
        }
    }
}

/* Event callbacks */
static void on_tab_select_cb(lv_event_t* e) {
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx >= 0 && idx < g_ff.tab_count) {
        g_ff.active_tab = idx;
        start_or_cancel_web_request(g_ff.tabs[idx].url);
        ff_render_all();
    }
}

static void on_tab_close_cb(lv_event_t* e) {
    lv_event_stop_bubbling(e);
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (g_ff.tab_count <= 1) {
        ff_push_url(0, "about:home");
        ff_render_all();
        return;
    }
    for (int i = idx; i < g_ff.tab_count - 1; i++) {
        g_ff.tabs[i] = g_ff.tabs[i + 1];
    }
    g_ff.tab_count--;
    if (g_ff.active_tab >= g_ff.tab_count) g_ff.active_tab = g_ff.tab_count - 1;
    start_or_cancel_web_request(g_ff.tabs[g_ff.active_tab].url);
    ff_render_all();
}

static void on_new_tab_cb(lv_event_t* e) {
    (void)e;
    if (g_ff.tab_count >= 5) return;
    int idx = g_ff.tab_count++;
    memset(&g_ff.tabs[idx], 0, sizeof(FfTab));
    g_ff.tabs[idx].hist_pos = -1;
    ff_push_url(idx, "about:home");
    g_ff.active_tab = idx;
    start_or_cancel_web_request(g_ff.tabs[idx].url);
    ff_render_all();
}

static void on_nav_link_cb(lv_event_t* e) {
    const char* target = (const char*)lv_event_get_user_data(e);
    if (target) {
        ff_push_url(g_ff.active_tab, target);
        ff_render_all();
    }
}

static void on_back_cb(lv_event_t* e) {
    (void)e;
    FfTab& t = g_ff.tabs[g_ff.active_tab];
    if (t.hist_pos > 0) {
        t.hist_pos--;
        ff_push_url(g_ff.active_tab, t.history[t.hist_pos], false);
        ff_render_all();
    }
}

static void on_fwd_cb(lv_event_t* e) {
    (void)e;
    FfTab& t = g_ff.tabs[g_ff.active_tab];
    if (t.hist_pos + 1 < t.hist_cnt) {
        t.hist_pos++;
        ff_push_url(g_ff.active_tab, t.history[t.hist_pos], false);
        ff_render_all();
    }
}

static void on_reload_cb(lv_event_t* e) {
    (void)e;
    start_or_cancel_web_request(g_ff.tabs[g_ff.active_tab].url);
    ff_render_all();
}

static void on_url_ta_event(lv_event_t* e) {
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t* ta = (lv_obj_t*)lv_event_get_target(e);
    if (code == LV_EVENT_CLICKED) {
        cos_lvgl::focus_textarea(ta);
    } else if (code == LV_EVENT_READY) {
        const char* txt = lv_textarea_get_text(ta);
        ff_push_url(g_ff.active_tab, txt);
        ff_render_all();
    }
}

static void on_go_btn_cb(lv_event_t* e) {
    (void)e;
    if (!g_ff.url_ta) return;
    ff_push_url(g_ff.active_tab, lv_textarea_get_text(g_ff.url_ta));
    ff_render_all();
}

static void on_home_search_cb(lv_event_t* e) {
    (void)e;
    if (!g_ff.home_search_ta) return;
    const char* q = lv_textarea_get_text(g_ff.home_search_ta);
    if (q && q[0]) {
        ff_push_url(g_ff.active_tab, q);
        ff_render_all();
    }
}

static void on_star_toggle_cb(lv_event_t* e) {
    (void)e;
    FfTab& t = g_ff.tabs[g_ff.active_tab];
    t.bookmarked = !t.bookmarked;
    if (g_ff.star_img) {
        lv_image_set_src(g_ff.star_img, cos_svg::star_18(t.bookmarked));
    }
}

static void on_gh_star_cb(lv_event_t* e) {
    (void)e;
    g_ff.gh_starred = !g_ff.gh_starred;
    g_ff.gh_stars += g_ff.gh_starred ? 1 : -1;
    ff_render_all();
}

static void on_open_editor_cb(lv_event_t* e) {
    (void)e;
    cos_desktop::open_or_focus_app(ICON_EDITOR);
}

static lv_obj_t* make_pill_btn(lv_obj_t* parent, const char* label_txt,
                               uint32_t bg_hex, uint32_t fg_hex,
                               lv_event_cb_t cb, void* user_data) {
    const cos_lvgl::Fonts& f = cos_lvgl::fonts();
    lv_obj_t* btn = lv_button_create(parent);
    lv_obj_set_style_bg_color(btn, lv_color_hex(bg_hex), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_pad_hor(btn, 14, 0);
    lv_obj_set_style_pad_ver(btn, 7, 0);
    if (cb) lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, user_data);

    lv_obj_t* lbl = lv_label_create(btn);
    lv_label_set_text(lbl, label_txt);
    lv_obj_set_style_text_font(lbl, f.med_13, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(fg_hex), 0);
    return btn;
}

static lv_obj_t* make_card(lv_obj_t* parent, int32_t w_pct, uint32_t bg_hex, uint32_t border_hex) {
    lv_obj_t* card = lv_obj_create(parent);
    if (w_pct > 0) lv_obj_set_width(card, lv_pct(w_pct));
    lv_obj_set_height(card, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(card, lv_color_hex(bg_hex), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(card, 16, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(border_hex), 0);
    lv_obj_set_style_pad_all(card, 18, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(card, 8, 0);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    return card;
}

/* Parse simple HTML tags from VFS file into clean LVGL labels */
static void render_vfs_html_page(lv_obj_t* vp, const char* vfs_path, bool dark) {
    const cos_lvgl::Fonts& f = cos_lvgl::fonts();
    uint32_t card_bg = dark ? 0x23222B : 0xFFFFFF;
    uint32_t bdr_col = dark ? 0x3A3846 : 0xE2E0EC;
    uint32_t fg_main = dark ? 0xF5F4FA : 0x1C1B22;
    uint32_t fg_sub  = dark ? 0xB8B5C6 : 0x5B586B;

    /* Banner showing live VFS source + Edit in Text Editor button */
    lv_obj_t* bar = make_card(vp, 100, dark ? 0x2B2540 : 0xEFE9FF, bdr_col);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(bar, 12, 0);

    char info[160];
    snprintf(info, sizeof(info), "Live RAMFS Document: %s  (edit in Text Editor & click Reload)", vfs_path);
    lv_obj_t* ilbl = lv_label_create(bar);
    lv_label_set_text(ilbl, info);
    lv_obj_set_style_text_font(ilbl, f.med_13, 0);
    lv_obj_set_style_text_color(ilbl, lv_color_hex(fg_main), 0);

    make_pill_btn(bar, "Edit HTML in Editor", 0x6750A4, 0xFFFFFF, on_open_editor_cb, nullptr);

    lv_obj_t* doc = make_card(vp, 100, card_bg, bdr_col);
    int vfs_idx = vfs_resolve(vfs_path, 0);
    const vfs_node_t* node = vfs_get_node(vfs_idx);
    if (!node || node->type != VFS_TYPE_FILE || !node->data ||
        (node->flags & VFS_NODE_FLAG_BINARY)) {
        lv_obj_t* err = lv_label_create(doc);
        lv_label_set_text(err, "404 File Not Found in C_OS RAMFS.");
        lv_obj_set_style_text_font(err, f.med_18, 0);
        lv_obj_set_style_text_color(err, lv_color_hex(0xE5484D), 0);
        return;
    }

    /* Line-by-line lightweight HTML tag stripper + semantic heading styling */
    const char* p = node->data;
    char line[256];
    char clean[256];
    while (*p) {
        size_t li = 0;
        while (*p && *p != '\n' && li + 1 < sizeof(line)) {
            line[li++] = *p++;
        }
        if (*p == '\n') p++;
        line[li] = '\0';

        bool is_h1 = (strstr(line, "<h1") != nullptr || strstr(line, "<title") != nullptr);
        bool is_h2 = (strstr(line, "<h2") != nullptr || strstr(line, "<h3") != nullptr);
        bool is_li = (strstr(line, "<li") != nullptr);
        if (strstr(line, "<!DOCTYPE") || strstr(line, "<html") || strstr(line, "</html") ||
            strstr(line, "<head") || strstr(line, "</head") || strstr(line, "<meta") ||
            strstr(line, "<style") || strstr(line, "</style") || strstr(line, "<body") ||
            strstr(line, "</body") || strstr(line, "<ul") || strstr(line, "</ul")) {
            continue;
        }
        if (strstr(line, "<title")) continue;

        size_t ci = 0;
        if (is_li) {
            clean[ci++] = ' ';
            clean[ci++] = '*';
            clean[ci++] = ' ';
        }
        bool in_tag = false;
        for (size_t i = 0; i < li && ci + 1 < sizeof(clean); i++) {
            if (line[i] == '<') { in_tag = true; continue; }
            if (line[i] == '>') { in_tag = false; continue; }
            if (!in_tag) clean[ci++] = line[i];
        }
        clean[ci] = '\0';

        /* Trim leading spaces */
        char* trimmed = clean;
        while (*trimmed == ' ' || *trimmed == '\t' || *trimmed == '\r') trimmed++;
        if (!*trimmed) continue;

        lv_obj_t* lbl = lv_label_create(doc);
        lv_obj_set_width(lbl, lv_pct(100));
        lv_label_set_long_mode(lbl, LV_LABEL_LONG_WRAP);
        lv_label_set_text(lbl, trimmed);
        if (is_h1) {
            lv_obj_set_style_text_font(lbl, f.med_28, 0);
            lv_obj_set_style_text_color(lbl, lv_color_hex(dark ? 0xD0BCFF : 0x5B3FA8), 0);
        } else if (is_h2) {
            lv_obj_set_style_text_font(lbl, f.med_18, 0);
            lv_obj_set_style_text_color(lbl, lv_color_hex(fg_main), 0);
        } else {
            lv_obj_set_style_text_font(lbl, f.reg_15, 0);
            lv_obj_set_style_text_color(lbl, lv_color_hex(is_li ? fg_main : fg_sub), 0);
        }
    }
}

static int hex_digit_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void decode_google_query(const char* url, char* out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    out[0] = '\0';
    const char* q = strstr(url, "?q=");
    if (!q) return;
    q += 3;

    size_t used = 0;
    while (*q && *q != '&' && used + 1 < out_sz) {
        if (*q == '+') {
            out[used++] = ' ';
            q++;
        } else if (*q == '%' && q[1] && q[2]) {
            int hi = hex_digit_value(q[1]);
            int lo = hex_digit_value(q[2]);
            if (hi >= 0 && lo >= 0) {
                out[used++] = (char)((hi << 4) | lo);
                q += 3;
            } else {
                out[used++] = *q++;
            }
        } else {
            out[used++] = *q++;
        }
    }
    out[used] = '\0';
}

static void render_google_page(lv_obj_t* vp, const char* url, bool dark,
                               const cos_lvgl::Fonts& f) {
    uint32_t card_bg = dark ? 0x262530 : 0xFFFFFF;
    uint32_t border = dark ? 0x3B3948 : 0xE2E0EC;
    uint32_t fg_main = dark ? 0xFBFBFE : 0x202124;
    uint32_t fg_sub = dark ? 0xB1AFBF : 0x5F6368;
    bool has_search = strstr(url, "/search?") != nullptr;
    char query[192];
    decode_google_query(url, query, sizeof(query));

    lv_obj_t* logo_row = lv_obj_create(vp);
    lv_obj_set_width(logo_row, lv_pct(90));
    lv_obj_set_height(logo_row, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(logo_row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(logo_row, 0, 0);
    lv_obj_set_style_pad_all(logo_row, 0, 0);
    lv_obj_set_flex_flow(logo_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(logo_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    static const char* google_letters[] = {"G", "o", "o", "g", "l", "e"};
    static const uint32_t google_colors[] = {
        0x4285F4, 0xEA4335, 0xFBBC05, 0x4285F4, 0x34A853, 0xEA4335
    };
    for (int i = 0; i < 6; i++) {
        lv_obj_t* letter = lv_label_create(logo_row);
        lv_label_set_text(letter, google_letters[i]);
        lv_obj_set_style_text_font(letter, f.med_34, 0);
        lv_obj_set_style_text_color(letter, lv_color_hex(google_colors[i]), 0);
    }

    lv_obj_t* card = make_card(vp, 86, card_bg, border);
    if (has_search) {
        char heading[224];
        snprintf(heading, sizeof(heading), "Google Search for \"%s\"", query);
        lv_obj_t* title = lv_label_create(card);
        lv_label_set_text(title, heading);
        lv_obj_set_style_text_font(title, f.med_22, 0);
        lv_obj_set_style_text_color(title, lv_color_hex(fg_main), 0);

        lv_obj_t* target = lv_label_create(card);
        lv_label_set_long_mode(target, LV_LABEL_LONG_WRAP);
        lv_label_set_text(target, "Destination: https://www.google.com/search");
        lv_obj_set_style_text_font(target, f.reg_15, 0);
        lv_obj_set_style_text_color(target, lv_color_hex(fg_sub), 0);
    } else {
        lv_obj_t* title = lv_label_create(card);
        lv_label_set_text(title, "Google.com");
        lv_obj_set_style_text_font(title, f.med_22, 0);
        lv_obj_set_style_text_color(title, lv_color_hex(fg_main), 0);

        lv_obj_t* prompt = lv_label_create(card);
        lv_obj_set_width(prompt, lv_pct(100));
        lv_label_set_long_mode(prompt, LV_LABEL_LONG_WRAP);
        lv_label_set_text(prompt, "Enter a search in Firefox Home or the address bar to send it to Google.");
        lv_obj_set_style_text_font(prompt, f.reg_15, 0);
        lv_obj_set_style_text_color(prompt, lv_color_hex(fg_sub), 0);
    }

    lv_obj_t* note = lv_label_create(card);
    lv_obj_set_width(note, lv_pct(100));
    lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
    lv_label_set_text(note,
        "The Google address is ready, but live search results need internet networking, which this bare-metal build does not yet provide.");
    lv_obj_set_style_text_font(note, f.reg_14, 0);
    lv_obj_set_style_text_color(note, lv_color_hex(fg_sub), 0);
}

static void render_remote_web_page(lv_obj_t* vp, const char* url, bool dark,
                                   const cos_lvgl::Fonts& f) {
    uint32_t card_bg = dark ? 0x262530 : 0xFFFFFF;
    uint32_t border = dark ? 0x3B3948 : 0xE2E0EC;
    uint32_t fg_main = dark ? 0xFBFBFE : 0x202124;
    uint32_t fg_sub = dark ? 0xB1AFBF : 0x5F6368;

    lv_obj_set_style_bg_image_src(vp, nullptr, 0);
    lv_obj_set_style_bg_color(vp, lv_color_hex(dark ? 0x1C1B22 : 0xF9F9FB), 0);
    lv_obj_set_style_bg_opa(vp, LV_OPA_COVER, 0);

    lv_obj_t* status_card = make_card(vp, 100, card_bg, border);
    lv_obj_set_flex_flow(status_card, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(status_card, LV_FLEX_ALIGN_SPACE_BETWEEN,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(status_card, 10, 0);

    lv_obj_t* heading = lv_label_create(status_card);
    lv_label_set_text(heading, cos_web::has_document() ? cos_web::title() : "Connecting to site");
    lv_obj_set_style_text_font(heading, f.med_15, 0);
    lv_obj_set_style_text_color(heading, lv_color_hex(fg_main), 0);

    char status[256];
    if (http_client_state() == HTTP_CLIENT_COMPLETE) {
        snprintf(status, sizeof(status), "HTTP %d  •  %s  •  %s",
                 http_client_response_code(), http_client_is_secure() ? "HTTPS" : "HTTP",
                 cos_web::status_text());
    } else {
        snprintf(status, sizeof(status), "%s  •  %s  •  %s",
                 http_client_state_text(), cos_web::status_text(), network_status_text());
    }
    lv_obj_t* state_label = lv_label_create(status_card);
    lv_label_set_long_mode(state_label, LV_LABEL_LONG_WRAP);
    lv_label_set_text(state_label, status);
    lv_obj_set_style_text_font(state_label, f.reg_12, 0);
    lv_obj_set_style_text_color(state_label, lv_color_hex(
        http_client_state() == HTTP_CLIENT_ERROR ||
        http_client_state() == HTTP_CLIENT_HTTPS_UNSUPPORTED ? 0xD04A4A : fg_sub), 0);

    lv_obj_t* address = lv_label_create(status_card);
    lv_label_set_long_mode(address, LV_LABEL_LONG_DOT);
    lv_obj_set_width(address, lv_pct(100));
    lv_label_set_text(address, url ? url : "");
    lv_obj_set_style_text_font(address, f.reg_12, 0);
    lv_obj_set_style_text_color(address, lv_color_hex(fg_sub), 0);

    if (cos_web::has_document()) {
        lv_obj_t* body = lv_label_create(vp);
        lv_obj_set_width(body, lv_pct(100));
        lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
        lv_label_set_text(body, cos_web::document_text());
        lv_obj_set_style_text_font(body, f.reg_14, 0);
        lv_obj_set_style_text_color(body, lv_color_hex(fg_main), 0);

        for (int i = 0; i < cos_web::link_count(); ++i) {
            const char* url_text = cos_web::link_url(i);
            if (!url_text || !url_text[0]) continue;
            lv_obj_t* link = lv_label_create(vp);
            lv_obj_set_width(link, lv_pct(100));
            lv_label_set_long_mode(link, LV_LABEL_LONG_WRAP);
            lv_label_set_text(link, cos_web::link_text(i));
            lv_obj_set_style_text_font(link, f.reg_14, 0);
            lv_obj_set_style_text_color(link, lv_color_hex(dark ? 0xBCA4FF : 0x5836B0), 0);
            lv_obj_add_flag(link, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(link, on_nav_link_cb, LV_EVENT_CLICKED, (void*)url_text);
        }
    } else {
        lv_obj_t* note = lv_label_create(vp);
        lv_obj_set_width(note, lv_pct(100));
        lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
        const char* message = http_client_state() == HTTP_CLIENT_ERROR ||
                              http_client_state() == HTTP_CLIENT_HTTPS_UNSUPPORTED
                            ? http_client_state_text()
                            : "Loading the document and its page resources. v86 previews need an active network relay and DHCP lease.";
        lv_label_set_text(note, message);
        lv_obj_set_style_text_font(note, f.reg_14, 0);
        lv_obj_set_style_text_color(note, lv_color_hex(fg_sub), 0);
    }
}

static void ff_http_refresh_timer(lv_timer_t* timer) {
    (void)timer;
    if (!g_ff.root || g_ff.active_tab < 0 || g_ff.active_tab >= g_ff.tab_count) return;
    const char* url = g_ff.tabs[g_ff.active_tab].url;
    if (!is_web_url(url)) return;

    static uint32_t last_generation = 0xFFFFFFFFU;
    static int last_state = -1;
    static uint32_t handled_terminal_generation = 0xFFFFFFFFU;
    bool changed = false;
    uint32_t generation = http_client_generation();
    http_client_state_t state = http_client_state();

    bool terminal = state == HTTP_CLIENT_COMPLETE || state == HTTP_CLIENT_ERROR ||
                    state == HTTP_CLIENT_HTTPS_UNSUPPORTED || state == HTTP_CLIENT_REDIRECT;
    if (terminal && generation != handled_terminal_generation) {
        size_t body_length = 0;
        const char* body = http_client_response_body(&body_length);
        cos_web::on_http_result(generation, state, http_client_current_url(),
                                http_client_content_type(), body, body_length,
                                http_client_response_truncated());
        handled_terminal_generation = generation;
        changed = true;
    }

    char resource[1024];
    if (cos_web::next_resource_url(resource, sizeof(resource))) {
        (void)http_client_start(resource);
        cos_web::set_http_generation(http_client_generation());
        changed = true;
    }

    if (cos_web::has_document()) {
        FfTab& active = g_ff.tabs[g_ff.active_tab];
        const char* page_title = cos_web::title();
        strncpy(active.title, page_title, sizeof(active.title) - 1);
        active.title[sizeof(active.title) - 1] = '\0';
    }

    generation = http_client_generation();
    state = http_client_state();
    if (generation != last_generation || (int)state != last_state) {
        last_generation = generation;
        last_state = (int)state;
        changed = true;
    }
    if (changed) ff_render_all();
}

static void render_viewport_content() {
    if (!g_ff.viewport) return;
    lv_obj_clean(g_ff.viewport);
    g_ff.home_search_ta = nullptr;

    const cos_lvgl::Fonts& f = cos_lvgl::fonts();
    bool dark = g_theme.dark_mode;
    uint32_t vp_bg   = dark ? 0x1C1B22 : 0xF9F9FB;
    uint32_t card_bg = dark ? 0x262530 : 0xFFFFFF;
    uint32_t bdr_col = dark ? 0x3B3948 : 0xE2E0EC;
    uint32_t fg_main = dark ? 0xFBFbfe : 0x15141A;
    uint32_t fg_sub  = dark ? 0xB1AFBF : 0x5B5B66;

    lv_obj_set_style_bg_color(g_ff.viewport, lv_color_hex(vp_bg), 0);

    const char* url = g_ff.tabs[g_ff.active_tab].url;

    /* Remote HTTP/HTTPS documents are fetched asynchronously and rendered as pages. */
    if (is_web_url(url)) {
        render_remote_web_page(g_ff.viewport, url, dark, f);
        return;
    }

    /* 1. FIREFOX HOME (about:home / about:newtab) */
    if (strcmp(url, "about:home") == 0 || strcmp(url, "about:newtab") == 0) {
        lv_obj_t* hero = lv_obj_create(g_ff.viewport);
        lv_obj_set_width(hero, lv_pct(100));
        lv_obj_set_height(hero, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(hero, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(hero, 0, 0);
        lv_obj_set_style_pad_ver(hero, 12, 0);
        lv_obj_set_flex_flow(hero, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(hero, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(hero, 16, 0);
        lv_obj_remove_flag(hero, LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t* logo = lv_image_create(hero);
        lv_image_set_src(logo, cos_svg::firefox_logo_76());

        lv_obj_t* brand = lv_label_create(hero);
        lv_label_set_text(brand, "Firefox");
        lv_obj_set_style_text_font(brand, f.med_34, 0);
        lv_obj_set_style_text_color(brand, lv_color_hex(fg_main), 0);

        /* Search box row */
        lv_obj_t* srow = make_card(g_ff.viewport, 86, card_bg, bdr_col);
        lv_obj_set_flex_flow(srow, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(srow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_radius(srow, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_pad_hor(srow, 18, 0);
        lv_obj_set_style_pad_ver(srow, 6, 0);

        lv_obj_t* s_icon = lv_image_create(srow);
        lv_image_set_src(s_icon, cos_svg::firefox_logo_24());

        g_ff.home_search_ta = lv_textarea_create(srow);
        lv_textarea_set_one_line(g_ff.home_search_ta, true);
        lv_textarea_set_placeholder_text(g_ff.home_search_ta, "Search Google or enter address...");
        lv_obj_set_flex_grow(g_ff.home_search_ta, 1);
        lv_obj_set_style_bg_opa(g_ff.home_search_ta, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(g_ff.home_search_ta, 0, 0);
        lv_obj_set_style_text_font(g_ff.home_search_ta, f.reg_15, 0);
        lv_obj_set_style_text_color(g_ff.home_search_ta, lv_color_hex(fg_main), 0);
        lv_obj_add_event_cb(g_ff.home_search_ta, on_url_ta_event, LV_EVENT_ALL, nullptr);

        make_pill_btn(srow, "Search", 0x7542E5, 0xFFFFFF, on_home_search_cb, nullptr);

        /* Pinned Sites Grid */
        lv_obj_t* grid = lv_obj_create(g_ff.viewport);
        lv_obj_set_width(grid, lv_pct(92));
        lv_obj_set_height(grid, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(grid, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(grid, 0, 0);
        lv_obj_set_style_pad_all(grid, 4, 0);
        lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
        lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(grid, 14, 0);
        lv_obj_set_style_pad_row(grid, 14, 0);
        lv_obj_remove_flag(grid, LV_OBJ_FLAG_SCROLLABLE);

        struct Shortcut { const char* name; const char* sub; const char* link; uint32_t badge; };
        static const Shortcut sc[7] = {
            {"Mozilla",     "mozilla.org",       "https://www.mozilla.org",         0x7542E5},
            {"Ubuntu 25.10","ubuntu.com",        "https://ubuntu.com",              0xE95420},
            {"C_OS GitHub", "ehekufa/C_OS",      "https://github.com/ehekufa/C_OS", 0x24292F},
            {"HTTP Test",   "neverssl.com",      "http://neverssl.com",             0x00875A},
            {"Local HTML",  "/home/user/index",  "file:///home/user/index.html",    0x00875A},
            {"Preferences", "about:config",      "about:config",                    0x0060DF},
            {"Diagnostics", "about:support",     "about:support",                   0x952BB9}
        };
        for (int i = 0; i < 7; i++) {
            lv_obj_t* tile = lv_button_create(grid);
            lv_obj_set_size(tile, 210, 82);
            lv_obj_set_style_bg_color(tile, lv_color_hex(card_bg), 0);
            lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(tile, 16, 0);
            lv_obj_set_style_border_width(tile, 1, 0);
            lv_obj_set_style_border_color(tile, lv_color_hex(bdr_col), 0);
            lv_obj_set_style_shadow_width(tile, 0, 0);
            lv_obj_set_flex_flow(tile, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(tile, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_column(tile, 12, 0);
            lv_obj_add_event_cb(tile, on_nav_link_cb, LV_EVENT_CLICKED, (void*)sc[i].link);

            lv_obj_t* badge = lv_obj_create(tile);
            lv_obj_set_size(badge, 42, 42);
            lv_obj_set_style_radius(badge, 12, 0);
            lv_obj_set_style_bg_color(badge, lv_color_hex(sc[i].badge), 0);
            lv_obj_set_style_border_width(badge, 0, 0);
            lv_obj_remove_flag(badge, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_remove_flag(badge, LV_OBJ_FLAG_SCROLLABLE);

            char ini[2] = { sc[i].name[0], '\0' };
            lv_obj_t* il = lv_label_create(badge);
            lv_label_set_text(il, ini);
            lv_obj_set_style_text_font(il, f.med_18, 0);
            lv_obj_set_style_text_color(il, lv_color_hex(0xFFFFFF), 0);
            lv_obj_center(il);

            lv_obj_t* tcol = lv_obj_create(tile);
            lv_obj_set_size(tcol, 130, LV_SIZE_CONTENT);
            lv_obj_set_style_bg_opa(tcol, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_width(tcol, 0, 0);
            lv_obj_set_style_pad_all(tcol, 0, 0);
            lv_obj_set_flex_flow(tcol, LV_FLEX_FLOW_COLUMN);
            lv_obj_remove_flag(tcol, LV_OBJ_FLAG_CLICKABLE);

            lv_obj_t* nl = lv_label_create(tcol);
            lv_label_set_text(nl, sc[i].name);
            lv_obj_set_style_text_font(nl, f.med_15, 0);
            lv_obj_set_style_text_color(nl, lv_color_hex(fg_main), 0);

            lv_obj_t* sl = lv_label_create(tcol);
            lv_label_set_text(sl, sc[i].sub);
            lv_obj_set_style_text_font(sl, f.reg_12, 0);
            lv_obj_set_style_text_color(sl, lv_color_hex(fg_sub), 0);
        }

        /* Privacy Shield card */
        lv_obj_t* priv = make_card(g_ff.viewport, 86, dark ? 0x251F38 : 0xF2ECFF, bdr_col);
        lv_obj_set_flex_flow(priv, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(priv, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(priv, 14, 0);

        lv_obj_t* sh = lv_image_create(priv);
        lv_image_set_src(sh, cos_svg::shield_18());

        lv_obj_t* plbl = lv_label_create(priv);
        lv_label_set_text(plbl,
            "Firefox Enhanced Tracking Protection: STRICT  •  Powered by LVGL v9.6.0 + PlutoVG 1.3.3 SVG Engine");
        lv_obj_set_style_text_font(plbl, f.med_13, 0);
        lv_obj_set_style_text_color(plbl, lv_color_hex(fg_main), 0);
        return;
    }

    if (is_google_url(url)) {
        render_google_page(g_ff.viewport, url, dark, f);
        return;
    }
    if (strncmp(url, "search://", 9) == 0) {
        char google_url[sizeof(g_ff.tabs[0].url)];
        normalize_input_url(url + 9, google_url, sizeof(google_url));
        render_google_page(g_ff.viewport, google_url, dark, f);
        return;
    }

    /* 2. MOZILLA.ORG */
    if (strncmp(url, "https://www.mozilla.org", 23) == 0) {
        lv_obj_t* hero = make_card(g_ff.viewport, 96, 0x20123A, 0x4B2E83);
        lv_obj_set_style_pad_all(hero, 26, 0);

        lv_obj_t* h1 = lv_label_create(hero);
        lv_label_set_text(h1, "Internet for people, not profit.");
        lv_obj_set_style_text_font(h1, f.med_28, 0);
        lv_obj_set_style_text_color(h1, lv_color_hex(0xFFFFFF), 0);

        lv_obj_t* p1 = lv_label_create(hero);
        lv_obj_set_width(p1, lv_pct(100));
        lv_label_set_long_mode(p1, LV_LABEL_LONG_WRAP);
        lv_label_set_text(p1,
            "Firefox Quantum on C_OS renders smooth vector UI, Ubuntu TrueType typography via LVGL TinyTTF, "
            "and W3C SVG vector paths via PlutoVG 1.3.3 — 100% bare-metal x86 without a Linux kernel.");
        lv_obj_set_style_text_font(p1, f.reg_15, 0);
        lv_obj_set_style_text_color(p1, lv_color_hex(0xE2D6FF), 0);

        lv_obj_t* brow = lv_obj_create(hero);
        lv_obj_set_size(brow, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(brow, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(brow, 0, 0);
        lv_obj_set_style_pad_all(brow, 0, 0);
        lv_obj_set_flex_flow(brow, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_column(brow, 12, 0);
        make_pill_btn(brow, "Explore C_OS on GitHub", 0xFF7139, 0xFFFFFF,
                      on_nav_link_cb, (void*)"https://github.com/ehekufa/C_OS");
        make_pill_btn(brow, "Open Local VFS HTML", 0x7542E5, 0xFFFFFF,
                      on_nav_link_cb, (void*)"file:///home/user/index.html");

        lv_obj_t* feat = make_card(g_ff.viewport, 96, card_bg, bdr_col);
        lv_obj_t* fh = lv_label_create(feat);
        lv_label_set_text(fh, "Why Firefox + LVGL v9.6 on Bare-Metal C_OS?");
        lv_obj_set_style_text_font(fh, f.med_18, 0);
        lv_obj_set_style_text_color(fh, lv_color_hex(fg_main), 0);

        lv_obj_t* fp = lv_label_create(feat);
        lv_obj_set_width(fp, lv_pct(100));
        lv_label_set_long_mode(fp, LV_LABEL_LONG_WRAP);
        lv_label_set_text(fp,
            "• Real LVGL v9.6.0 widget tree with flexbox layout, anti-aliased rounded rects, and smooth scrolling\n"
            "• PlutoVG 1.3.3 analytical FreeType ftgrays scanline rasterizer for W3C SVG icons & gradients\n"
            "• Live VFS HTML document rendering from /home/user/index.html");
        lv_obj_set_style_text_font(fp, f.reg_15, 0);
        lv_obj_set_style_text_color(fp, lv_color_hex(fg_sub), 0);
        return;
    }

    /* 3. UBUNTU.COM */
    if (strncmp(url, "https://ubuntu.com", 18) == 0) {
        lv_obj_t* hero = make_card(g_ff.viewport, 96, 0x77216F, 0xE95420);
        lv_obj_set_style_pad_all(hero, 26, 0);

        lv_obj_t* h1 = lv_label_create(hero);
        lv_label_set_text(h1, "Ubuntu 25.10 'Questing Quokka' Open-Source Heritage");
        lv_obj_set_style_text_font(h1, f.med_28, 0);
        lv_obj_set_style_text_color(h1, lv_color_hex(0xFFFFFF), 0);

        lv_obj_t* p1 = lv_label_create(hero);
        lv_obj_set_width(p1, lv_pct(100));
        lv_label_set_long_mode(p1, LV_LABEL_LONG_WRAP);
        lv_label_set_text(p1,
            "C_OS embeds authentic Ubuntu Regular, Ubuntu Medium, and Ubuntu Mono TrueType (.ttf) fonts "
            "with full Latin + Cyrillic glyph coverage, plus official Ubuntu Yaru W3C SVG vector iconography.");
        lv_obj_set_style_text_font(p1, f.reg_15, 0);
        lv_obj_set_style_text_color(p1, lv_color_hex(0xFFE8DC), 0);

        make_pill_btn(hero, "Inspect Graphics Pipeline (about:support)", 0xE95420, 0xFFFFFF,
                      on_nav_link_cb, (void*)"about:support");
        return;
    }

    /* 4. GITHUB.COM/EHEKUFA/C_OS */
    if (strncmp(url, "https://github.com", 18) == 0) {
        lv_obj_t* head = make_card(g_ff.viewport, 96, card_bg, bdr_col);
        lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

        lv_obj_t* rtitle = lv_label_create(head);
        lv_label_set_text(rtitle, "ehekufa / C_OS   [Public]   branch: arena/91cca4ba-c-os");
        lv_obj_set_style_text_font(rtitle, f.med_18, 0);
        lv_obj_set_style_text_color(rtitle, lv_color_hex(dark ? 0x58A6FF : 0x0969DA), 0);

        char star_txt[40];
        snprintf(star_txt, sizeof(star_txt), "%s %d stars", g_ff.gh_starred ? "Starred" : "Star", g_ff.gh_stars);
        make_pill_btn(head, star_txt, g_ff.gh_starred ? 0x238636 : 0x30363D, 0xFFFFFF, on_gh_star_cb, nullptr);

        lv_obj_t* tree = make_card(g_ff.viewport, 96, card_bg, bdr_col);
        static const char* rows[] = {
            "boot/                 Multiboot 1/2 x86 entry, x87 FPU fninit & embedded Ubuntu .ttf",
            "kernel/               GDT/IDT, 96 MiB heap, Full HD 1920x1080x32 BGA, PS/2, RAMFS",
            "third_party/lvgl/     Official LVGL v9.6.0 GUI engine + TinyTTF vector font renderer",
            "third_party/plutovg/  Official PlutoVG v1.3.3 2D W3C SVG & gradient vector engine",
            "gui/src/              C_OS desktop, native app showcase & C_OS Browser",
            ".github/workflows/    Automated GitHub Actions bootable GRUB c_os.iso build"
        };
        for (int i = 0; i < 6; i++) {
            lv_obj_t* r = lv_label_create(tree);
            lv_label_set_text(r, rows[i]);
            lv_obj_set_style_text_font(r, f.mono_14, 0);
            lv_obj_set_style_text_color(r, lv_color_hex(fg_main), 0);
        }
        return;
    }

    /* 5. LOCAL VFS HTML (file://...) */
    if (strncmp(url, "file://", 7) == 0) {
        render_vfs_html_page(g_ff.viewport, url + 7, dark);
        return;
    }

    /* 6. ABOUT:CONFIG & ABOUT:SUPPORT */
    if (strcmp(url, "about:config") == 0 || strcmp(url, "about:support") == 0) {
        const vbe_mode_t* vm = vbe_get_mode();
        lv_obj_t* diag = make_card(g_ff.viewport, 96, card_bg, bdr_col);

        lv_obj_t* dh = lv_label_create(diag);
        lv_label_set_text(dh, strcmp(url, "about:config") == 0
                              ? "Firefox Advanced Engine Preferences (about:config)"
                              : "Firefox Graphics & Kernel Diagnostics (about:support)");
        lv_obj_set_style_text_font(dh, f.med_22, 0);
        lv_obj_set_style_text_color(dh, lv_color_hex(fg_main), 0);

        char ip_text[20] = "Not assigned";
        (void)network_get_ipv4(ip_text, sizeof(ip_text));
        char buf[640];
        snprintf(buf, sizeof(buf),
            "Application:           Mozilla Firefox Quantum (C_OS Bare-Metal Edition)\n"
            "GUI Toolkit:           LVGL v9.6.0 (LV_USE_DRAW_SW + Flexbox + Partial Refresh)\n"
            "2D Vector / SVG:       PlutoVG v1.3.3 (FreeType ftgrays analytical AA)\n"
            "Font Rasterizer:       LVGL TinyTTF (Ubuntu-Regular / Medium / Mono .ttf)\n"
            "Display Framebuffer:   %ux%ux%u Linear Framebuffer (BGA / VBE)\n"
            "Kernel Heap Memory:    %u KB used / %u KB total\n"
            "Network:               %s\n"
            "IPv4 address:          %s",
            vm ? vm->width : 0, vm ? vm->height : 0, vm ? vm->bpp : 0,
            memory_get_used_bytes() / 1024U, memory_get_heap_size_bytes() / 1024U,
            network_status_text(), ip_text);

        lv_obj_t* dl = lv_label_create(diag);
        lv_label_set_text(dl, buf);
        lv_obj_set_style_text_font(dl, f.mono_14, 0);
        lv_obj_set_style_text_color(dl, lv_color_hex(fg_sub), 0);
        return;
    }

    /* Unsupported schemes stay local; remote navigation is HTTP or HTTPS only. */
    lv_obj_t* unavailable = make_card(g_ff.viewport, 96, card_bg, bdr_col);
    lv_obj_t* uh = lv_label_create(unavailable);
    lv_label_set_text(uh, "Page unavailable");
    lv_obj_set_style_text_font(uh, f.med_22, 0);
    lv_obj_set_style_text_color(uh, lv_color_hex(fg_main), 0);

    lv_obj_t* address = lv_label_create(unavailable);
    lv_obj_set_width(address, lv_pct(100));
    lv_label_set_long_mode(address, LV_LABEL_LONG_WRAP);
    lv_label_set_text(address, url);
    lv_obj_set_style_text_font(address, f.reg_15, 0);
    lv_obj_set_style_text_color(address, lv_color_hex(fg_sub), 0);

    lv_obj_t* reason = lv_label_create(unavailable);
    lv_obj_set_width(reason, lv_pct(100));
    lv_label_set_long_mode(reason, LV_LABEL_LONG_WRAP);
    lv_label_set_text(reason, "C_OS opens local VFS pages and supports HTTP/HTTPS. Internet access still needs an active v86 network relay and DHCP lease.");
    lv_obj_set_style_text_font(reason, f.reg_14, 0);
    lv_obj_set_style_text_color(reason, lv_color_hex(fg_sub), 0);
}

static void render_tabs_bar() {
    if (!g_ff.tab_strip) return;
    lv_obj_clean(g_ff.tab_strip);

    const cos_lvgl::Fonts& f = cos_lvgl::fonts();
    bool dark = g_theme.dark_mode;
    uint32_t strip_bg = dark ? 0x1C1B22 : 0xE4E2EE;
    uint32_t act_bg   = dark ? 0x353343 : 0xFFFFFF;
    uint32_t inact_bg = dark ? 0x25242F : 0xD6D3E4;
    uint32_t fg_col   = dark ? 0xFBFbfe : 0x18171E;

    lv_obj_set_style_bg_color(g_ff.tab_strip, lv_color_hex(strip_bg), 0);

    for (int i = 0; i < g_ff.tab_count; i++) {
        bool active = (i == g_ff.active_tab);
        lv_obj_t* tab = lv_button_create(g_ff.tab_strip);
        lv_obj_set_size(tab, 200, 34);
        lv_obj_set_style_bg_color(tab, lv_color_hex(active ? act_bg : inact_bg), 0);
        lv_obj_set_style_bg_opa(tab, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(tab, 10, 0);
        lv_obj_set_style_shadow_width(tab, 0, 0);
        lv_obj_set_style_pad_hor(tab, 10, 0);
        lv_obj_set_style_pad_ver(tab, 4, 0);
        lv_obj_set_flex_flow(tab, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(tab, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_add_event_cb(tab, on_tab_select_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);

        lv_obj_t* ic = lv_image_create(tab);
        lv_image_set_src(ic, cos_svg::firefox_logo_18());

        lv_obj_t* tl = lv_label_create(tab);
        lv_obj_set_width(tl, 128);
        lv_label_set_long_mode(tl, LV_LABEL_LONG_DOT);
        lv_label_set_text(tl, g_ff.tabs[i].title);
        lv_obj_set_style_text_font(tl, active ? f.med_13 : f.reg_12, 0);
        lv_obj_set_style_text_color(tl, lv_color_hex(fg_col), 0);

        lv_obj_t* xbtn = lv_button_create(tab);
        lv_obj_set_size(xbtn, 20, 20);
        lv_obj_set_style_radius(xbtn, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(xbtn, LV_OPA_20, 0);
        lv_obj_set_style_bg_color(xbtn, lv_color_hex(0x888899), 0);
        lv_obj_set_style_shadow_width(xbtn, 0, 0);
        lv_obj_set_style_pad_all(xbtn, 0, 0);
        lv_obj_add_event_cb(xbtn, on_tab_close_cb, LV_EVENT_CLICKED, (void*)(intptr_t)i);

        lv_obj_t* xl = lv_label_create(xbtn);
        lv_label_set_text(xl, LV_SYMBOL_CLOSE);
        lv_obj_set_style_text_font(xl, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(xl, lv_color_hex(fg_col), 0);
        lv_obj_center(xl);
    }

    if (g_ff.tab_count < 5) {
        lv_obj_t* add = lv_button_create(g_ff.tab_strip);
        lv_obj_set_size(add, 32, 32);
        lv_obj_set_style_radius(add, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(add, lv_color_hex(inact_bg), 0);
        lv_obj_set_style_shadow_width(add, 0, 0);
        lv_obj_add_event_cb(add, on_new_tab_cb, LV_EVENT_CLICKED, nullptr);

        lv_obj_t* pl = lv_label_create(add);
        lv_label_set_text(pl, LV_SYMBOL_PLUS);
        lv_obj_set_style_text_font(pl, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(pl, lv_color_hex(fg_col), 0);
        lv_obj_center(pl);
    }
}

static void ff_render_all() {
    if (!g_ff.root) return;
    bool dark = g_theme.dark_mode;
    lv_obj_set_style_bg_color(g_ff.nav_bar, lv_color_hex(dark ? 0x2B2A33 : 0xF0EEF6), 0);
    lv_obj_set_style_bg_color(g_ff.bm_bar,  lv_color_hex(dark ? 0x25242D : 0xEAE7F2), 0);
    lv_obj_set_style_bg_color(g_ff.url_pill,lv_color_hex(dark ? 0x1C1B22 : 0xFFFFFF), 0);
    lv_obj_set_style_text_color(g_ff.url_ta,lv_color_hex(dark ? 0xFBFbfe : 0x15141A), 0);

    FfTab& t = g_ff.tabs[g_ff.active_tab];
    if (strcmp(t.url, "about:home") == 0 || strcmp(t.url, "about:newtab") == 0) {
        lv_textarea_set_text(g_ff.url_ta, "");
    } else {
        lv_textarea_set_text(g_ff.url_ta, t.url);
    }
    if (g_ff.star_img) {
        lv_image_set_src(g_ff.star_img, cos_svg::star_18(t.bookmarked));
    }

    render_tabs_bar();
    render_viewport_content();
}

void build_firefox(lv_obj_t* content_root) {
    const cos_lvgl::Fonts& f = cos_lvgl::fonts();
    http_client_cancel();
    memset(&g_ff, 0, sizeof(g_ff));
    g_ff.root = content_root;
    g_ff.gh_stars = 128;
    g_ff.cfg_hw_accel = true;
    g_ff.cfg_strict_etp = true;
    g_ff.cfg_svg_aa = true;

    g_ff.tab_count = 2;
    g_ff.tabs[0].hist_pos = -1;
    ff_push_url(0, "about:home");
    g_ff.tabs[1].hist_pos = -1;
    ff_push_url(1, "file:///home/user/index.html");
    g_ff.active_tab = 0;

    lv_obj_set_style_pad_all(content_root, 0, 0);
    lv_obj_set_style_pad_row(content_root, 0, 0);
    lv_obj_set_flex_flow(content_root, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(content_root, LV_OBJ_FLAG_SCROLLABLE);

    /* 1. Proton Tab Strip */
    g_ff.tab_strip = lv_obj_create(content_root);
    lv_obj_set_size(g_ff.tab_strip, lv_pct(100), 42);
    lv_obj_set_style_radius(g_ff.tab_strip, 0, 0);
    lv_obj_set_style_border_width(g_ff.tab_strip, 0, 0);
    lv_obj_set_style_pad_hor(g_ff.tab_strip, 8, 0);
    lv_obj_set_style_pad_ver(g_ff.tab_strip, 4, 0);
    lv_obj_set_flex_flow(g_ff.tab_strip, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_ff.tab_strip, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g_ff.tab_strip, 6, 0);
    lv_obj_remove_flag(g_ff.tab_strip, LV_OBJ_FLAG_SCROLLABLE);

    /* 2. Navigation Bar + AwesomeBar */
    g_ff.nav_bar = lv_obj_create(content_root);
    lv_obj_set_size(g_ff.nav_bar, lv_pct(100), 46);
    lv_obj_set_style_radius(g_ff.nav_bar, 0, 0);
    lv_obj_set_style_border_width(g_ff.nav_bar, 0, 0);
    lv_obj_set_style_pad_hor(g_ff.nav_bar, 10, 0);
    lv_obj_set_style_pad_ver(g_ff.nav_bar, 5, 0);
    lv_obj_set_flex_flow(g_ff.nav_bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_ff.nav_bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g_ff.nav_bar, 6, 0);
    lv_obj_remove_flag(g_ff.nav_bar, LV_OBJ_FLAG_SCROLLABLE);

    struct NavBtn { const char* sym; lv_event_cb_t cb; void* ud; };
    NavBtn nbtns[4] = {
        {LV_SYMBOL_LEFT,    on_back_cb,     nullptr},
        {LV_SYMBOL_RIGHT,   on_fwd_cb,      nullptr},
        {LV_SYMBOL_REFRESH, on_reload_cb,   nullptr},
        {LV_SYMBOL_HOME,    on_nav_link_cb, (void*)"about:home"}
    };
    for (int i = 0; i < 4; i++) {
        lv_obj_t* b = lv_button_create(g_ff.nav_bar);
        lv_obj_set_size(b, 32, 32);
        lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(b, lv_color_hex(0x6E6A80), 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_20, 0);
        lv_obj_set_style_shadow_width(b, 0, 0);
        lv_obj_add_event_cb(b, nbtns[i].cb, LV_EVENT_CLICKED, nbtns[i].ud);

        lv_obj_t* l = lv_label_create(b);
        lv_label_set_text(l, nbtns[i].sym);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(l, lv_color_hex(g_theme.dark_mode ? 0xF5F4FA : 0x22202A), 0);
        lv_obj_center(l);
    }

    /* AwesomeBar pill */
    g_ff.url_pill = lv_obj_create(g_ff.nav_bar);
    lv_obj_set_height(g_ff.url_pill, 34);
    lv_obj_set_flex_grow(g_ff.url_pill, 1);
    lv_obj_set_style_radius(g_ff.url_pill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(g_ff.url_pill, 1, 0);
    lv_obj_set_style_border_color(g_ff.url_pill, lv_color_hex(0x7542E5), 0);
    lv_obj_set_style_pad_hor(g_ff.url_pill, 12, 0);
    lv_obj_set_style_pad_ver(g_ff.url_pill, 2, 0);
    lv_obj_set_flex_flow(g_ff.url_pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_ff.url_pill, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g_ff.url_pill, 8, 0);
    lv_obj_remove_flag(g_ff.url_pill, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* sh = lv_image_create(g_ff.url_pill);
    lv_image_set_src(sh, cos_svg::shield_18());

    lv_obj_t* lk = lv_image_create(g_ff.url_pill);
    lv_image_set_src(lk, cos_svg::lock_16());

    g_ff.url_ta = lv_textarea_create(g_ff.url_pill);
    lv_textarea_set_one_line(g_ff.url_ta, true);
    lv_textarea_set_placeholder_text(g_ff.url_ta, "Search Google or enter address...");
    lv_obj_set_flex_grow(g_ff.url_ta, 1);
    lv_obj_set_style_bg_opa(g_ff.url_ta, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(g_ff.url_ta, 0, 0);
    lv_obj_set_style_pad_ver(g_ff.url_ta, 2, 0);
    lv_obj_set_style_text_font(g_ff.url_ta, f.reg_14, 0);
    lv_obj_add_event_cb(g_ff.url_ta, on_url_ta_event, LV_EVENT_ALL, nullptr);

    lv_obj_t* sbtn = lv_button_create(g_ff.url_pill);
    lv_obj_set_size(sbtn, 24, 24);
    lv_obj_set_style_bg_opa(sbtn, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(sbtn, 0, 0);
    lv_obj_set_style_pad_all(sbtn, 0, 0);
    lv_obj_add_event_cb(sbtn, on_star_toggle_cb, LV_EVENT_CLICKED, nullptr);
    g_ff.star_img = lv_image_create(sbtn);
    lv_image_set_src(g_ff.star_img, cos_svg::star_18(false));
    lv_obj_center(g_ff.star_img);

    make_pill_btn(g_ff.nav_bar, "Go", 0x7542E5, 0xFFFFFF, on_go_btn_cb, nullptr);

    /* 3. Bookmarks Bar */
    g_ff.bm_bar = lv_obj_create(content_root);
    lv_obj_set_size(g_ff.bm_bar, lv_pct(100), 34);
    lv_obj_set_style_radius(g_ff.bm_bar, 0, 0);
    lv_obj_set_style_border_width(g_ff.bm_bar, 0, 0);
    lv_obj_set_style_pad_hor(g_ff.bm_bar, 10, 0);
    lv_obj_set_style_pad_ver(g_ff.bm_bar, 3, 0);
    lv_obj_set_flex_flow(g_ff.bm_bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_ff.bm_bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g_ff.bm_bar, 8, 0);
    lv_obj_remove_flag(g_ff.bm_bar, LV_OBJ_FLAG_SCROLLABLE);

    struct BmItem { const char* name; const char* url; };
    static const BmItem bms[6] = {
        {"Firefox Home", "about:home"},
        {"Mozilla.org",  "https://www.mozilla.org"},
        {"Ubuntu.com",   "https://ubuntu.com"},
        {"C_OS GitHub",  "https://github.com/ehekufa/C_OS"},
        {"Local HTML",   "file:///home/user/index.html"},
        {"about:support","about:support"}
    };
    for (int i = 0; i < 6; i++) {
        make_pill_btn(g_ff.bm_bar, bms[i].name,
                      g_theme.dark_mode ? 0x363445 : 0xDDD8EC,
                      g_theme.dark_mode ? 0xEEEAF8 : 0x242038,
                      on_nav_link_cb, (void*)bms[i].url);
    }

    /* 4. Scrollable Web Viewport */
    g_ff.viewport = lv_obj_create(content_root);
    lv_obj_set_width(g_ff.viewport, lv_pct(100));
    lv_obj_set_flex_grow(g_ff.viewport, 1);
    lv_obj_set_style_radius(g_ff.viewport, 0, 0);
    lv_obj_set_style_border_width(g_ff.viewport, 0, 0);
    lv_obj_set_style_pad_all(g_ff.viewport, 18, 0);
    lv_obj_set_flex_flow(g_ff.viewport, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(g_ff.viewport, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(g_ff.viewport, 14, 0);

    ff_render_all();
    static lv_timer_t* network_refresh_timer = nullptr;
    if (!network_refresh_timer) network_refresh_timer = lv_timer_create(ff_http_refresh_timer, 250, nullptr);
}

void firefox_navigate(const char* url) {
    if (!g_ff.root) return;
    ff_push_url(g_ff.active_tab, url);
    ff_render_all();
}

void restyle_firefox() {
    if (!g_ff.root) return;
    ff_render_all();
}

} // namespace cos_apps
