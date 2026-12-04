#include "web_page.hpp"
#include "web_js.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "stdio.h"
#include "misc/cache/instance/lv_image_cache.h"

namespace cos_web {

static const size_t kHtmlMax = 96U * 1024U;
static const size_t kCssMax = 32U * 1024U;
static const size_t kAssetMax = 24;
static const size_t kImageMax = 8;
static const size_t kImageBytesMax = 96U * 1024U;
static const uint32_t kImagePixelsMax = 4U * 1024U * 1024U;
static const size_t kUrlMax = 1024;
static const size_t kCssRuleMax = 128;
static const size_t kTextMax = 8192;
static const size_t kLinkTextMax = 1024;

struct AssetTask {
    enum Kind { Stylesheet, Script, Image } kind;
    char url[kUrlMax];
};

struct WebImage {
    char url[kUrlMax];
    uint8_t* data;
    size_t length;
    uint16_t width;
    uint16_t height;
    lv_image_dsc_t descriptor;
};

enum LoadPhase { PageIdle, MainPending, AssetsReady, AssetPending, PageReady, PageFailed };

struct PageState {
    char requested_url[kUrlMax];
    char document_url[kUrlMax];
    char title[160];
    char status[128];
    char html[kHtmlMax + 1];
    size_t html_length;
    size_t injected_scan_offset;
    char css[kCssMax + 1];
    size_t css_length;
    char console[2048];
    AssetTask tasks[kAssetMax];
    size_t task_count;
    size_t next_task;
    size_t current_task;
    WebImage images[kImageMax];
    size_t image_count;
    uint32_t expected_generation;
    LoadPhase phase;
    bool has_document;
    bool direct_image;
    bool html_truncated;
    bool js_failed;
};

static PageState g_page;

static char lower_ascii(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c + ('a' - 'A')) : c;
}

static bool ascii_equal(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (lower_ascii(*a++) != lower_ascii(*b++)) return false;
    }
    return *a == '\0' && *b == '\0';
}

static bool ascii_starts(const char* text, const char* prefix) {
    if (!text || !prefix) return false;
    while (*prefix) {
        if (lower_ascii(*text++) != lower_ascii(*prefix++)) return false;
    }
    return true;
}

static void copy_string(char* out, size_t out_size, const char* in) {
    if (!out || out_size == 0) return;
    if (!in) in = "";
    size_t n = strlen(in);
    if (n >= out_size) n = out_size - 1;
    memcpy(out, in, n);
    out[n] = '\0';
}

static const char* skip_space(const char* p) {
    while (p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == '\f')) p++;
    return p;
}

static const char* find_query_fragment(const char* p) {
    if (!p) return NULL;
    while (*p && *p != '?' && *p != '#') p++;
    return *p ? p : NULL;
}

static bool append_part(char* out, size_t capacity, size_t* used,
                        const char* src, size_t length) {
    if (!out || !used || !src || *used + length >= capacity) return false;
    memcpy(out + *used, src, length);
    *used += length;
    out[*used] = '\0';
    return true;
}

static bool resolve_url(const char* base, const char* reference,
                        char* out, size_t capacity) {
    if (!base || !reference || !out || capacity == 0) return false;
    out[0] = '\0';
    reference = skip_space(reference);
    size_t ref_length = strlen(reference);
    while (ref_length && (reference[ref_length - 1] == ' ' || reference[ref_length - 1] == '\t' ||
                          reference[ref_length - 1] == '\r' || reference[ref_length - 1] == '\n')) ref_length--;
    if (ref_length == 0) return false;
    if (reference[0] == '#') return false;

    size_t clean_length = ref_length;
    for (size_t i = 0; i < clean_length; i++) {
        if (reference[i] == '#') { clean_length = i; break; }
    }
    if (clean_length == 0) return false;

    if (ascii_starts(reference, "http://") || ascii_starts(reference, "https://")) {
        if (clean_length >= capacity) return false;
        memcpy(out, reference, clean_length);
        out[clean_length] = '\0';
        return true;
    }

    const char* scheme_end = strstr(base, "://");
    if (!scheme_end) return false;
    size_t origin_length = (size_t)(scheme_end - base) + 3;
    const char* authority_end = base + origin_length;
    while (*authority_end && *authority_end != '/' && *authority_end != '?' && *authority_end != '#') authority_end++;
    origin_length = (size_t)(authority_end - base);

    size_t used = 0;
    if (reference[0] == '/' && reference[1] == '/') {
        size_t scheme_length = (size_t)(scheme_end - base) + 1;
        return append_part(out, capacity, &used, base, scheme_length) &&
               append_part(out, capacity, &used, reference, clean_length);
    }
    if (!append_part(out, capacity, &used, base, origin_length)) return false;

    if (reference[0] == '/') return append_part(out, capacity, &used, reference, clean_length);
    if (reference[0] == '?') {
        const char* suffix = find_query_fragment(authority_end);
        size_t path_length = suffix ? (size_t)(suffix - authority_end) : strlen(authority_end);
        return append_part(out, capacity, &used, authority_end, path_length) &&
               append_part(out, capacity, &used, reference, clean_length);
    }

    const char* suffix = find_query_fragment(authority_end);
    size_t path_length = suffix ? (size_t)(suffix - authority_end) : strlen(authority_end);
    if (path_length == 0) {
        if (!append_part(out, capacity, &used, "/", 1)) return false;
    } else {
        size_t directory_length = path_length;
        while (directory_length && authority_end[directory_length - 1] != '/') directory_length--;
        if (!append_part(out, capacity, &used, authority_end, directory_length)) return false;
    }
    return append_part(out, capacity, &used, reference, clean_length);
}

static bool add_asset(AssetTask::Kind kind, const char* url) {
    if (!url || !url[0] || ascii_starts(url, "data:") || ascii_starts(url, "javascript:") ||
        ascii_starts(url, "mailto:") || ascii_starts(url, "file:")) return false;
    if (!ascii_starts(url, "http://") && !ascii_starts(url, "https://")) return false;
    for (size_t i = 0; i < g_page.task_count; i++) {
        if (ascii_equal(g_page.tasks[i].url, url)) {
            if (kind == AssetTask::Stylesheet) g_page.tasks[i].kind = kind;
            return true;
        }
    }
    if (g_page.task_count >= kAssetMax) return false;
    AssetTask& task = g_page.tasks[g_page.task_count++];
    task.kind = kind;
    copy_string(task.url, sizeof(task.url), url);
    return true;
}

static bool resolve_and_add(AssetTask::Kind kind, const char* base, const char* reference) {
    char absolute[kUrlMax];
    if (!resolve_url(base, reference, absolute, sizeof(absolute))) return false;
    return add_asset(kind, absolute);
}

static const char* tag_end(const char* html, size_t length, size_t start) {
    char quote = 0;
    for (size_t i = start + 1; i < length; i++) {
        char c = html[i];
        if (quote) {
            if (c == quote) quote = 0;
        } else if (c == '\'' || c == '"') {
            quote = c;
        } else if (c == '>') {
            return html + i;
        }
    }
    return NULL;
}

static size_t skip_special_markup(const char* html, size_t length, size_t start) {
    if (!html || start >= length || html[start] != '<') return start;
    if (start + 4 <= length && html[start + 1] == '!' &&
        html[start + 2] == '-' && html[start + 3] == '-') {
        size_t i = start + 4;
        while (i + 3 <= length) {
            if (html[i] == '-' && html[i + 1] == '-' && html[i + 2] == '>') return i + 3;
            i++;
        }
        return length;
    }
    if (start + 2 <= length && (html[start + 1] == '!' || html[start + 1] == '?')) {
        const char* end = tag_end(html, length, start);
        return end ? (size_t)(end - html) + 1 : length;
    }
    return start;
}

struct HtmlTag {
    char name[24];
    const char* attrs;
    const char* end;
    bool closing;
    bool self_closing;
};

static bool parse_tag(const char* html, size_t length, size_t start, HtmlTag* result) {
    if (!html || !result || start >= length || html[start] != '<') return false;
    const char* end = tag_end(html, length, start);
    if (!end) return false;
    const char* p = html + start + 1;
    result->closing = false;
    result->self_closing = false;
    if (p < end && *p == '/') { result->closing = true; p++; }
    p = skip_space(p);
    size_t n = 0;
    while (p < end && ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
                       (*p >= '0' && *p <= '9') || *p == '-' || *p == ':')) {
        if (n + 1 < sizeof(result->name)) result->name[n++] = lower_ascii(*p);
        p++;
    }
    if (n == 0) return false;
    result->name[n] = '\0';
    result->attrs = p;
    result->end = end;
    const char* tail = end;
    while (tail > p && (tail[-1] == ' ' || tail[-1] == '\t' || tail[-1] == '\r' || tail[-1] == '\n')) tail--;
    result->self_closing = !result->closing && tail > p && tail[-1] == '/';
    return true;
}

static bool get_attribute(const HtmlTag& tag, const char* name, char* out, size_t out_size) {
    if (!out || out_size == 0) return false;
    out[0] = '\0';
    const char* p = tag.attrs;
    while (p < tag.end) {
        p = skip_space(p);
        if (p >= tag.end || *p == '/' || *p == '>') break;
        char attr_name[32];
        size_t n = 0;
        while (p < tag.end && *p != '=' && *p != ' ' && *p != '\t' && *p != '\r' &&
               *p != '\n' && *p != '/' && *p != '>') {
            if (n + 1 < sizeof(attr_name)) attr_name[n++] = lower_ascii(*p);
            p++;
        }
        attr_name[n] = '\0';
        p = skip_space(p);
        const char* value_start = p;
        size_t value_length = 0;
        if (p < tag.end && *p == '=') {
            p++;
            p = skip_space(p);
            if (p < tag.end && (*p == '\'' || *p == '"')) {
                char quote = *p++;
                value_start = p;
                while (p < tag.end && *p != quote) p++;
                value_length = (size_t)(p - value_start);
                if (p < tag.end) p++;
            } else {
                value_start = p;
                while (p < tag.end && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n' && *p != '>') p++;
                value_length = (size_t)(p - value_start);
            }
        }
        if (ascii_equal(attr_name, name)) {
            if (value_length >= out_size) value_length = out_size - 1;
            if (value_length) memcpy(out, value_start, value_length);
            out[value_length] = '\0';
            return true;
        }
        if (p <= value_start) p++;
    }
    return false;
}

static bool tag_is_block(const char* name) {
    static const char* tags[] = {"address", "article", "aside", "blockquote", "div", "dl", "dt", "dd",
        "fieldset", "figcaption", "figure", "footer", "form", "h1", "h2", "h3", "h4", "h5", "h6",
        "header", "hr", "li", "main", "nav", "ol", "p", "pre", "section", "table", "tbody", "thead",
        "tfoot", "tr", "td", "th", "ul"};
    for (size_t i = 0; i < sizeof(tags) / sizeof(tags[0]); i++) if (ascii_equal(name, tags[i])) return true;
    return false;
}

static bool tag_is_hidden(const char* name) {
    return ascii_equal(name, "head") || ascii_equal(name, "script") || ascii_equal(name, "style") ||
           ascii_equal(name, "title") || ascii_equal(name, "meta") || ascii_equal(name, "link") ||
           ascii_equal(name, "base") || ascii_equal(name, "noscript") || ascii_equal(name, "template") ||
           ascii_equal(name, "svg");
}

static bool tag_is_void(const char* name) {
    return ascii_equal(name, "area") || ascii_equal(name, "base") || ascii_equal(name, "br") ||
           ascii_equal(name, "col") || ascii_equal(name, "embed") || ascii_equal(name, "hr") ||
           ascii_equal(name, "img") || ascii_equal(name, "input") || ascii_equal(name, "link") ||
           ascii_equal(name, "meta") || ascii_equal(name, "param") || ascii_equal(name, "source") ||
           ascii_equal(name, "track") || ascii_equal(name, "wbr");
}

static void append_css(char* out, size_t capacity, size_t* used, const char* css, size_t length,
                       const char* base_url, bool collect_urls) {
    if (!css || !out || !used) return;
    for (size_t i = 0; i < length && *used + 1 < capacity;) {
        if (collect_urls && i + 4 <= length && lower_ascii(css[i]) == 'u' &&
            lower_ascii(css[i + 1]) == 'r' && lower_ascii(css[i + 2]) == 'l') {
            size_t p = i + 3;
            while (p < length && (css[p] == ' ' || css[p] == '\t')) p++;
            if (p < length && css[p] == '(') {
                p++;
                while (p < length && (css[p] == ' ' || css[p] == '\t')) p++;
                char quote = 0;
                if (p < length && (css[p] == '\'' || css[p] == '"')) quote = css[p++];
                size_t begin = p;
                while (p < length && (quote ? css[p] != quote : css[p] != ')' && css[p] != ' ')) p++;
                size_t n = p - begin;
                char ref[kUrlMax];
                char absolute[kUrlMax];
                if (n && n < sizeof(ref)) {
                    memcpy(ref, css + begin, n);
                    ref[n] = '\0';
                    if (resolve_url(base_url, ref, absolute, sizeof(absolute))) {
                        if (add_asset(AssetTask::Image, absolute)) {
                            static const char prefix[] = "url(\"";
                            static const char suffix[] = "\")";
                            append_part(out, capacity, used, prefix, sizeof(prefix) - 1);
                            append_part(out, capacity, used, absolute, strlen(absolute));
                            append_part(out, capacity, used, suffix, sizeof(suffix) - 1);
                            while (p < length && css[p] != ')') p++;
                            if (p < length) p++;
                            i = p;
                            continue;
                        }
                    }
                }
            }
        }
        out[(*used)++] = css[i++];
        out[*used] = '\0';
    }
}

static void append_page_css(const char* css, size_t length, const char* base_url, bool collect_urls) {
    if (!css || !length || g_page.css_length >= kCssMax) return;
    append_css(g_page.css, sizeof(g_page.css), &g_page.css_length, css, length, base_url, collect_urls);
}

static bool contains_token(const char* list, const char* token) {
    if (!list || !token || !token[0]) return false;
    size_t token_length = strlen(token);
    const char* p = list;
    while (*p) {
        p = skip_space(p);
        const char* start = p;
        while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') p++;
        if ((size_t)(p - start) == token_length) {
            size_t i = 0;
            while (i < token_length && lower_ascii(start[i]) == lower_ascii(token[i])) i++;
            if (i == token_length) return true;
        }
    }
    return false;
}

static bool is_javascript_type(const char* type) {
    return !type || !type[0] || ascii_starts(type, "text/javascript") ||
           ascii_starts(type, "application/javascript") || ascii_starts(type, "application/ecmascript") ||
           ascii_starts(type, "text/ecmascript");
}

static void inject_script_output(void) {
    const char* generated = web_js_written_html();
    if (!generated || !generated[0]) return;
    size_t append_length = strlen(generated);
    if (g_page.html_length + append_length >= sizeof(g_page.html)) {
        append_length = sizeof(g_page.html) - 1 - g_page.html_length;
        g_page.html_truncated = true;
    }
    if (append_length) {
        memcpy(g_page.html + g_page.html_length, generated, append_length);
        g_page.html_length += append_length;
        g_page.html[g_page.html_length] = '\0';
    }
    web_js_clear_written_html();
}

static void scan_markup(const char* html, size_t length, const char* base_url,
                        bool execute_inline_scripts) {
    for (size_t i = 0; i < length;) {
        if (html[i] != '<') { i++; continue; }
        size_t special_end = skip_special_markup(html, length, i);
        if (special_end > i) { i = special_end; continue; }
        HtmlTag tag;
        if (!parse_tag(html, length, i, &tag)) { i++; continue; }
        size_t end = (size_t)(tag.end - html);
        if (tag.closing) { i = end + 1; continue; }

        char href[kUrlMax];
        char src[kUrlMax];
        char rel[128];
        char type[128];
        char inline_style[256];
        get_attribute(tag, "href", href, sizeof(href));
        get_attribute(tag, "src", src, sizeof(src));
        get_attribute(tag, "rel", rel, sizeof(rel));
        get_attribute(tag, "type", type, sizeof(type));
        get_attribute(tag, "style", inline_style, sizeof(inline_style));
        if (inline_style[0]) {
            char scratch[512];
            size_t scratch_length = 0;
            scratch[0] = '\0';
            append_css(scratch, sizeof(scratch), &scratch_length, inline_style,
                       strlen(inline_style), base_url, true);
        }

        if (ascii_equal(tag.name, "style")) {
            const char* content_start = tag.end + 1;
            size_t remaining = length - (size_t)(content_start - html);
            const char* close = NULL;
            for (size_t p = 0; p + 8 <= remaining; p++) {
                if (html[content_start - html + p] == '<' &&
                    lower_ascii(html[content_start - html + p + 1]) == '/' &&
                    lower_ascii(html[content_start - html + p + 2]) == 's' &&
                    lower_ascii(html[content_start - html + p + 3]) == 't' &&
                    lower_ascii(html[content_start - html + p + 4]) == 'y' &&
                    lower_ascii(html[content_start - html + p + 5]) == 'l' &&
                    lower_ascii(html[content_start - html + p + 6]) == 'e') {
                    close = html + (content_start - html + p);
                    break;
                }
            }
            if (close) append_page_css(content_start, (size_t)(close - content_start), base_url, true);
            i = close ? (size_t)(close - html) + 8 : end + 1;
            continue;
        }
        if (ascii_equal(tag.name, "link") && contains_token(rel, "stylesheet") && href[0]) {
            resolve_and_add(AssetTask::Stylesheet, base_url, href);
        } else if (ascii_equal(tag.name, "img") && src[0]) {
            resolve_and_add(AssetTask::Image, base_url, src);
        } else if (ascii_equal(tag.name, "script")) {
            if (src[0]) {
                resolve_and_add(AssetTask::Script, base_url, src);
            } else if (execute_inline_scripts && is_javascript_type(type)) {
                const char* content_start = tag.end + 1;
                const char* close = NULL;
                size_t scan = (size_t)(content_start - html);
                for (size_t p = scan; p + 9 <= length; p++) {
                    if (html[p] == '<' && html[p + 1] == '/' &&
                        lower_ascii(html[p + 2]) == 's' && lower_ascii(html[p + 3]) == 'c' &&
                        lower_ascii(html[p + 4]) == 'r' && lower_ascii(html[p + 5]) == 'i' &&
                        lower_ascii(html[p + 6]) == 'p' && lower_ascii(html[p + 7]) == 't') {
                        close = html + p;
                        break;
                    }
                }
                if (close) {
                    size_t script_length = (size_t)(close - content_start);
                    if (script_length <= 8192 && script_length) {
                        if (!web_js_execute(content_start, script_length)) g_page.js_failed = true;
                        inject_script_output();
                    }
                    i = (size_t)(close - html) + 9;
                    continue;
                }
            }
        }
        if (tag.self_closing || tag_is_void(tag.name)) i = end + 1;
        else i = end + 1;
    }
}

static void copy_console(void) {
    const char* text = web_js_console_text();
    if (!text) return;
    size_t n = strlen(text);
    if (n >= sizeof(g_page.console)) n = sizeof(g_page.console) - 1;
    memcpy(g_page.console, text, n);
    g_page.console[n] = '\0';
}

static void set_page_title_from_html(void) {
    g_page.title[0] = '\0';
    for (size_t i = 0; i < g_page.html_length;) {
        if (g_page.html[i] != '<') { i++; continue; }
        size_t special_end = skip_special_markup(g_page.html, g_page.html_length, i);
        if (special_end > i) { i = special_end; continue; }
        HtmlTag tag;
        if (!parse_tag(g_page.html, g_page.html_length, i, &tag)) { i++; continue; }
        size_t end = (size_t)(tag.end - g_page.html);
        if (!tag.closing && ascii_equal(tag.name, "title")) {
            const char* start = tag.end + 1;
            const char* close = NULL;
            size_t p = (size_t)(start - g_page.html);
            while (p + 8 <= g_page.html_length) {
                if (g_page.html[p] == '<' && g_page.html[p + 1] == '/' &&
                    lower_ascii(g_page.html[p + 2]) == 't' && lower_ascii(g_page.html[p + 3]) == 'i' &&
                    lower_ascii(g_page.html[p + 4]) == 't' && lower_ascii(g_page.html[p + 5]) == 'l' &&
                    lower_ascii(g_page.html[p + 6]) == 'e') { close = g_page.html + p; break; }
                p++;
            }
            if (close) {
                size_t n = (size_t)(close - start);
                if (n >= sizeof(g_page.title)) n = sizeof(g_page.title) - 1;
                memcpy(g_page.title, start, n);
                g_page.title[n] = '\0';
                for (size_t j = 0; g_page.title[j]; j++) if (g_page.title[j] == '\r' || g_page.title[j] == '\n') g_page.title[j] = ' ';
            }
            break;
        }
        i = end + 1;
    }
    const char* scripted_title = web_js_document_title();
    if (scripted_title && scripted_title[0]) copy_string(g_page.title, sizeof(g_page.title), scripted_title);
    if (!g_page.title[0]) copy_string(g_page.title, sizeof(g_page.title), "Web page");
}

static bool read_jpeg_dimensions(const uint8_t* data, size_t length, uint16_t* width, uint16_t* height) {
    if (!data || length < 4 || data[0] != 0xFF || data[1] != 0xD8) return false;
    size_t p = 2;
    while (p + 4 <= length) {
        if (data[p] != 0xFF) { p++; continue; }
        while (p < length && data[p] == 0xFF) p++;
        if (p >= length) break;
        uint8_t marker = data[p++];
        if (marker == 0xD8 || marker == 0xD9 || (marker >= 0xD0 && marker <= 0xD7)) continue;
        if (p + 2 > length) break;
        uint16_t segment_length = (uint16_t)((data[p] << 8) | data[p + 1]);
        if (segment_length < 2 || p + segment_length > length) break;
        bool sof = (marker >= 0xC0 && marker <= 0xC3) || (marker >= 0xC5 && marker <= 0xC7) ||
                   (marker >= 0xC9 && marker <= 0xCB) || (marker >= 0xCD && marker <= 0xCF);
        if (sof && segment_length >= 7) {
            uint16_t h = (uint16_t)((data[p + 3] << 8) | data[p + 4]);
            uint16_t w = (uint16_t)((data[p + 5] << 8) | data[p + 6]);
            if (w && h) { *width = w; *height = h; return true; }
        }
        p += segment_length;
    }
    return false;
}

static bool read_png_dimensions(const uint8_t* data, size_t length, uint16_t* width, uint16_t* height) {
    static const uint8_t signature[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (!data || length < 24 || memcmp(data, signature, sizeof(signature)) != 0) return false;
    uint32_t w = ((uint32_t)data[16] << 24) | ((uint32_t)data[17] << 16) | ((uint32_t)data[18] << 8) | data[19];
    uint32_t h = ((uint32_t)data[20] << 24) | ((uint32_t)data[21] << 16) | ((uint32_t)data[22] << 8) | data[23];
    if (!w || !h || w > 65535 || h > 65535) return false;
    *width = (uint16_t)w;
    *height = (uint16_t)h;
    return true;
}

static WebImage* find_image(const char* url) {
    if (!url) return NULL;
    for (size_t i = 0; i < g_page.image_count; i++) if (ascii_equal(g_page.images[i].url, url)) return &g_page.images[i];
    return NULL;
}

static WebImage* find_image_reference(const char* base, const char* reference) {
    char absolute[kUrlMax];
    if (!resolve_url(base, reference, absolute, sizeof(absolute))) return NULL;
    return find_image(absolute);
}

static bool store_image(const char* url, const char* bytes, size_t length) {
    if (!url || !bytes || length < 8 || length > kImageBytesMax || g_page.image_count >= kImageMax) return false;
    uint16_t width = 0, height = 0;
    const uint8_t* data = (const uint8_t*)bytes;
    bool supported = read_png_dimensions(data, length, &width, &height) ||
                     read_jpeg_dimensions(data, length, &width, &height);
    if (!supported || (uint32_t)width * (uint32_t)height > kImagePixelsMax) return false;

    uint8_t* copy = (uint8_t*)malloc(length);
    if (!copy) return false;
    memcpy(copy, data, length);
    WebImage& image = g_page.images[g_page.image_count++];
    memset(&image, 0, sizeof(image));
    copy_string(image.url, sizeof(image.url), url);
    image.data = copy;
    image.length = length;
    image.width = width;
    image.height = height;
    image.descriptor.header.magic = LV_IMAGE_HEADER_MAGIC;
    image.descriptor.header.cf = LV_COLOR_FORMAT_RAW;
    image.descriptor.header.w = width;
    image.descriptor.header.h = height;
    image.descriptor.header.stride = 0;
    image.descriptor.data_size = (uint32_t)length;
    image.descriptor.data = image.data;
    return true;
}

static void release_images(void) {
    for (size_t i = 0; i < g_page.image_count; i++) {
        lv_image_cache_drop(&g_page.images[i].descriptor);
        free(g_page.images[i].data);
        g_page.images[i].data = NULL;
    }
    g_page.image_count = 0;
}

void begin(const char* url) {
    web_js_end();
    release_images();
    memset(&g_page, 0, sizeof(g_page));
    if (!url || !url[0]) {
        g_page.phase = PageIdle;
        return;
    }
    copy_string(g_page.requested_url, sizeof(g_page.requested_url), url);
    copy_string(g_page.document_url, sizeof(g_page.document_url), url);
    copy_string(g_page.status, sizeof(g_page.status), "Loading document");
    g_page.phase = MainPending;
}

void set_http_generation(uint32_t generation) {
    g_page.expected_generation = generation;
}

void on_http_result(uint32_t generation, http_client_state_t state,
                    const char* final_url, const char* content_type,
                    const char* body, size_t body_length, bool truncated) {
    if (generation != g_page.expected_generation) return;
    bool success = state == HTTP_CLIENT_COMPLETE;
    if (g_page.phase == MainPending) {
        if (!success || !body) {
            g_page.phase = PageFailed;
            copy_string(g_page.status, sizeof(g_page.status), http_client_state_text());
            return;
        }
        copy_string(g_page.document_url, sizeof(g_page.document_url), final_url && final_url[0] ? final_url : g_page.requested_url);
        g_page.html_truncated = truncated;
        g_page.has_document = true;
        if (ascii_starts(content_type, "image/")) {
            g_page.direct_image = store_image(g_page.document_url, body, body_length);
            g_page.phase = g_page.direct_image ? PageReady : PageFailed;
            copy_string(g_page.status, sizeof(g_page.status), g_page.direct_image ? "Image loaded" : "Unsupported image format or image too large");
            return;
        }
        if (body_length >= sizeof(g_page.html)) body_length = sizeof(g_page.html) - 1;
        if (body_length) memcpy(g_page.html, body, body_length);
        g_page.html[body_length] = '\0';
        g_page.html_length = body_length;
        copy_string(g_page.document_url, sizeof(g_page.document_url), final_url && final_url[0] ? final_url : g_page.requested_url);
        copy_string(g_page.status, sizeof(g_page.status), "Preparing document");

        /* Honor a simple <base href> before resolving any linked assets. */
        for (size_t i = 0; i < g_page.html_length;) {
            if (g_page.html[i] != '<') { i++; continue; }
            size_t special_end = skip_special_markup(g_page.html, g_page.html_length, i);
            if (special_end > i) { i = special_end; continue; }
            HtmlTag tag;
            if (!parse_tag(g_page.html, g_page.html_length, i, &tag)) { i++; continue; }
            if (!tag.closing && ascii_equal(tag.name, "base")) {
                char href[kUrlMax], resolved[kUrlMax];
                if (get_attribute(tag, "href", href, sizeof(href)) &&
                    resolve_url(g_page.document_url, href, resolved, sizeof(resolved))) {
                    copy_string(g_page.document_url, sizeof(g_page.document_url), resolved);
                }
                break;
            }
            i = (size_t)(tag.end - g_page.html) + 1;
        }

        web_js_begin();
        size_t original_html_length = g_page.html_length;
        scan_markup(g_page.html, original_html_length, g_page.document_url, true);
        g_page.injected_scan_offset = original_html_length;
        inject_script_output();
        if (g_page.html_length > g_page.injected_scan_offset) {
            scan_markup(g_page.html + g_page.injected_scan_offset,
                        g_page.html_length - g_page.injected_scan_offset,
                        g_page.document_url, false);
        }
        copy_console();
        set_page_title_from_html();
        g_page.phase = AssetsReady;
        g_page.next_task = 0;
        if (g_page.task_count == 0) {
            g_page.phase = PageReady;
            web_js_end();
        }
        return;
    }

    if (g_page.phase != AssetPending || g_page.current_task >= g_page.task_count) return;
    AssetTask task = g_page.tasks[g_page.current_task];
    if (success && body) {
        if (task.kind == AssetTask::Stylesheet) {
            size_t max = body_length;
            if (max > 8192) max = 8192;
            append_page_css(body, max, final_url && final_url[0] ? final_url : task.url, true);
        } else if (task.kind == AssetTask::Script) {
            if (body_length <= 8192 && body_length && web_js_execute(body, body_length)) {
                size_t old_length = g_page.html_length;
                inject_script_output();
                if (g_page.html_length > old_length) {
                    scan_markup(g_page.html + old_length, g_page.html_length - old_length,
                                g_page.document_url, false);
                }
                copy_console();
                set_page_title_from_html();
            } else {
                g_page.js_failed = true;
            }
        } else if (task.kind == AssetTask::Image && !truncated) {
            (void)store_image(task.url, body, body_length);
        }
    }
    g_page.next_task = g_page.current_task + 1;
    g_page.phase = AssetsReady;
    snprintf(g_page.status, sizeof(g_page.status), "Loading resources (%u/%u)",
             (unsigned)g_page.next_task, (unsigned)g_page.task_count);
    if (g_page.next_task >= g_page.task_count) {
        g_page.phase = PageReady;
        copy_string(g_page.status, sizeof(g_page.status),
                    g_page.html_truncated ? "Page rendered (document truncated)" : "Page rendered");
        web_js_end();
    }
}

bool next_resource_url(char* out, size_t out_size) {
    if (!out || out_size == 0 || g_page.phase != AssetsReady) return false;
    out[0] = '\0';
    if (g_page.next_task >= g_page.task_count) {
        g_page.phase = PageReady;
        copy_string(g_page.status, sizeof(g_page.status), "Page rendered");
        web_js_end();
        return false;
    }

    /* Fetch styles and scripts before images so layout and dynamic text appear
     * first; requests remain sequential on this single-PCB client. */
    size_t chosen = g_page.next_task;
    for (size_t i = g_page.next_task; i < g_page.task_count; i++) {
        if (g_page.tasks[i].kind == AssetTask::Stylesheet) { chosen = i; break; }
    }
    if (g_page.tasks[chosen].kind == AssetTask::Image) {
        for (size_t i = g_page.next_task; i < g_page.task_count; i++) {
            if (g_page.tasks[i].kind == AssetTask::Script) { chosen = i; break; }
        }
    }
    if (chosen != g_page.next_task) {
        AssetTask temporary = g_page.tasks[g_page.next_task];
        g_page.tasks[g_page.next_task] = g_page.tasks[chosen];
        g_page.tasks[chosen] = temporary;
    }
    g_page.current_task = g_page.next_task;
    copy_string(out, out_size, g_page.tasks[g_page.current_task].url);
    g_page.phase = AssetPending;
    snprintf(g_page.status, sizeof(g_page.status), "Loading resource %u/%u",
             (unsigned)(g_page.current_task + 1), (unsigned)g_page.task_count);
    return true;
}

bool has_document() { return g_page.has_document; }
bool is_loading() { return g_page.phase == MainPending || g_page.phase == AssetsReady || g_page.phase == AssetPending; }
const char* title() { return g_page.title[0] ? g_page.title : "Web page"; }
const char* base_url() { return g_page.document_url; }
const char* console_text() { return g_page.console; }
const char* status_text() { return g_page.status[0] ? g_page.status : "Ready"; }

/* ------------------------- HTML/CSS rendering ------------------------- */

struct CssDecl {
    uint32_t color;
    uint32_t background;
    int font_px;
    int padding;
    int margin_top;
    int margin_bottom;
    int radius;
    int align;
    bool has_color;
    bool has_background;
    bool display_none;
    bool bold;
    bool italic;
    bool underline;
    bool has_font_px;
    bool has_padding;
    bool has_margin_top;
    bool has_margin_bottom;
    bool has_radius;
    bool has_align;
    bool background_transparent;
    char background_image[256];
};

struct CssRule {
    char selector[96];
    CssDecl declarations;
    int specificity;
};

struct RenderStyle {
    uint32_t color;
    uint32_t background;
    int font_px;
    int padding;
    int margin_top;
    int margin_bottom;
    int radius;
    int align;
    bool has_background;
    bool background_transparent;
    bool display_none;
    bool bold;
    bool italic;
    bool underline;
    bool preformatted;
    char background_image[256];
};

static CssRule g_rules[kCssRuleMax];
static size_t g_rule_count;

static void trim_span(const char** start, const char** end) {
    while (*start < *end && (**start == ' ' || **start == '\t' || **start == '\r' || **start == '\n')) (*start)++;
    while (*end > *start && ((*end)[-1] == ' ' || (*end)[-1] == '\t' || (*end)[-1] == '\r' || (*end)[-1] == '\n')) (*end)--;
}

static bool parse_color(const char* text, uint32_t* out) {
    if (!text || !out) return false;
    while (*text == ' ' || *text == '\t') text++;
    if (*text == '#') {
        text++;
        if (strlen(text) == 3) {
            uint32_t r = (uint32_t)(text[0] <= '9' ? text[0] - '0' : lower_ascii(text[0]) - 'a' + 10);
            uint32_t g = (uint32_t)(text[1] <= '9' ? text[1] - '0' : lower_ascii(text[1]) - 'a' + 10);
            uint32_t b = (uint32_t)(text[2] <= '9' ? text[2] - '0' : lower_ascii(text[2]) - 'a' + 10);
            *out = (r * 17U << 16) | (g * 17U << 8) | (b * 17U);
            return true;
        }
        uint32_t value = 0;
        size_t n = 0;
        while (*text && n < 6) {
            char c = lower_ascii(*text++);
            uint32_t d;
            if (c >= '0' && c <= '9') d = (uint32_t)(c - '0');
            else if (c >= 'a' && c <= 'f') d = (uint32_t)(c - 'a' + 10);
            else return false;
            value = (value << 4) | d;
            n++;
        }
        if (n == 6) { *out = value; return true; }
        return false;
    }
    if (ascii_starts(text, "rgb(")) {
        int r = 0, g = 0, b = 0;
        if (sscanf(text + 4, "%d , %d , %d", &r, &g, &b) == 3) {
            if (r < 0) r = 0;
            if (r > 255) r = 255;
            if (g < 0) g = 0;
            if (g > 255) g = 255;
            if (b < 0) b = 0;
            if (b > 255) b = 255;
            *out = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
            return true;
        }
    }
    struct NamedColor { const char* name; uint32_t value; };
    static const NamedColor names[] = {
        {"black",0x000000},{"white",0xFFFFFF},{"red",0xFF0000},{"green",0x008000},
        {"blue",0x0000FF},{"gray",0x808080},{"grey",0x808080},{"silver",0xC0C0C0},
        {"yellow",0xFFFF00},{"orange",0xFFA500},{"purple",0x800080},{"navy",0x000080},
        {"teal",0x008080},{"maroon",0x800000},{"lime",0x00FF00},{"aqua",0x00FFFF},
        {"fuchsia",0xFF00FF},{"rebeccapurple",0x663399},{"transparent",0x000000}
    };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (ascii_equal(text, names[i].name)) { *out = names[i].value; return true; }
    }
    return false;
}

static int parse_pixels(const char* text, int default_px) {
    if (!text) return default_px;
    while (*text == ' ' || *text == '\t') text++;
    char* end = NULL;
    int value = (int)strtol(text, &end, 10);
    if (end == text) return default_px;
    if (value < 0) value = 0;
    if (value > 96) value = 96;
    if (end[0] == 'e' || end[0] == 'E') value *= 16;
    else if (end[0] == 'r' || end[0] == 'R') value *= 16;
    else if (end[0] == 'p' && end[1] == 't') value = value * 4 / 3;
    return value;
}

static bool important_value(const char* value) {
    return strstr(value, "!important") != NULL || strstr(value, "!IMPORTANT") != NULL;
}

static void parse_declarations(const char* text, size_t length, CssDecl* out) {
    memset(out, 0, sizeof(*out));
    size_t pos = 0;
    while (pos < length) {
        size_t start = pos;
        while (pos < length && text[pos] != ':' && text[pos] != ';') pos++;
        if (pos >= length || text[pos] != ':') { while (pos < length && text[pos] != ';') pos++; if (pos < length) pos++; continue; }
        const char* name_start = text + start;
        const char* name_end = text + pos;
        pos++;
        size_t value_start_pos = pos;
        char quote = 0;
        while (pos < length) {
            char c = text[pos];
            if (quote) { if (c == quote) quote = 0; }
            else if (c == '\'' || c == '"') quote = c;
            else if (c == ';') break;
            pos++;
        }
        const char* value_start = text + value_start_pos;
        const char* value_end = text + pos;
        trim_span(&name_start, &name_end);
        trim_span(&value_start, &value_end);
        char name[48];
        size_t name_len = (size_t)(name_end - name_start);
        if (name_len >= sizeof(name)) name_len = sizeof(name) - 1;
        for (size_t i = 0; i < name_len; i++) name[i] = lower_ascii(name_start[i]);
        name[name_len] = '\0';
        char value[256];
        size_t value_len = (size_t)(value_end - value_start);
        if (value_len >= sizeof(value)) value_len = sizeof(value) - 1;
        memcpy(value, value_start, value_len);
        value[value_len] = '\0';
        if (important_value(value)) {
            char* bang = strstr(value, "!");
            if (bang) *bang = '\0';
        }

        uint32_t color;
        if (ascii_equal(name, "color") && parse_color(value, &color)) {
            out->color = color; out->has_color = true;
        } else if (ascii_equal(name, "background-color") && parse_color(value, &color)) {
            out->background = color; out->has_background = true;
            out->background_transparent = ascii_equal(value, "transparent");
        } else if (ascii_equal(name, "background")) {
            if (parse_color(value, &color)) {
                out->background = color; out->has_background = true;
                out->background_transparent = ascii_equal(value, "transparent");
            }
            if (strstr(value, "url(")) copy_string(out->background_image, sizeof(out->background_image), value);
        } else if (ascii_equal(name, "font-size")) {
            out->font_px = parse_pixels(value, 14); out->has_font_px = true;
        } else if (ascii_equal(name, "font-weight")) {
            out->bold = ascii_equal(value, "bold") || ascii_equal(value, "bolder") || atoi(value) >= 600;
        } else if (ascii_equal(name, "font-style")) {
            out->italic = ascii_equal(value, "italic") || ascii_equal(value, "oblique");
        } else if (ascii_equal(name, "text-decoration")) {
            out->underline = strstr(value, "underline") != NULL;
        } else if (ascii_equal(name, "text-align")) {
            out->align = ascii_equal(value, "center") ? 1 : (ascii_equal(value, "right") ? 2 : (ascii_equal(value, "justify") ? 3 : 0));
            out->has_align = true;
        } else if (ascii_equal(name, "display") && ascii_equal(value, "none")) {
            out->display_none = true;
        } else if (ascii_equal(name, "padding")) {
            out->padding = parse_pixels(value, 0); out->has_padding = true;
        } else if (ascii_equal(name, "margin")) {
            int m = parse_pixels(value, 0);
            out->margin_top = m; out->margin_bottom = m;
            out->has_margin_top = out->has_margin_bottom = true;
        } else if (ascii_equal(name, "margin-top")) {
            out->margin_top = parse_pixels(value, 0); out->has_margin_top = true;
        } else if (ascii_equal(name, "margin-bottom")) {
            out->margin_bottom = parse_pixels(value, 0); out->has_margin_bottom = true;
        } else if (ascii_equal(name, "border-radius")) {
            out->radius = parse_pixels(value, 0); out->has_radius = true;
        } else if (ascii_equal(name, "background-image")) {
            copy_string(out->background_image, sizeof(out->background_image), value);
        }
        if (pos < length && text[pos] == ';') pos++;
    }
}

static int selector_specificity(const char* selector) {
    int score = 0;
    for (const char* p = selector; *p; p++) {
        if (*p == '#') score += 100;
        else if (*p == '.') score += 10;
    }
    if (score == 0 && selector[0] != '*') score = 1;
    return score;
}

static void parse_stylesheet(void) {
    g_rule_count = 0;
    const char* css = g_page.css;
    size_t length = g_page.css_length;
    size_t pos = 0;
    while (pos < length && g_rule_count < kCssRuleMax) {
        while (pos < length && (css[pos] == ' ' || css[pos] == '\t' || css[pos] == '\r' || css[pos] == '\n' || css[pos] == ';')) pos++;
        if (pos + 1 < length && css[pos] == '/' && css[pos + 1] == '*') {
            pos += 2;
            while (pos + 1 < length && !(css[pos] == '*' && css[pos + 1] == '/')) pos++;
            pos = pos + 1 < length ? pos + 2 : length;
            continue;
        }
        size_t sel_start = pos;
        while (pos < length && css[pos] != '{') pos++;
        if (pos >= length) break;
        size_t sel_end = pos++;
        size_t decl_start = pos;
        while (pos < length && css[pos] != '}') pos++;
        size_t decl_end = pos;
        if (pos < length) pos++;
        const char* s = css + sel_start;
        const char* e = css + sel_end;
        trim_span(&s, &e);
        if (s == e) continue;
        CssDecl declarations;
        parse_declarations(css + decl_start, decl_end - decl_start, &declarations);
        while (s < e && g_rule_count < kCssRuleMax) {
            const char* comma = s;
            while (comma < e && *comma != ',') comma++;
            const char* part_start = s;
            const char* part_end = comma;
            trim_span(&part_start, &part_end);
            if (part_end > part_start) {
                CssRule& rule = g_rules[g_rule_count++];
                size_t n = (size_t)(part_end - part_start);
                if (n >= sizeof(rule.selector)) n = sizeof(rule.selector) - 1;
                memcpy(rule.selector, part_start, n);
                rule.selector[n] = '\0';
                rule.declarations = declarations;
                rule.specificity = selector_specificity(rule.selector);
            }
            s = comma < e ? comma + 1 : e;
        }
    }
}

static bool class_contains(const char* classes, const char* wanted) {
    if (!classes || !wanted || !wanted[0]) return false;
    size_t wanted_len = strlen(wanted);
    const char* p = classes;
    while (*p) {
        p = skip_space(p);
        const char* start = p;
        while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') p++;
        if ((size_t)(p - start) == wanted_len && strncmp(start, wanted, wanted_len) == 0) return true;
    }
    return false;
}

static bool selector_matches(const char* selector, const char* tag,
                             const char* id, const char* classes) {
    if (!selector || !selector[0]) return false;
    while (*selector == ' ' || *selector == '\t') selector++;
    /* Descendant selectors are approximated by testing their final simple selector. */
    const char* simple = selector;
    for (const char* p = selector; *p; p++) if (*p == ' ' || *p == '>') simple = p + 1;
    while (*simple == ' ' || *simple == '>') simple++;
    char tag_part[32] = {0}, class_part[48] = {0}, id_part[48] = {0};
    size_t t = 0, c = 0, d = 0;
    const char* p = simple;
    while (*p && *p != '.' && *p != '#') { if (t + 1 < sizeof(tag_part)) tag_part[t++] = lower_ascii(*p); p++; }
    while (*p) {
        char marker = *p++;
        char* target = marker == '.' ? class_part : id_part;
        size_t cap = marker == '.' ? sizeof(class_part) : sizeof(id_part);
        size_t* used = marker == '.' ? &c : &d;
        while (*p && *p != '.' && *p != '#') { if (*used + 1 < cap) target[(*used)++] = *p; p++; }
        target[*used] = '\0';
    }
    if (tag_part[0] && !ascii_equal(tag_part, "*") && !ascii_equal(tag_part, tag)) return false;
    if (class_part[0] && !class_contains(classes, class_part)) return false;
    if (id_part[0] && !ascii_equal(id_part, id)) return false;
    return true;
}

static void apply_decl(RenderStyle* style, const CssDecl& decl) {
    if (decl.has_color) style->color = decl.color;
    if (decl.has_background) {
        style->background = decl.background;
        style->has_background = true;
        style->background_transparent = decl.background_transparent;
    }
    if (decl.has_font_px) style->font_px = decl.font_px;
    if (decl.has_padding) style->padding = decl.padding;
    if (decl.has_margin_top) style->margin_top = decl.margin_top;
    if (decl.has_margin_bottom) style->margin_bottom = decl.margin_bottom;
    if (decl.has_radius) style->radius = decl.radius;
    if (decl.has_align) style->align = decl.align;
    if (decl.display_none) style->display_none = true;
    if (decl.bold) style->bold = true;
    if (decl.italic) style->italic = true;
    if (decl.underline) style->underline = true;
    if (decl.background_image[0]) copy_string(style->background_image, sizeof(style->background_image), decl.background_image);
}

static RenderStyle style_for_element(const char* tag, const char* id, const char* classes,
                                     const char* inline_style, const RenderStyle* inherited) {
    RenderStyle style = {};
    style.color = inherited ? inherited->color : 0x202124;
    style.font_px = inherited ? inherited->font_px : 14;
    style.bold = inherited ? inherited->bold : false;
    style.italic = inherited ? inherited->italic : false;
    style.underline = inherited ? inherited->underline : false;
    if (ascii_equal(tag, "h1")) { style.font_px = 28; style.bold = true; style.margin_top = 14; style.margin_bottom = 8; }
    else if (ascii_equal(tag, "h2")) { style.font_px = 24; style.bold = true; style.margin_top = 12; style.margin_bottom = 7; }
    else if (ascii_equal(tag, "h3")) { style.font_px = 20; style.bold = true; style.margin_top = 10; style.margin_bottom = 6; }
    else if (ascii_equal(tag, "h4")) { style.font_px = 17; style.bold = true; }
    else if (ascii_equal(tag, "h5")) { style.font_px = 15; style.bold = true; }
    else if (ascii_equal(tag, "h6")) { style.font_px = 14; style.bold = true; }
    else if (ascii_equal(tag, "a")) { style.color = 0x0969DA; style.underline = true; }
    else if (ascii_equal(tag, "strong") || ascii_equal(tag, "b")) style.bold = true;
    else if (ascii_equal(tag, "em") || ascii_equal(tag, "i")) style.italic = true;
    else if (ascii_equal(tag, "u")) style.underline = true;
    else if (ascii_equal(tag, "pre") || ascii_equal(tag, "code")) style.preformatted = true;
    for (size_t i = 0; i < g_rule_count; i++) {
        if (selector_matches(g_rules[i].selector, tag, id, classes)) apply_decl(&style, g_rules[i].declarations);
    }
    if (inline_style && inline_style[0]) {
        CssDecl declaration;
        parse_declarations(inline_style, strlen(inline_style), &declaration);
        apply_decl(&style, declaration);
    }
    if (style.font_px < 9) style.font_px = 9;
    if (style.font_px > 34) style.font_px = 34;
    return style;
}

static lv_font_t* choose_font(const cos_lvgl::Fonts& fonts, const RenderStyle& style) {
    if (style.preformatted && fonts.mono_14) return fonts.mono_14;
    if (style.font_px >= 31 && fonts.med_34) return fonts.med_34;
    if (style.font_px >= 25 && fonts.med_28) return fonts.med_28;
    if (style.font_px >= 20 && fonts.med_22) return fonts.med_22;
    if (style.font_px >= 16 && fonts.med_18 && style.bold) return fonts.med_18;
    if (style.font_px >= 16 && fonts.reg_15) return fonts.reg_15;
    if (style.font_px >= 14 && style.bold && fonts.med_15) return fonts.med_15;
    if (style.font_px >= 14 && fonts.reg_14) return fonts.reg_14;
    if (style.bold && fonts.med_13) return fonts.med_13;
    return fonts.reg_12;
}

static void configure_text_label(lv_obj_t* label, const RenderStyle& style,
                                 const cos_lvgl::Fonts& fonts, bool clickable) {
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(label, lv_pct(100));
    lv_obj_set_style_text_font(label, choose_font(fonts, style), 0);
    lv_obj_set_style_text_color(label, lv_color_hex(style.color), 0);
    if (style.align == 1) lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    else if (style.align == 2) lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_RIGHT, 0);
    else if (style.align == 3) lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_AUTO, 0);
    if (clickable) lv_obj_add_flag(label, LV_OBJ_FLAG_CLICKABLE);
}

struct RenderFrame {
    char tag[24];
    RenderStyle style;
    lv_obj_t* previous_block;
    RenderStyle previous_block_style;
    bool hidden;
    bool block;
    bool preformatted;
};

struct Renderer {
    lv_obj_t* root;
    lv_obj_t* block;
    RenderStyle base_style;
    RenderStyle block_style;
    RenderStyle text_style;
    char run[kTextMax];
    size_t run_length;
    char link[kLinkTextMax];
    size_t link_length;
    char link_target[kUrlMax];
    bool in_link;
    bool hidden;
    bool preformatted;
    RenderFrame stack[48];
    size_t depth;
    const cos_lvgl::Fonts* fonts;
    lv_event_cb_t link_callback;
};

static WebImage* image_for_css_value(const char* value) {
    if (!value) return NULL;
    const char* p = strstr(value, "url(");
    if (!p) return NULL;
    p += 4;
    while (*p == ' ' || *p == '\t') p++;
    char quote = 0;
    if (*p == '\'' || *p == '"') quote = *p++;
    char reference[kUrlMax];
    size_t n = 0;
    while (*p && (quote ? *p != quote : *p != ')' && *p != ' ' && *p != '\t')) {
        if (n + 1 < sizeof(reference)) reference[n++] = *p;
        p++;
    }
    reference[n] = '\0';
    if (!n) return NULL;
    return find_image_reference(g_page.document_url, reference);
}

static void start_block(Renderer* r, const RenderStyle& style) {
    if (!r || !r->root) return;
    lv_obj_t* obj = lv_obj_create(r->block ? r->block : r->root);
    lv_obj_set_width(obj, lv_pct(100));
    lv_obj_set_height(obj, LV_SIZE_CONTENT);
    lv_obj_set_style_radius(obj, style.radius ? style.radius : 0, 0);
    lv_obj_set_style_border_width(obj, style.has_background && !style.background_transparent ? 1 : 0, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(0xE2E0EC), 0);
    lv_obj_set_style_bg_opa(obj, style.has_background && !style.background_transparent ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    if (style.has_background && !style.background_transparent) lv_obj_set_style_bg_color(obj, lv_color_hex(style.background), 0);
    WebImage* background = image_for_css_value(style.background_image);
    if (background) lv_obj_set_style_bg_image_src(obj, &background->descriptor, 0);
    lv_obj_set_style_pad_all(obj, style.padding, 0);
    lv_obj_set_style_margin_top(obj, style.margin_top, 0);
    lv_obj_set_style_margin_bottom(obj, style.margin_bottom, 0);
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(obj, 2, 0);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    r->block = obj;
    r->block_style = style;
}

static void flush_run(Renderer* r) {
    if (!r || !r->run_length) return;
    r->run[r->run_length] = '\0';
    lv_obj_t* label = lv_label_create(r->block ? r->block : r->root);
    lv_label_set_text(label, r->run);
    configure_text_label(label, r->text_style, *r->fonts, false);
    if (r->text_style.underline) lv_obj_set_style_text_decor(label, LV_TEXT_DECOR_UNDERLINE, 0);
    r->run_length = 0;
    r->run[0] = '\0';
}

static void free_link_target_cb(lv_event_t* event) {
    void* target = lv_event_get_user_data(event);
    if (target) free(target);
}

static void flush_link(Renderer* r) {
    if (!r) return;
    if (!r->link_length) {
        r->in_link = false;
        r->link_target[0] = '\0';
        return;
    }
    r->link[r->link_length] = '\0';
    RenderStyle style = r->text_style;
    if (!style.color) style.color = 0x0969DA;
    style.underline = true;
    lv_obj_t* label = lv_label_create(r->block ? r->block : r->root);
    lv_label_set_text(label, r->link);
    configure_text_label(label, style, *r->fonts, r->link_target[0] != '\0');
    lv_obj_set_style_text_decor(label, LV_TEXT_DECOR_UNDERLINE, 0);
    if (r->link_target[0] && r->link_callback) {
        size_t n = strlen(r->link_target);
        char* stable_target = (char*)malloc(n + 1);
        if (stable_target) {
            memcpy(stable_target, r->link_target, n + 1);
            lv_obj_add_event_cb(label, r->link_callback, LV_EVENT_CLICKED, stable_target);
            lv_obj_add_event_cb(label, free_link_target_cb, LV_EVENT_DELETE, stable_target);
        }
    }
    r->link_length = 0;
    r->link[0] = '\0';
    r->link_target[0] = '\0';
    r->in_link = false;
}

static void append_text(Renderer* r, const char* text, size_t length) {
    if (!r || !text || length == 0) return;
    char* output = r->in_link ? r->link : r->run;
    size_t* used = r->in_link ? &r->link_length : &r->run_length;
    size_t capacity = r->in_link ? sizeof(r->link) : sizeof(r->run);
    for (size_t i = 0; i < length && *used + 1 < capacity; i++) {
        char c = text[i];
        if (!r->preformatted && (c == '\r' || c == '\n' || c == '\t' || c == ' ' || c == '\f')) {
            if (*used && output[*used - 1] != ' ') output[(*used)++] = ' ';
        } else {
            output[(*used)++] = c;
        }
    }
    output[*used] = '\0';
}

static size_t decode_entity(const char* text, size_t remaining, char* out, size_t out_size) {
    struct Entity { const char* name; const char* value; };
    static const Entity entities[] = {
        {"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""},
        {"&apos;", "'"}, {"&#39;", "'"}, {"&nbsp;", " "}, {"&copy;", "©"},
        {"&reg;", "®"}, {"&trade;", "™"}, {"&mdash;", "—"}, {"&ndash;", "–"},
        {"&hellip;", "…"}, {"&euro;", "€"}, {"&lsquo;", "‘"}, {"&rsquo;", "’"},
        {"&ldquo;", "“"}, {"&rdquo;", "”"}
    };
    if (!text || remaining == 0 || !out || out_size == 0 || text[0] != '&') return 0;
    for (size_t i = 0; i < sizeof(entities) / sizeof(entities[0]); i++) {
        size_t n = strlen(entities[i].name);
        if (n <= remaining && strncmp(text, entities[i].name, n) == 0) {
            size_t v = strlen(entities[i].value);
            if (v >= out_size) v = out_size - 1;
            memcpy(out, entities[i].value, v);
            out[v] = '\0';
            return n;
        }
    }
    if (remaining > 3 && text[1] == '#') {
        size_t p = 2;
        int base = 10;
        if (p < remaining && (text[p] == 'x' || text[p] == 'X')) { base = 16; p++; }
        uint32_t codepoint = 0;
        bool have = false;
        while (p < remaining && text[p] != ';') {
            char c = lower_ascii(text[p]);
            int digit = c >= '0' && c <= '9' ? c - '0' : (base == 16 && c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1);
            if (digit < 0 || digit >= base) return 0;
            codepoint = codepoint * (uint32_t)base + (uint32_t)digit;
            have = true;
            p++;
        }
        if (have && p < remaining && text[p] == ';') {
            size_t n = 0;
            if (codepoint < 0x80) { if (out_size < 2) return 0; out[n++] = (char)codepoint; }
            else if (codepoint < 0x800) { if (out_size < 3) return 0; out[n++] = (char)(0xC0 | (codepoint >> 6)); out[n++] = (char)(0x80 | (codepoint & 63)); }
            else if (codepoint < 0x10000) { if (out_size < 4) return 0; out[n++] = (char)(0xE0 | (codepoint >> 12)); out[n++] = (char)(0x80 | ((codepoint >> 6) & 63)); out[n++] = (char)(0x80 | (codepoint & 63)); }
            else if (codepoint <= 0x10FFFF) { if (out_size < 5) return 0; out[n++] = (char)(0xF0 | (codepoint >> 18)); out[n++] = (char)(0x80 | ((codepoint >> 12) & 63)); out[n++] = (char)(0x80 | ((codepoint >> 6) & 63)); out[n++] = (char)(0x80 | (codepoint & 63)); }
            out[n] = '\0';
            return p + 1;
        }
    }
    return 0;
}

static void render_image(Renderer* r, const char* reference, const char* alt) {
    if (!r || !reference || !reference[0]) return;
    flush_run(r);
    flush_link(r);
    WebImage* image = find_image_reference(g_page.document_url, reference);
    if (!image) {
        if (alt && alt[0]) append_text(r, alt, strlen(alt));
        return;
    }
    lv_obj_t* img = lv_image_create(r->block ? r->block : r->root);
    lv_image_set_src(img, &image->descriptor);
    lv_image_set_inner_align(img, LV_IMAGE_ALIGN_CONTAIN);
    int32_t width = lv_obj_get_width(r->block ? r->block : r->root);
    if (width <= 0) width = 640;
    if (width > 36) width -= 32;
    int32_t height = image->height;
    if (height > 360) height = 360;
    lv_obj_set_size(img, width, height);
    lv_obj_set_style_radius(img, 8, 0);
    lv_obj_set_style_bg_opa(img, LV_OPA_TRANSP, 0);
}

static void render_hr(Renderer* r) {
    flush_run(r); flush_link(r);
    lv_obj_t* line = lv_obj_create(r->block ? r->block : r->root);
    lv_obj_set_size(line, lv_pct(100), 2);
    lv_obj_set_style_bg_color(line, lv_color_hex(0xD0D7DE), 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(line, 0, 0);
    lv_obj_set_style_margin_ver(line, 8, 0);
}

static void render_html_document(lv_obj_t* parent, bool dark, const cos_lvgl::Fonts& fonts,
                                 lv_event_cb_t link_callback) {
    (void)dark;
    parse_stylesheet();
    RenderStyle default_style = {};
    default_style.color = 0x202124;
    default_style.font_px = 14;
    RenderStyle body_style = style_for_element("body", "", "", "", &default_style);

    /* A web document uses browser defaults (white canvas, dark text) unless
     * the document's own CSS supplies a body background. */
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(parent, lv_color_hex(body_style.has_background && !body_style.background_transparent
                                                   ? body_style.background : 0xFFFFFF), 0);
    WebImage* body_background = image_for_css_value(body_style.background_image);
    lv_obj_set_style_bg_image_src(parent, body_background ? &body_background->descriptor : NULL, 0);

    lv_obj_t* root = lv_obj_create(parent);
    lv_obj_set_width(root, lv_pct(100));
    lv_obj_set_height(root, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(root, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_set_style_pad_hor(root, 18, 0);
    lv_obj_set_style_pad_ver(root, 14, 0);
    lv_obj_set_style_pad_row(root, 5, 0);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);

    Renderer renderer = {};
    renderer.root = root;
    renderer.fonts = &fonts;
    renderer.link_callback = link_callback;
    renderer.base_style = body_style;
    renderer.block_style = body_style;
    renderer.text_style = body_style;

    for (size_t pos = 0; pos < g_page.html_length;) {
        if (g_page.html[pos] == '<') {
            size_t special_end = skip_special_markup(g_page.html, g_page.html_length, pos);
            if (special_end > pos) { pos = special_end; continue; }
            HtmlTag tag;
            if (!parse_tag(g_page.html, g_page.html_length, pos, &tag)) {
                append_text(&renderer, g_page.html + pos, 1);
                pos++;
                continue;
            }
            size_t end = (size_t)(tag.end - g_page.html);
            if (tag.closing) {
                if (renderer.in_link && ascii_equal(tag.name, "a")) flush_link(&renderer);
                flush_run(&renderer);
                int match = -1;
                for (int i = (int)renderer.depth - 1; i >= 0; i--) {
                    if (ascii_equal(renderer.stack[i].tag, tag.name)) { match = i; break; }
                }
                if (match >= 0) {
                    while ((int)renderer.depth - 1 >= match) {
                        RenderFrame frame = renderer.stack[renderer.depth - 1];
                        renderer.depth--;
                        if (frame.block) {
                            flush_run(&renderer);
                            if (renderer.in_link) flush_link(&renderer);
                            renderer.block = frame.previous_block;
                            renderer.block_style = frame.previous_block_style;
                        }
                        if (renderer.in_link && ascii_equal(frame.tag, "a")) flush_link(&renderer);
                        renderer.hidden = renderer.depth ? renderer.stack[renderer.depth - 1].hidden : false;
                        renderer.preformatted = renderer.depth ? renderer.stack[renderer.depth - 1].preformatted : false;
                        renderer.text_style = renderer.depth ? renderer.stack[renderer.depth - 1].style : renderer.base_style;
                    }
                }
                pos = end + 1;
                continue;
            }

            char id[96] = {0}, classes[160] = {0}, inline_style[256] = {0};
            char src[kUrlMax] = {0}, alt[256] = {0}, href[kUrlMax] = {0};
            get_attribute(tag, "id", id, sizeof(id));
            get_attribute(tag, "class", classes, sizeof(classes));
            get_attribute(tag, "style", inline_style, sizeof(inline_style));
            get_attribute(tag, "src", src, sizeof(src));
            get_attribute(tag, "alt", alt, sizeof(alt));
            get_attribute(tag, "href", href, sizeof(href));

            RenderStyle inherited = renderer.depth ? renderer.stack[renderer.depth - 1].style : body_style;
            RenderStyle style = style_for_element(tag.name, id, classes, inline_style, &inherited);
            style.preformatted = inherited.preformatted || ascii_equal(tag.name, "pre") || ascii_equal(tag.name, "code");
            bool hidden = renderer.hidden || tag_is_hidden(tag.name) || style.display_none;
            bool block = tag_is_block(tag.name);
            flush_run(&renderer);

            bool can_push = !tag.self_closing && !tag_is_void(tag.name) &&
                            renderer.depth < sizeof(renderer.stack) / sizeof(renderer.stack[0]);
            RenderFrame* frame = can_push ? &renderer.stack[renderer.depth++] : NULL;
            if (frame) {
                memset(frame, 0, sizeof(*frame));
                copy_string(frame->tag, sizeof(frame->tag), tag.name);
                frame->style = style;
                frame->hidden = hidden;
                frame->preformatted = style.preformatted;
            }

            if (block && !hidden && frame) {
                if (renderer.in_link) flush_link(&renderer);
                frame->previous_block = renderer.block;
                frame->previous_block_style = renderer.block_style;
                frame->block = true;
                start_block(&renderer, style);
            }

            if (ascii_equal(tag.name, "hr") && !hidden) render_hr(&renderer);
            if (ascii_equal(tag.name, "br") && !hidden) {
                char newline = '\n';
                if (renderer.in_link) {
                    if (renderer.link_length + 1 < sizeof(renderer.link)) {
                        renderer.link[renderer.link_length++] = newline;
                        renderer.link[renderer.link_length] = '\0';
                    }
                } else if (renderer.run_length + 1 < sizeof(renderer.run)) {
                    renderer.run[renderer.run_length++] = newline;
                    renderer.run[renderer.run_length] = '\0';
                }
            }
            if (ascii_equal(tag.name, "img") && !hidden) render_image(&renderer, src, alt);
            if (ascii_equal(tag.name, "a") && !hidden && href[0]) {
                if (renderer.in_link) flush_link(&renderer);
                renderer.in_link = true;
                renderer.link_length = 0;
                renderer.link[0] = '\0';
                renderer.link_target[0] = '\0';
                char resolved[kUrlMax];
                if (resolve_url(g_page.document_url, href, resolved, sizeof(resolved)))
                    copy_string(renderer.link_target, sizeof(renderer.link_target), resolved);
            }

            renderer.hidden = hidden;
            renderer.preformatted = style.preformatted;
            renderer.text_style = style;
            pos = end + 1;
            continue;
        }

        if (renderer.hidden) { pos++; continue; }
        if (g_page.html[pos] == '&') {
            char decoded[8];
            size_t consumed = decode_entity(g_page.html + pos, g_page.html_length - pos, decoded, sizeof(decoded));
            if (consumed) {
                append_text(&renderer, decoded, strlen(decoded));
                pos += consumed;
                continue;
            }
        }
        append_text(&renderer, g_page.html + pos, 1);
        pos++;
    }
    flush_run(&renderer);
    flush_link(&renderer);
}

void render(lv_obj_t* parent, bool dark, const cos_lvgl::Fonts& fonts,
            lv_event_cb_t link_callback) {
    if (!parent || !g_page.has_document) return;
    if (g_page.direct_image && g_page.image_count) {
        WebImage& image = g_page.images[0];
        lv_obj_t* obj = lv_image_create(parent);
        lv_image_set_src(obj, &image.descriptor);
        lv_image_set_inner_align(obj, LV_IMAGE_ALIGN_CONTAIN);
        lv_obj_set_size(obj, lv_pct(100), lv_pct(100));
        return;
    }
    render_html_document(parent, dark, fonts, link_callback);
}

} // namespace cos_web
