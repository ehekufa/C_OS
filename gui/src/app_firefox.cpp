#include "apps.hpp"
#include "desktop.hpp"
#include "theme.hpp"
#include "icons.hpp"
#include "font.hpp"
#include "vector2d.hpp"
#include "math_util.hpp"
#include "vfs.h"
#include "vbe.h"
#include "pmm.h"
#include "cpu.h"
#include "string.h"

/*
 * Built-in Mozilla Firefox Quantum Browser for C_OS
 * - Multi-tab Proton UI (up to 5 open tabs, '+' New Tab, 'x' Close Tab)
 * - Per-tab Back / Forward / Reload / Home navigation history
 * - Interactive AwesomeBar (Enhanced Tracking Protection shield, HTTPS lock, URL/Search input, Star bookmark)
 * - One-click Bookmarks Toolbar
 * - Built-in Pages & Live VFS HTML Engine:
 *     * about:home                     — Firefox Start Page (76px Vector Firefox Logo, Search, 6 Top Sites, Privacy Shield)
 *     * https://mozilla.org            — Mozilla Firefox Quantum for C_OS Showcase
 *     * https://ubuntu.com             — Ubuntu Yaru & FreeType/Cairo Vector Rendering Architecture
 *     * https://github.com/ehekufa/C_OS— Interactive GitHub Repository Explorer + Star Button
 *     * file:///home/user/index.html   — Live HTML Parser & Renderer directly from C_OS RAMFS!
 *     * about:config                   — Interactive Firefox Preferences (live toggles including OS Dark/Language)
 *     * about:support                  — Live Hardware, Framebuffer & Kernel Diagnostics
 *     * search://<query>               — Instant DuckDuckGo / Firefox Web & Local Search Results
 */

namespace {

static bool starts_with(const char* s, const char* prefix) {
    if (!s || !prefix) return false;
    while (*prefix) {
        if (*s++ != *prefix++) return false;
    }
    return true;
}

static bool contains_nocase(const char* hay, const char* needle) {
    if (!hay || !needle || !*needle) return true;
    for (int i = 0; hay[i]; i++) {
        int j = 0;
        while (needle[j]) {
            char c1 = hay[i + j];
            char c2 = needle[j];
            if (!c1) break;
            if (c1 >= 'A' && c1 <= 'Z') c1 = (char)(c1 + 32);
            if (c2 >= 'A' && c2 <= 'Z') c2 = (char)(c2 + 32);
            if (c1 != c2) break;
            j++;
        }
        if (!needle[j]) return true;
    }
    return false;
}

static void title_for_url(const char* url, char* out, size_t cap) {
    if (strcmp(url, "about:home") == 0 || strcmp(url, "about:newtab") == 0) {
        strncpy(out, g_theme.russian_ui ? "Новая вкладка" : "New Tab", cap - 1);
    } else if (starts_with(url, "https://mozilla.org")) {
        strncpy(out, "Mozilla Firefox", cap - 1);
    } else if (starts_with(url, "https://ubuntu.com")) {
        strncpy(out, "Ubuntu Vector UI", cap - 1);
    } else if (starts_with(url, "https://github.com")) {
        strncpy(out, "ehekufa/C_OS · GitHub", cap - 1);
    } else if (starts_with(url, "file://")) {
        strncpy(out, "index.html (VFS)", cap - 1);
    } else if (strcmp(url, "about:config") == 0) {
        strncpy(out, "Расширенные настройки", cap - 1);
    } else if (strcmp(url, "about:support") == 0 || strcmp(url, "about:firefox") == 0) {
        strncpy(out, "Информация о Firefox", cap - 1);
    } else if (starts_with(url, "search://")) {
        ksnprintf(out, cap, "Поиск: %s", url + 9);
    } else {
        strncpy(out, url, cap - 1);
    }
    out[cap - 1] = '\0';
}

struct BookmarkItem {
    const char* label;
    const char* url;
    uint32_t    dot_col;
};

static const BookmarkItem k_bookmarks[6] = {
    {"Firefox Start", "about:home",                      0xFFFF7139U},
    {"Mozilla",       "https://mozilla.org",             0xFF7542E5U},
    {"Ubuntu UI",     "https://ubuntu.com",              0xFFE95420U},
    {"C_OS GitHub",   "https://github.com/ehekufa/C_OS", 0xFF2EA043U},
    {"VFS HTML",      "file:///home/user/index.html",    0xFF0090EDU},
    {"about:config",  "about:config",                    0xFFFFBD4FU}
};

static void draw_shield_glyph(Canvas& cv, int cx, int cy, uint32_t col) {
    VectorPath vp;
    int x16 = cx * 16 + 8;
    int y16 = cy * 16 + 8;
    vp.move_to_16(x16,       y16 - 104);
    vp.line_to_16(x16 + 88,  y16 - 68);
    vp.line_to_16(x16 + 76,  y16 + 20);
    vp.quad_to_16(x16 + 52,  y16 + 80, x16, y16 + 108);
    vp.quad_to_16(x16 - 52,  y16 + 80, x16 - 76, y16 + 20);
    vp.line_to_16(x16 - 88,  y16 - 68);
    vp.close_contour();
    vp.fill_gradient_to_canvas(cv, 0xFF9059FFU, col, 0xFFE31587U, 245);
}

static void draw_lock_glyph(Canvas& cv, int cx, int cy, uint32_t col) {
    VectorPath vp;
    vp.add_arc_stroke_16(cx * 16 + 8, (cy - 2) * 16 + 8, 56, 512, 1024, 12);
    vp.fill_to_canvas(cv, col, 240);
    cv.fill_round_rect(cx - 5, cy - 1, 11, 8, 2, col);
}

static void draw_star_glyph(Canvas& cv, int cx, int cy, bool filled, uint32_t col) {
    int c16x = cx * 16 + 8;
    int c16y = cy * 16 + 8;
    if (filled) {
        cv.fill_circle_f16(c16x, c16y, 7 * 16, 0xFF0060DFU, 45);
    }
    VectorPath vp;
    for (int i = 0; i < 10; i++) {
        int r = (i & 1) ? 44 : 112;
        int ang = -256 + (i * 1024) / 10;
        int px = c16x + (cos_math::cos1024(ang) * r) / 256;
        int py = c16y + (cos_math::sin1024(ang) * r) / 256;
        if (i == 0) vp.move_to_16(px, py);
        else vp.line_to_16(px, py);
    }
    vp.close_contour();
    vp.fill_to_canvas(cv, filled ? 0xFFFFAA00U : col, 245);
}

} // namespace

BrowserWindow::BrowserWindow(int px, int py, int start_page)
    : Window("Mozilla Firefox", ICON_BROWSER, px, py, 860, 620, true),
      tab_count(0), active_tab(0),
      url_len(0), url_focused(false),
      home_search_len(0), home_search_focused(false),
      cfg_subpixel_aa(true), cfg_fullhd_1080p(true),
      cfg_proton_tabs(true), cfg_tracking_prot(true),
      trackers_blocked(14), gh_stars(128), gh_starred(false) {

    memset(tabs, 0, sizeof(tabs));
    memset(url_input, 0, sizeof(url_input));
    memset(home_search, 0, sizeof(home_search));

    if (start_page == 2) {
        open_new_tab("about:support");
    } else {
        open_new_tab("about:home");
        open_new_tab("https://github.com/ehekufa/C_OS");
        active_tab = 0;
        strncpy(url_input, tabs[0].url, sizeof(url_input) - 1);
        url_len = (int)strlen(url_input);
    }
}

int BrowserWindow::tabs_end_x() const {
    int tab_w = cos_math::clamp_i((w - 168) / (tab_count > 0 ? tab_count : 1), 116, 196);
    return 10 + tab_count * (tab_w + 6) + 38;
}

void BrowserWindow::open_new_tab(const char* initial_url) {
    if (tab_count >= MAX_TABS) {
        active_tab = MAX_TABS - 1;
        navigate(initial_url, true);
        return;
    }
    int idx = tab_count++;
    memset(&tabs[idx], 0, sizeof(TabState));
    active_tab = idx;
    navigate(initial_url ? initial_url : "about:home", true);
}

void BrowserWindow::close_tab(int idx) {
    if (tab_count <= 1) {
        navigate("about:home", true);
        return;
    }
    if (idx < 0 || idx >= tab_count) return;
    for (int i = idx; i < tab_count - 1; i++) {
        tabs[i] = tabs[i + 1];
    }
    tab_count--;
    if (active_tab >= tab_count) active_tab = tab_count - 1;
    strncpy(url_input, tabs[active_tab].url, sizeof(url_input) - 1);
    url_len = (int)strlen(url_input);
}

void BrowserWindow::navigate(const char* raw_url, bool push_hist) {
    if (!raw_url || !raw_url[0]) raw_url = "about:home";

    char resolved[96];
    memset(resolved, 0, sizeof(resolved));

    /* Normalize friendly inputs into URLs or search://<query> */
    if (starts_with(raw_url, "about:") || starts_with(raw_url, "https://") ||
        starts_with(raw_url, "http://") || starts_with(raw_url, "file://") ||
        starts_with(raw_url, "search://")) {
        strncpy(resolved, raw_url, sizeof(resolved) - 1);
    } else if (strcmp(raw_url, "github.com") == 0 || starts_with(raw_url, "github.com/")) {
        strncpy(resolved, "https://github.com/ehekufa/C_OS", sizeof(resolved) - 1);
    } else if (strcmp(raw_url, "ubuntu.com") == 0) {
        strncpy(resolved, "https://ubuntu.com", sizeof(resolved) - 1);
    } else if (strcmp(raw_url, "mozilla.org") == 0 || strcmp(raw_url, "firefox.com") == 0) {
        strncpy(resolved, "https://mozilla.org", sizeof(resolved) - 1);
    } else if (raw_url[0] == '/') {
        ksnprintf(resolved, sizeof(resolved), "file://%s", raw_url);
    } else {
        ksnprintf(resolved, sizeof(resolved), "search://%s", raw_url);
    }

    TabState& t = tabs[active_tab];
    strncpy(t.url, resolved, sizeof(t.url) - 1);
    title_for_url(t.url, t.title, sizeof(t.title));
    t.scroll_y = 0;

    if (starts_with(t.url, "search://")) {
        strncpy(t.search_query, t.url + 9, sizeof(t.search_query) - 1);
    }

    if (push_hist) {
        if (t.hist_len == 0) {
            strncpy(t.history[0], t.url, sizeof(t.history[0]) - 1);
            t.hist_len = 1;
            t.hist_pos = 0;
        } else if (strcmp(t.history[t.hist_pos], t.url) != 0) {
            int next = t.hist_pos + 1;
            if (next >= MAX_HIST) {
                for (int i = 1; i < MAX_HIST; i++) {
                    strcpy(t.history[i - 1], t.history[i]);
                }
                next = MAX_HIST - 1;
            }
            strncpy(t.history[next], t.url, sizeof(t.history[next]) - 1);
            t.hist_pos = next;
            t.hist_len = next + 1;
        }
    }

    if (cfg_tracking_prot && starts_with(t.url, "https://")) {
        trackers_blocked += 2;
    }

    strncpy(url_input, (strcmp(t.url, "about:home") == 0) ? "" : t.url, sizeof(url_input) - 1);
    url_len = (int)strlen(url_input);
    url_focused = false;
    home_search_focused = false;
}

void BrowserWindow::go_back() {
    TabState& t = tabs[active_tab];
    if (t.hist_pos > 0) {
        t.hist_pos--;
        navigate(t.history[t.hist_pos], false);
    }
}

void BrowserWindow::go_forward() {
    TabState& t = tabs[active_tab];
    if (t.hist_pos + 1 < t.hist_len) {
        t.hist_pos++;
        navigate(t.history[t.hist_pos], false);
    }
}

void BrowserWindow::reload_tab() {
    tabs[active_tab].scroll_y = 0;
    if (cfg_tracking_prot) trackers_blocked++;
}

void BrowserWindow::draw_content(Canvas& cv, int cx, int cy, int cw, int ch, bool focused) {
    (void)focused;
    bool dark = g_theme.dark_mode;

    /* Authentic Firefox Proton Light & Dark color tokens */
    uint32_t col_tabstrip   = dark ? 0xFF1C1B22U : 0xFFE8E8F2U;
    uint32_t col_tab_active = dark ? 0xFF42414DU : 0xFFFFFFFFU;
    uint32_t col_tab_idle   = dark ? 0xFF2B2A33U : 0xFFDCDCE8U;
    uint32_t col_toolbar    = dark ? 0xFF2B2A33U : 0xFFF9F9FBU;
    uint32_t col_urlbar     = dark ? 0xFF1C1B22U : 0xFFF0F0F4U;
    uint32_t col_url_focus  = dark ? 0xFF00DDFFU : 0xFF0060DFU;
    uint32_t col_page_bg    = dark ? 0xFF1C1B22U : 0xFFF9F9FBU;
    uint32_t col_card_bg    = dark ? 0xFF2B2A33U : 0xFFFFFFFFU;
    uint32_t col_card_alt   = dark ? 0xFF34333EU : 0xFFF2F2F8U;
    uint32_t col_border     = dark ? 0xFF52525EU : 0xFFD7D7E2U;
    uint32_t col_txt        = dark ? 0xFFFBFBFEU : 0xFF15141AU;
    uint32_t col_sub        = dark ? 0xFFBFBFC9U : 0xFF5B5B66U;
    uint32_t col_ff_blue    = dark ? 0xFF00DDFFU : 0xFF0060DFU;

    int rad = 22;

    /* 1. Outer Window Surface + Proton Tab Strip (42px) */
    cv.fill_round_rect(cx, cy, cw, ch, rad, col_page_bg);
    cv.fill_top_round_rect(cx, cy, cw, 42, rad, col_tabstrip);

    int tab_w = cos_math::clamp_i((cw - 168) / (tab_count > 0 ? tab_count : 1), 116, 196);
    for (int i = 0; i < tab_count; i++) {
        int tx = cx + 10 + i * (tab_w + 6);
        int ty = cy + 6;
        bool act = (i == active_tab);

        if (act && cfg_proton_tabs) {
            cv.draw_shadow(tx, ty, tab_w, 31, 9, 4, dark ? 95 : 42);
        }
        cv.draw_vector_panel(tx, ty, tab_w, 31, 9,
                             act ? col_tab_active : col_tab_idle,
                             act ? col_tab_active : col_tab_idle,
                             act ? col_border : 0, act ? 14 : 0);

        /* Mini Firefox Vector Favicon inside each tab */
        cos_icons::draw_firefox_logo(cv, tx + 8, ty + 6, 18);
        cos_font::draw_text_clipped(cv, tx + 31, ty + 7, tab_w - 54, tabs[i].title, col_txt, act, 13);

        /* Tab Close 'x' capsule glyph */
        int xcx = (tx + tab_w - 14) * 16 + 8;
        int xcy = (ty + 15) * 16 + 8;
        cv.draw_capsule_16(xcx - 44, xcy - 44, xcx + 44, xcy + 44, 10, col_sub, 220);
        cv.draw_capsule_16(xcx + 44, xcy - 44, xcx - 44, xcy + 44, 10, col_sub, 220);
    }

    /* '+' New Tab Button */
    if (tab_count < MAX_TABS) {
        int ntx = cx + 12 + tab_count * (tab_w + 6);
        int nty = cy + 8;
        cv.fill_circle_f16((ntx + 13) * 16 + 8, (nty + 13) * 16 + 8, 13 * 16, col_tab_idle);
        int pcx = (ntx + 13) * 16 + 8;
        int pcy = (nty + 13) * 16 + 8;
        cv.draw_capsule_16(pcx - 68, pcy, pcx + 68, pcy, 12, col_txt);
        cv.draw_capsule_16(pcx, pcy - 68, pcx, pcy + 68, 12, col_txt);
    }

    /* Right Window Controls on Tab Strip */
    cos_icons::draw_window_button(cv, cx + cw - 80, cy + 21, WINBTN_MINIMIZE, col_tab_idle, col_txt);
    cos_icons::draw_window_button(cv, cx + cw - 50, cy + 21, WINBTN_MAXIMIZE, col_tab_idle, col_txt);
    cos_icons::draw_window_button(cv, cx + cw - 20, cy + 21, WINBTN_CLOSE,    col_tab_idle, col_txt);

    /* 2. Firefox Navigation & AwesomeBar Toolbar (cy + 42 .. cy + 88) */
    int tby = cy + 42;
    cv.fill_rect(cx, tby, cw, 46, col_toolbar);

    const TabState& cur = tabs[active_tab];
    bool can_back = (cur.hist_pos > 0);
    bool can_fwd  = (cur.hist_pos + 1 < cur.hist_len);

    /* Back (<-), Forward (->), Reload, Home vector buttons */
    for (int b = 0; b < 4; b++) {
        int bcx = cx + 24 + b * 34;
        int bcy = tby + 23;
        int x16 = bcx * 16 + 8;
        int y16 = bcy * 16 + 8;
        uint32_t ic_col = col_txt;
        if ((b == 0 && !can_back) || (b == 1 && !can_fwd)) ic_col = col_sub;
        uint8_t alpha = ((b == 0 && !can_back) || (b == 1 && !can_fwd)) ? 115 : 245;

        cv.fill_circle_f16(x16, y16, 14 * 16, col_urlbar, 120);
        if (b == 0) { /* Back arrow */
            cv.draw_capsule_16(x16 + 76, y16, x16 - 76, y16, 12, ic_col, alpha);
            cv.draw_capsule_16(x16 - 76, y16, x16 - 12, y16 - 64, 12, ic_col, alpha);
            cv.draw_capsule_16(x16 - 76, y16, x16 - 12, y16 + 64, 12, ic_col, alpha);
        } else if (b == 1) { /* Forward arrow */
            cv.draw_capsule_16(x16 - 76, y16, x16 + 76, y16, 12, ic_col, alpha);
            cv.draw_capsule_16(x16 + 76, y16, x16 + 12, y16 - 64, 12, ic_col, alpha);
            cv.draw_capsule_16(x16 + 76, y16, x16 + 12, y16 + 64, 12, ic_col, alpha);
        } else if (b == 2) { /* Reload arc + arrowhead */
            VectorPath rvp;
            rvp.add_arc_stroke_16(x16, y16, 86, -120, 680, 12);
            rvp.fill_to_canvas(cv, ic_col, alpha);
            cv.draw_capsule_16(x16 + 44, y16 - 88, x16 + 96, y16 - 40, 11, ic_col, alpha);
            cv.draw_capsule_16(x16 + 96, y16 - 40, x16 + 32, y16 - 32, 11, ic_col, alpha);
        } else { /* Home roof + walls */
            cv.draw_capsule_16(x16 - 92, y16 + 8, x16, y16 - 80, 12, ic_col, alpha);
            cv.draw_capsule_16(x16, y16 - 80, x16 + 92, y16 + 8, 12, ic_col, alpha);
            cv.stroke_round_rect_w(bcx - 4, bcy, 9, 7, 1, 18, ic_col, alpha);
        }
    }

    /* AwesomeBar URL & Search Pill */
    int ubx = cx + 152;
    int uby = tby + 6;
    int ubw = cw - 236;
    int ubh = 34;

    cv.draw_vector_panel(ubx, uby, ubw, ubh, 10,
                         url_focused ? col_card_bg : col_urlbar,
                         url_focused ? col_card_bg : col_urlbar,
                         url_focused ? col_url_focus : col_border,
                         url_focused ? 26 : 14);

    /* Shield + Lock inside AwesomeBar */
    draw_shield_glyph(cv, ubx + 18, uby + 17, 0xFF7542E5U);
    draw_lock_glyph(cv, ubx + 38, uby + 17, starts_with(cur.url, "https://") ? 0xFF2EA043U : col_sub);

    if (url_len == 0 && !url_focused) {
        cos_font::draw_text_clipped(cv, ubx + 54, uby + 8, ubw - 92,
            g_theme.russian_ui ? "Введите запрос в Firefox или адрес сайта" : "Search with Firefox or enter address",
            col_sub, false, 14);
    } else {
        char disp[104];
        ksnprintf(disp, sizeof(disp), "%s%s", url_input, url_focused ? "|" : "");
        cos_font::draw_text_clipped(cv, ubx + 54, uby + 8, ubw - 92, disp, col_txt, false, 14);
    }

    /* Bookmark Star inside right of AwesomeBar */
    draw_star_glyph(cv, ubx + ubw - 18, uby + 17, cur.bookmarked, col_sub);

    /* Right Firefox Application Menu ('=' 3 bars) & Tracking Shield Counter Badge */
    int sh_bx = cx + cw - 74;
    cv.draw_vector_panel(sh_bx, uby + 3, 34, 28, 8, col_urlbar, col_urlbar, 0, 0);
    char bcnt[8];
    ksnprintf(bcnt, sizeof(bcnt), "%d", trackers_blocked);
    cos_font::draw_text_centered(cv, sh_bx + 17, uby + 9, bcnt, 0xFF9059FFU, true, 12);

    int mcx = (cx + cw - 22) * 16 + 8;
    int mcy = (tby + 23) * 16 + 8;
    for (int r = -1; r <= 1; r++) {
        cv.draw_capsule_16(mcx - 84, mcy + r * 68, mcx + 84, mcy + r * 68, 12, col_txt);
    }

    /* 3. Bookmarks Bar (cy + 88 .. cy + 118) */
    int bmy = cy + 88;
    cv.fill_rect(cx, bmy, cw, 30, col_toolbar);
    cv.fill_rect(cx, bmy + 29, cw, 1, col_border);

    int bmx = cx + 14;
    for (int i = 0; i < 6; i++) {
        int lw = cos_font::text_width(k_bookmarks[i].label, false, 13) + 28;
        bool active_bm = (strcmp(cur.url, k_bookmarks[i].url) == 0);
        if (active_bm) {
            cv.fill_round_rect(bmx, bmy + 3, lw, 22, 6, col_urlbar);
        }
        cv.fill_circle_f16((bmx + 10) * 16 + 8, (bmy + 14) * 16 + 8, 4 * 16 + 8, k_bookmarks[i].dot_col);
        cos_font::draw_text(cv, bmx + 19, bmy + 6, k_bookmarks[i].label, col_txt, active_bm, false, 13);
        bmx += lw + 8;
    }

    /* 4. Clipped Web Page Viewport (cy + 118 .. cy + ch - 4) */
    int vx = cx + 2;
    int vy = cy + 118;
    int vw = cw - 4;
    int vh = ch - 122;
    cv.set_clip(vx, vy, vw, vh);

    int py = vy - cur.scroll_y;
    int mid_x = vx + vw / 2;

    if (strcmp(cur.url, "about:home") == 0 || strcmp(cur.url, "about:newtab") == 0) {
        /* ==================== FIREFOX QUANTUM NEW TAB / START PAGE ==================== */
        int logo_sz = 72;
        cos_icons::draw_firefox_logo(cv, mid_x - 118, py + 28, logo_sz);
        cos_font::draw_text(cv, mid_x - 34, py + 44, "Firefox", col_txt, true, false, 34);
        cos_font::draw_text(cv, mid_x - 32, py + 82, "Quantum Vector Engine  ·  C_OS Edition", col_sub, false, false, 13);

        /* Centered Firefox Web Search Box */
        int sw = cos_math::min_i(560, vw - 64);
        int sx = mid_x - sw / 2;
        int sy = py + 122;
        cv.draw_shadow(sx, sy, sw, 46, 23, 8, dark ? 75 : 32);
        cv.draw_vector_panel(sx, sy, sw, 46, 23,
                             col_card_bg, col_card_bg,
                             home_search_focused ? col_url_focus : col_border,
                             home_search_focused ? 26 : 16);
        cos_icons::draw_firefox_logo(cv, sx + 14, sy + 11, 24);
        if (home_search_len == 0 && !home_search_focused) {
            cos_font::draw_text(cv, sx + 48, sy + 14,
                g_theme.russian_ui ? "Поиск в Интернете и файлах C_OS..." : "Search the web and C_OS files...",
                col_sub, false, false, 15);
        } else {
            char qdisp[72];
            ksnprintf(qdisp, sizeof(qdisp), "%s%s", home_search, home_search_focused ? "|" : "");
            cos_font::draw_text(cv, sx + 48, sy + 14, qdisp, col_txt, false, false, 15);
        }
        /* Search Submit Pill */
        cv.draw_vector_button(sx + sw - 92, sy + 7, 84, 32, 16, 0xFF0060DFU, 0);
        cos_font::draw_text_centered(cv, sx + sw - 50, sy + 15, g_theme.russian_ui ? "Найти" : "Search", 0xFFFFFFFFU, true, 13);

        /* 6 Top Sites Cards (3x2 grid) */
        struct TopSite {
            const char* title;
            const char* sub;
            const char* url;
            uint32_t    badge_col;
            const char* glyph;
        };
        static const TopSite sites[6] = {
            {"Mozilla Firefox", "mozilla.org",       "https://mozilla.org",             0xFFFF7139U, "Fx"},
            {"Ubuntu Vector",   "ubuntu.com",        "https://ubuntu.com",              0xFFE95420U, "Ub"},
            {"C_OS GitHub",     "github.com/C_OS",   "https://github.com/ehekufa/C_OS", 0xFF2EA043U, "GH"},
            {"Local VFS HTML",  "index.html",        "file:///home/user/index.html",    0xFF0090EDU, "</>"},
            {"about:config",    "Firefox Prefs",     "about:config",                    0xFF7542E5U, "cfg"},
            {"about:support",   "OS Diagnostics",    "about:support",                   0xFFFFAA00U, "info"}
        };

        int grid_w = cos_math::min_i(640, vw - 48);
        int card_w = (grid_w - 28) / 3;
        int gx0    = mid_x - grid_w / 2;
        int gy0    = py + 192;

        for (int i = 0; i < 6; i++) {
            int col = i % 3;
            int row = i / 3;
            int kx = gx0 + col * (card_w + 14);
            int ky = gy0 + row * 94;

            cv.draw_shadow(kx, ky, card_w, 80, 14, 5, dark ? 55 : 22);
            cv.draw_vector_panel(kx, ky, card_w, 80, 14, col_card_bg, col_card_bg, col_border, 14);

            if (i == 0) {
                cos_icons::draw_firefox_logo(cv, kx + 14, ky + 18, 42);
            } else if (i == 4) {
                cos_icons::draw_app_icon(cv, kx + 12, ky + 16, 46, ICON_SETTINGS);
            } else {
                cv.fill_round_rect(kx + 14, ky + 18, 42, 42, 12, sites[i].badge_col);
                cos_font::draw_text_centered(cv, kx + 35, ky + 30, sites[i].glyph, 0xFFFFFFFFU, true, 15);
            }
            cos_font::draw_text_clipped(cv, kx + 66, ky + 22, card_w - 76, sites[i].title, col_txt, true, 14);
            cos_font::draw_text_clipped(cv, kx + 66, ky + 44, card_w - 76, sites[i].sub, col_sub, false, 12);
        }

        /* Enhanced Tracking Protection Banner */
        int pby = gy0 + 198;
        cv.draw_vector_panel(gx0, pby, grid_w, 56, 14, col_card_alt, col_card_alt, col_border, 14);
        draw_shield_glyph(cv, gx0 + 28, pby + 28, 0xFF7542E5U);
        char prot_line[220];
        ksnprintf(prot_line, sizeof(prot_line),
            g_theme.russian_ui
                ? "Улучшенная защита от отслеживания активна  ·  Заблокировано трекеров: %d"
                : "Enhanced Tracking Protection is ON  ·  Trackers blocked: %d",
            trackers_blocked);
        cos_font::draw_text(cv, gx0 + 52, pby + 19, prot_line, col_txt, true, false, 14);
    }
    else if (starts_with(cur.url, "https://mozilla.org")) {
        /* ==================== MOZILLA FIREFOX QUANTUM SHOWCASE ==================== */
        int pad_x = vx + 32;
        int box_w = vw - 64;

        cv.draw_vector_panel(pad_x, py + 22, box_w, 132, 18, 0xFF20123AU, 0xFF421A66U, 0xFF7542E5U, 18);
        cos_icons::draw_firefox_logo(cv, pad_x + 26, py + 42, 88);
        cos_font::draw_text(cv, pad_x + 134, py + 42, "Mozilla Firefox Quantum  ·  C_OS Native", 0xFFFFFFFFU, true, false, 24);
        cos_font::draw_text(cv, pad_x + 134, py + 76,
            "Сверхбыстрый векторный браузер на чистом C++17 без ядра Linux.", 0xFFE6D8FFU, false, false, 15);
        cos_font::draw_text(cv, pad_x + 134, py + 102,
            "Subpixel Bezier SVG  •  Hermite SDF Anti-Aliasing  •  Live RAMFS HTML", 0xFFFFBD4FU, true, false, 13);

        cv.draw_vector_panel(pad_x, py + 172, box_w, 224, 16, col_card_bg, col_card_bg, col_border, 14);
        cos_font::draw_text(cv, pad_x + 24, py + 192, "Архитектура встроенного браузера Firefox:", col_txt, true, false, 18);
        cos_font::draw_text(cv, pad_x + 24, py + 226, "• Официальный многослойный логотип Firefox Quantum на кубических кривых Безье", col_txt);
        cos_font::draw_text(cv, pad_x + 24, py + 252, "• Вкладки Proton (до 5 вкладок), история Назад/Вперёд и умная строка AwesomeBar", col_txt);
        cos_font::draw_text(cv, pad_x + 24, py + 278, "• Прямой рендеринг локальных HTML-документов из файловой системы (file:///home/user/index.html)", col_txt);
        cos_font::draw_text(cv, pad_x + 24, py + 304, "• Расширенные настройки движка в about:config и диагностика железа в about:support", col_txt);

        cv.draw_vector_button(pad_x + 24, py + 342, 200, 36, 18, 0xFF0060DFU, 0);
        cos_font::draw_text_centered(cv, pad_x + 124, py + 351, "Открыть VFS index.html", 0xFFFFFFFFU, true, 14);

        cv.draw_vector_button(pad_x + 240, py + 342, 180, 36, 18, 0xFF7542E5U, 0);
        cos_font::draw_text_centered(cv, pad_x + 330, py + 351, "Настройки about:config", 0xFFFFFFFFU, true, 14);
    }
    else if (starts_with(cur.url, "https://ubuntu.com")) {
        /* ==================== UBUNTU VECTOR & FREETYPE ARCHITECTURE ==================== */
        int pad_x = vx + 32;
        int box_w = vw - 64;

        cv.draw_vector_panel(pad_x, py + 22, box_w, 114, 18, 0xFF77216FU, 0xFFE95420U, 0xFFFF8A50U, 18);
        cos_font::draw_text(cv, pad_x + 28, py + 40, "Ubuntu 25.10 Vector Graphics & FreeType Pipeline", 0xFFFFFFFFU, true, false, 23);
        cos_font::draw_text(cv, pad_x + 28, py + 76,
            "Как в C_OS реализована настоящая гладкая векторная отрисовка уровня Ubuntu Desktop", 0xFFFFEFE8U, false, false, 15);

        cv.draw_vector_panel(pad_x, py + 154, box_w, 250, 16, col_card_bg, col_card_bg, col_border, 14);
        cos_font::draw_text(cv, pad_x + 24, py + 174, "Ключевые технологии рендеринга (Full HD 1920x1080x32):", col_ff_blue, true, false, 17);
        cos_font::draw_text(cv, pad_x + 24, py + 208, "1. Bochs/QEMU BGA Full HD Driver: аппаратное переключение фреймбуфера в 1920x1080x32bpp", col_txt);
        cos_font::draw_text(cv, pad_x + 24, py + 236, "2. FreeType 4x Subpixel Positioning: 4 фазы горизонтального смещения глифов (0.25px шаг)", col_txt);
        cos_font::draw_text(cv, pad_x + 24, py + 264, "3. Stem-Darkening sRGB Gamma LUT: насыщенные гладкие контуры шрифтов Ubuntu (.ttf)", col_txt);
        cos_font::draw_text(cv, pad_x + 24, py + 292, "4. Cubic Hermite SDF (3t^2 - 2t^3): идеальное сглаживание кругов, тумблеров и кнопок без лесенок", col_txt);
        cos_font::draw_text(cv, pad_x + 24, py + 320, "5. SVG Cubic Bezier Engine: иконки Ubuntu Yaru, Android и Firefox рисуются из векторных кривых!", col_txt);
        cos_font::draw_text(cv, pad_x + 24, py + 358, "Масштабируемые иконки можно проверить на любом размере без единого пиксельного квадрата.", col_sub);
    }
    else if (starts_with(cur.url, "https://github.com")) {
        /* ==================== INTERACTIVE GITHUB REPOSITORY VIEW ==================== */
        int pad_x = vx + 32;
        int box_w = vw - 64;

        cv.draw_vector_panel(pad_x, py + 20, box_w, 74, 14, col_card_bg, col_card_bg, col_border, 14);
        cos_font::draw_text(cv, pad_x + 22, py + 34, "ehekufa / C_OS", col_ff_blue, true, false, 20);
        cv.stroke_round_rect_w(pad_x + 190, py + 34, 58, 22, 11, 16, col_border);
        cos_font::draw_text_centered(cv, pad_x + 219, py + 38, "Public", col_sub, true, 12);
        cos_font::draw_text(cv, pad_x + 22, py + 64,
            "Bare-Metal x86 OS in Pure Assembly, C & C++ · Material Design 3 + Built-in Firefox", col_sub, false, false, 13);

        /* Interactive GitHub Star Button with Vector Star */
        int sbx = pad_x + box_w - 138;
        cv.draw_vector_panel(sbx, py + 32, 116, 32, 8,
                             gh_starred ? 0xFF2EA043U : col_card_alt,
                             gh_starred ? 0xFF2EA043U : col_card_alt,
                             col_border, 14);
        draw_star_glyph(cv, sbx + 18, py + 48, gh_starred, gh_starred ? 0xFFFFFFFFU : col_txt);
        char star_lbl[32];
        ksnprintf(star_lbl, sizeof(star_lbl), "%s %d", gh_starred ? "Starred" : "Star", gh_stars);
        cos_font::draw_text(cv, sbx + 32, py + 40, star_lbl, gh_starred ? 0xFFFFFFFFU : col_txt, true, false, 13);

        /* Language Breakdown Bar */
        cv.draw_vector_panel(pad_x, py + 106, box_w, 54, 12, col_card_bg, col_card_bg, col_border, 14);
        int bw_tot = box_w - 44;
        int w_cpp  = (bw_tot * 58) / 100;
        int w_c    = (bw_tot * 34) / 100;
        cv.fill_round_rect(pad_x + 22, py + 120, bw_tot, 10, 5, 0xFF6E4C13U); /* Assembly */
        cv.fill_round_rect(pad_x + 22, py + 120, w_cpp + w_c, 10, 5, 0xFF555555U); /* C */
        cv.fill_round_rect(pad_x + 22, py + 120, w_cpp, 10, 5, 0xFFF34B7DU); /* C++ */
        cv.fill_circle_f16((pad_x + 27) * 16, (py + 144) * 16, 4 * 16, 0xFFF34B7DU);
        cos_font::draw_text(cv, pad_x + 36, py + 136,
            "C++17 58.4%   ·   C11 33.8%   ·   x86 Assembly 7.8%   ·   GitHub Actions ISO: Passing", col_sub, true, false, 12);

        /* Repository File Table */
        cv.draw_vector_panel(pad_x, py + 172, box_w, 220, 14, col_card_bg, col_card_bg, col_border, 14);
        static const char* repo_rows[6][2] = {
            {"boot/",                           "Multiboot 1/2 1920x1080x32 + GDT/IDT/ISR + Ubuntu .ttf"},
            {"kernel/drivers/",                 "Direct BGA Full HD 1920x1080x32 driver + PS/2 + PCI"},
            {"gui/src/vector2d.cpp",            "256-level Cubic Bezier SVG rasterizer + 3-stop gradients"},
            {"gui/src/font.cpp",                "4x Subpixel TrueType engine + FreeType gamma LUT"},
            {"gui/src/app_firefox.cpp",         "Built-in Mozilla Firefox Quantum browser & HTML parser"},
            {".github/workflows/build-iso.yml", "Automated grub-mkrescue bootable c_os.iso pipeline"}
        };
        for (int r = 0; r < 6; r++) {
            int ry = py + 184 + r * 34;
            if (r > 0) cv.fill_rect(pad_x + 16, ry - 4, box_w - 32, 1, col_border);
            cv.fill_round_rect(pad_x + 20, ry + 5, 14, 12, 3, (r < 2) ? 0xFF54AEFFU : col_sub);
            cos_font::draw_text(cv, pad_x + 42, ry + 4, repo_rows[r][0], col_txt, true, false, 14);
            cos_font::draw_text_clipped(cv, pad_x + 296, ry + 4, box_w - 312, repo_rows[r][1], col_sub, false, 13);
        }
    }
    else if (starts_with(cur.url, "file://")) {
        /* ==================== LIVE VFS HTML PARSER & RENDERER ==================== */
        const char* vfs_path = cur.url + 7;
        int node_idx = vfs_resolve(vfs_path, 0);
        const vfs_node_t* node = vfs_get_node(node_idx);

        int pad_x = vx + 32;
        int box_w = vw - 64;

        cv.draw_vector_panel(pad_x, py + 20, box_w, 390, 16, col_card_bg, col_card_bg, col_border, 14);

        /* Top bar with Edit Source button */
        cv.draw_vector_button(pad_x + box_w - 196, py + 34, 174, 32, 16, 0xFF0060DFU, 0);
        cos_font::draw_text_centered(cv, pad_x + box_w - 109, py + 42, "Изменить HTML в Редакторе", 0xFFFFFFFFU, true, 12);

        if (!node || node->type != VFS_TYPE_FILE || !node->data) {
            cos_font::draw_text(cv, pad_x + 24, py + 42, "404 — Файл не найден в VFS", 0xFFE31587U, true, false, 20);
            cos_font::draw_text(cv, pad_x + 24, py + 76, vfs_path, col_sub, false, true, 15);
        } else {
            int cur_y = py + 42;
            const char* p = node->data;
            char line[512];
            while (*p && cur_y < py + 388) {
                int k = 0;
                while (*p && *p != '\n' && k + 1 < (int)sizeof(line)) line[k++] = *p++;
                line[k] = '\0';
                if (*p == '\n') p++;

                /* Strip closing tags cleanly for lightweight DOM line rendering */
                const char* body = line;
                while (*body == ' ') body++;
                if (!*body || strcmp(body, "<ul>") == 0 || strcmp(body, "</ul>") == 0) continue;

                auto strip_end_tag = [](char* s) {
                    for (int i = 0; s[i]; i++) {
                        if (s[i] == '<' && s[i + 1] == '/') { s[i] = '\0'; break; }
                    }
                };

                if (starts_with(body, "<h1>")) {
                    char tmp[512]; strncpy(tmp, body + 4, 511); tmp[511] = 0; strip_end_tag(tmp);
                    cos_font::draw_text_clipped(cv, pad_x + 24, cur_y, box_w - 224, tmp, col_txt, true, 22);
                    cur_y += 38;
                } else if (starts_with(body, "<h2>")) {
                    char tmp[512]; strncpy(tmp, body + 4, 511); tmp[511] = 0; strip_end_tag(tmp);
                    cos_font::draw_text_clipped(cv, pad_x + 24, cur_y, box_w - 48, tmp, col_ff_blue, true, 16);
                    cur_y += 32;
                } else if (starts_with(body, "<p>")) {
                    char tmp[512]; strncpy(tmp, body + 3, 511); tmp[511] = 0; strip_end_tag(tmp);
                    cos_font::draw_text_clipped(cv, pad_x + 24, cur_y, box_w - 48, tmp, col_txt, false, 15);
                    cur_y += 28;
                } else if (starts_with(body, "<li>")) {
                    char tmp[512]; strncpy(tmp, body + 4, 511); tmp[511] = 0; strip_end_tag(tmp);
                    cv.fill_circle_f16((pad_x + 34) * 16, (cur_y + 9) * 16, 4 * 16, 0xFFFF7139U);
                    cos_font::draw_text_clipped(cv, pad_x + 48, cur_y, box_w - 72, tmp, col_txt, false, 14);
                    cur_y += 26;
                } else if (starts_with(body, "<code>")) {
                    char tmp[512]; strncpy(tmp, body + 6, 511); tmp[511] = 0; strip_end_tag(tmp);
                    cv.fill_round_rect(pad_x + 24, cur_y + 4, box_w - 48, 34, 8, col_card_alt);
                    cos_font::draw_text_clipped(cv, pad_x + 36, cur_y + 12, box_w - 72, tmp, 0xFF0090EDU, false, 14);
                    cur_y += 46;
                } else {
                    cos_font::draw_text_clipped(cv, pad_x + 24, cur_y, box_w - 48, body, col_txt, false, 14);
                    cur_y += 24;
                }
            }
        }
    }
    else if (strcmp(cur.url, "about:config") == 0) {
        /* ==================== INTERACTIVE FIREFOX ABOUT:CONFIG ==================== */
        int pad_x = vx + 32;
        int box_w = vw - 64;

        cos_font::draw_text(cv, pad_x, py + 22, "Firefox about:config — Расширенные параметры движка", col_txt, true, false, 20);
        cos_font::draw_text(cv, pad_x, py + 50, "Нажмите на любой переключатель для мгновенного изменения параметров рендеринга и ОС:", col_sub, false, false, 14);

        struct PrefRow {
            const char* key;
            bool        val;
        };
        PrefRow prefs[6] = {
            {"gfx.vector.hermite_sdf_antialiasing", cfg_subpixel_aa},
            {"gfx.display.prefer_fullhd_1920x1080", cfg_fullhd_1080p},
            {"browser.tabs.proton_floating_cards",  cfg_proton_tabs},
            {"privacy.trackingprotection.enabled",  cfg_tracking_prot},
            {"ui.systemUsesDarkTheme (OS Dark Mode)", g_theme.dark_mode},
            {"intl.locale.russian_ui (Язык интерфейса)", g_theme.russian_ui}
        };

        cv.draw_vector_panel(pad_x, py + 82, box_w, 6 * 50 + 12, 16, col_card_bg, col_card_bg, col_border, 14);
        for (int i = 0; i < 6; i++) {
            int ry = py + 90 + i * 50;
            if (i > 0) cv.fill_rect(pad_x + 16, ry - 4, box_w - 32, 1, col_border);
            cos_font::draw_text(cv, pad_x + 22, ry + 13, prefs[i].key, col_txt, false, true, 15);
            cos_font::draw_text(cv, pad_x + box_w - 144, ry + 14, prefs[i].val ? "true" : "false",
                                prefs[i].val ? 0xFF2EA043U : col_sub, true, true, 15);
            cv.draw_md3_switch(pad_x + box_w - 72, ry + 9, prefs[i].val,
                               0xFF0060DFU, 0xFFFFFFFFU, col_card_alt, col_sub);
        }
    }
    else if (strcmp(cur.url, "about:support") == 0 || strcmp(cur.url, "about:firefox") == 0) {
        /* ==================== ABOUT:SUPPORT DIAGNOSTICS ==================== */
        int pad_x = vx + 32;
        int box_w = vw - 64;
        const vbe_mode_t* vi = vbe_get_mode();

        cv.draw_vector_panel(pad_x, py + 22, box_w, 336, 16, col_card_bg, col_card_bg, col_border, 14);
        cos_icons::draw_firefox_logo(cv, pad_x + 24, py + 40, 52);
        cos_font::draw_text(cv, pad_x + 88, py + 42, "Mozilla Firefox 136.0 Quantum (32-bit x86 Bare-Metal)", col_txt, true, false, 19);
        cos_font::draw_text(cv, pad_x + 88, py + 68, "Сведения для решения проблем и телеметрия графического конвейера C_OS", col_sub, false, false, 14);

        char row_buf[128];
        ksnprintf(row_buf, sizeof(row_buf), "Разрешение экрана VBE/BGA : %ux%ux%u bpp (LFB Pitch %u байт)",
                  vi->width, vi->height, vi->bpp, vi->pitch);
        cos_font::draw_text(cv, pad_x + 28, py + 118, row_buf, col_txt, true, false, 15);

        ksnprintf(row_buf, sizeof(row_buf), "Центральный процессор     : %s (%s)",
                  cpu_get_info()->brand[0] ? cpu_get_info()->brand : "x86 Protected-Mode CPU",
                  cpu_get_info()->vendor);
        cos_font::draw_text(cv, pad_x + 28, py + 152, row_buf, col_txt, false, false, 15);

        ksnprintf(row_buf, sizeof(row_buf), "Память ядра (Kernel Heap) : %u КБ использовано из %u КБ (RAM %u МБ)",
                  memory_get_used_bytes() / 1024U, memory_get_heap_size_bytes() / 1024U, memory_get_total_kb() / 1024U);
        cos_font::draw_text(cv, pad_x + 28, py + 186, row_buf, col_txt, false, false, 15);

        cos_font::draw_text(cv, pad_x + 28, py + 220,
            "Векторный растеризатор    : 256-level Scanline Cubic Bezier + Cubic Hermite SDF", col_txt, false, false, 15);
        cos_font::draw_text(cv, pad_x + 28, py + 254,
            "Шрифтовой движок          : OpenType/TrueType (.ttf) + 4x Subpixel Phase + sRGB Gamma LUT", col_txt, false, false, 15);
        cos_font::draw_text(cv, pad_x + 28, py + 288,
            "Ядро ОС                   : 100% собственное ядро C_OS (Assembly + C11 + C++17, без Linux)", col_ff_blue, true, false, 15);
    }
    else {
        /* ==================== FIREFOX INSTANT SEARCH RESULTS ==================== */
        int pad_x = vx + 32;
        int box_w = vw - 64;
        const char* q = starts_with(cur.url, "search://") ? (cur.url + 9) : cur.url;

        char hdr[128];
        ksnprintf(hdr, sizeof(hdr), "Результаты поиска Firefox для «%s»", q);
        cos_font::draw_text(cv, pad_x, py + 20, hdr, col_txt, true, false, 19);

        struct ResultCard {
            const char* title;
            const char* url;
            const char* snippet;
        };
        static const ResultCard all_res[4] = {
            {"Mozilla Firefox Quantum for C_OS", "https://mozilla.org",
             "Официальный встроенный векторный браузер с вкладками Proton, защитой от трекеров и рендерингом VFS HTML."},
            {"Ubuntu Vector Rendering & TrueType Architecture", "https://ubuntu.com",
             "Субпиксельное сглаживание шрифтов 4x, кубические кривые Безье SVG и Hermite SDF в Full HD 1920x1080."},
            {"ehekufa/C_OS — Bare-Metal x86 OS Repository", "https://github.com/ehekufa/C_OS",
             "Исходный код операционной системы на Assembly, C и C++ со сборкой загрузочного ISO через GitHub Actions."},
            {"Локальная HTML-страница /home/user/index.html", "file:///home/user/index.html",
             "Живой HTML-документ из виртуальной файловой системы RAMFS с возможностью редактирования на лету."}
        };

        int ry = py + 56;
        for (int i = 0; i < 4; i++) {
            bool match = contains_nocase(all_res[i].title, q) ||
                         contains_nocase(all_res[i].snippet, q) ||
                         contains_nocase(all_res[i].url, q);
            cv.draw_vector_panel(pad_x, ry, box_w, 82, 12,
                                 match ? col_card_bg : col_card_alt,
                                 match ? col_card_bg : col_card_alt,
                                 col_border, 14);
            cos_font::draw_text(cv, pad_x + 20, ry + 12, all_res[i].title, col_ff_blue, true, false, 16);
            cos_font::draw_text(cv, pad_x + 20, ry + 34, all_res[i].url, 0xFF2EA043U, false, false, 12);
            cos_font::draw_text_clipped(cv, pad_x + 20, ry + 52, box_w - 40, all_res[i].snippet, col_sub, false, 13);
            ry += 92;
        }
    }

    cv.reset_clip();
}

void BrowserWindow::on_mouse_down(int lx, int ly, uint8_t button) {
    if (button != 1) return;

    /* 1. Proton Tab Strip (ly < 42) */
    if (ly < 42) {
        int tab_w = cos_math::clamp_i((w - 168) / (tab_count > 0 ? tab_count : 1), 116, 196);
        for (int i = 0; i < tab_count; i++) {
            int tx = 10 + i * (tab_w + 6);
            if (lx >= tx && lx < tx + tab_w) {
                if (lx >= tx + tab_w - 26) {
                    close_tab(i);
                } else {
                    active_tab = i;
                    strncpy(url_input, (strcmp(tabs[i].url, "about:home") == 0) ? "" : tabs[i].url, sizeof(url_input) - 1);
                    url_len = (int)strlen(url_input);
                    url_focused = false;
                }
                return;
            }
        }
        int ntx = 12 + tab_count * (tab_w + 6);
        if (tab_count < MAX_TABS && lx >= ntx && lx < ntx + 30) {
            open_new_tab("about:home");
            return;
        }
        return;
    }

    /* 2. Navigation & AwesomeBar Toolbar (42 .. 88) */
    if (ly >= 42 && ly < 88) {
        home_search_focused = false;
        for (int b = 0; b < 4; b++) {
            int bcx = 24 + b * 34;
            if (lx >= bcx - 15 && lx <= bcx + 15) {
                url_focused = false;
                if (b == 0) go_back();
                else if (b == 1) go_forward();
                else if (b == 2) reload_tab();
                else if (b == 3) navigate("about:home", true);
                return;
            }
        }
        int ubx = 152;
        int ubw = w - 236;
        if (lx >= ubx && lx < ubx + ubw) {
            if (lx >= ubx + ubw - 34) {
                tabs[active_tab].bookmarked = !tabs[active_tab].bookmarked;
                return;
            }
            url_focused = true;
            return;
        }
        /* Menu button opens about:support */
        if (lx >= w - 40) {
            url_focused = false;
            navigate("about:support", true);
            return;
        }
        url_focused = false;
        return;
    }

    /* 3. Bookmarks Bar (88 .. 118) */
    if (ly >= 88 && ly < 118) {
        url_focused = false;
        home_search_focused = false;
        int bmx = 14;
        for (int i = 0; i < 6; i++) {
            int lw = cos_font::text_width(k_bookmarks[i].label, false, 13) + 28;
            if (lx >= bmx && lx < bmx + lw) {
                navigate(k_bookmarks[i].url, true);
                return;
            }
            bmx += lw + 8;
        }
        return;
    }

    /* 4. Page Viewport Interactions */
    url_focused = false;
    TabState& cur = tabs[active_tab];
    int vw = w - 4;
    int mid_x = 2 + vw / 2;
    int py = 118 - cur.scroll_y;

    if (strcmp(cur.url, "about:home") == 0 || strcmp(cur.url, "about:newtab") == 0) {
        int sw = cos_math::min_i(560, vw - 64);
        int sx = mid_x - sw / 2;
        int sy = py + 122;
        if (lx >= sx && lx < sx + sw && ly >= sy && ly < sy + 46) {
            if (lx >= sx + sw - 92) {
                if (home_search_len > 0) navigate(home_search, true);
                else navigate("https://mozilla.org", true);
            } else {
                home_search_focused = true;
            }
            return;
        }
        home_search_focused = false;

        static const char* top_urls[6] = {
            "https://mozilla.org", "https://ubuntu.com", "https://github.com/ehekufa/C_OS",
            "file:///home/user/index.html", "about:config", "about:support"
        };
        int grid_w = cos_math::min_i(640, vw - 48);
        int card_w = (grid_w - 28) / 3;
        int gx0    = mid_x - grid_w / 2;
        int gy0    = py + 192;
        for (int i = 0; i < 6; i++) {
            int kx = gx0 + (i % 3) * (card_w + 14);
            int ky = gy0 + (i / 3) * 94;
            if (lx >= kx && lx < kx + card_w && ly >= ky && ly < ky + 80) {
                navigate(top_urls[i], true);
                return;
            }
        }
    }
    else if (starts_with(cur.url, "https://mozilla.org")) {
        int pad_x = 34;
        if (ly >= py + 342 && ly < py + 378) {
            if (lx >= pad_x + 24 && lx < pad_x + 224) navigate("file:///home/user/index.html", true);
            else if (lx >= pad_x + 240 && lx < pad_x + 420) navigate("about:config", true);
        }
    }
    else if (starts_with(cur.url, "https://github.com")) {
        int pad_x = 34;
        int box_w = vw - 64;
        int sbx = pad_x + box_w - 134;
        if (lx >= sbx && lx < sbx + 112 && ly >= py + 32 && ly < py + 64) {
            gh_starred = !gh_starred;
            gh_stars += gh_starred ? 1 : -1;
        }
    }
    else if (starts_with(cur.url, "file://")) {
        int pad_x = 34;
        int box_w = vw - 64;
        if (lx >= pad_x + box_w - 196 && lx < pad_x + box_w - 22 && ly >= py + 34 && ly < py + 66) {
            int nidx = vfs_resolve(cur.url + 7, 0);
            if (nidx >= 0) cos_desktop::open_editor_with_node(nidx);
        }
    }
    else if (strcmp(cur.url, "about:config") == 0) {
        int pad_x = 34;
        int box_w = vw - 64;
        if (lx >= pad_x && lx < pad_x + box_w && ly >= py + 90 && ly < py + 390) {
            int row = (ly - (py + 90)) / 50;
            if (row == 0) cfg_subpixel_aa = !cfg_subpixel_aa;
            else if (row == 1) cfg_fullhd_1080p = !cfg_fullhd_1080p;
            else if (row == 2) cfg_proton_tabs = !cfg_proton_tabs;
            else if (row == 3) cfg_tracking_prot = !cfg_tracking_prot;
            else if (row == 4) g_theme.dark_mode = !g_theme.dark_mode;
            else if (row == 5) g_theme.russian_ui = !g_theme.russian_ui;
        }
    }
    else {
        static const char* res_urls[4] = {
            "https://mozilla.org", "https://ubuntu.com",
            "https://github.com/ehekufa/C_OS", "file:///home/user/index.html"
        };
        int ry = py + 56;
        for (int i = 0; i < 4; i++) {
            if (ly >= ry && ly < ry + 82) {
                navigate(res_urls[i], true);
                return;
            }
            ry += 92;
        }
    }
}

void BrowserWindow::on_scroll(int delta) {
    TabState& cur = tabs[active_tab];
    cur.scroll_y = cos_math::clamp_i(cur.scroll_y - delta * 28, 0, 260);
}

void BrowserWindow::on_key(const key_event_t& ev) {
    if (!ev.pressed) return;

    if (ev.ctrl && (ev.ascii == 't' || ev.ascii == 'T')) {
        open_new_tab("about:home");
        return;
    }
    if (ev.ctrl && (ev.ascii == 'w' || ev.ascii == 'W')) {
        close_tab(active_tab);
        return;
    }
    if (ev.ctrl && (ev.ascii == 'l' || ev.ascii == 'L')) {
        url_focused = true;
        home_search_focused = false;
        return;
    }

    if (url_focused) {
        if (ev.ascii == '\n' || ev.ascii == '\r') {
            navigate(url_input, true);
        } else if (ev.ascii == '\b') {
            if (url_len > 0) url_input[--url_len] = '\0';
        } else if (ev.ascii == 27) {
            url_focused = false;
        } else if (ev.ascii >= 32 && ev.ascii < 127 && url_len + 1 < (int)sizeof(url_input)) {
            url_input[url_len++] = ev.ascii;
            url_input[url_len] = '\0';
        }
        return;
    }

    if (home_search_focused) {
        if (ev.ascii == '\n' || ev.ascii == '\r') {
            if (home_search_len > 0) navigate(home_search, true);
        } else if (ev.ascii == '\b') {
            if (home_search_len > 0) home_search[--home_search_len] = '\0';
        } else if (ev.ascii == 27) {
            home_search_focused = false;
        } else if (ev.ascii >= 32 && ev.ascii < 127 && home_search_len + 1 < (int)sizeof(home_search)) {
            home_search[home_search_len++] = ev.ascii;
            home_search[home_search_len] = '\0';
        }
    }
}
