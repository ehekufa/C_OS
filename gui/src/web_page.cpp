#include "web_page.hpp"
#include "web_js.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "stdio.h"

namespace cos_web {

static const size_t kHtmlMax = 96U * 1024U;
static const size_t kAssetMax = 24;
static const size_t kUrlMax = 1024;
static const size_t kTextMax = 8192;

struct AssetTask {
    enum Kind { Script } kind;
    char url[kUrlMax];
};

struct WebLink {
    char text[96];
    char url[kUrlMax];
    size_t text_start;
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
    char text[kTextMax + 1];
    size_t text_length;
    char console[2048];
    AssetTask tasks[kAssetMax];
    size_t task_count;
    size_t next_task;
    size_t current_task;
    WebLink links[COS_WEB_MAX_LINKS];
    size_t link_count;
    uint32_t expected_generation;
    LoadPhase phase;
    bool has_document;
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
        if (ascii_equal(g_page.tasks[i].url, url)) return true;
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

        char src[kUrlMax];
        char type[128];
        get_attribute(tag, "src", src, sizeof(src));
        get_attribute(tag, "type", type, sizeof(type));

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
            i = close ? (size_t)(close - html) + 8 : end + 1;
            continue;
        }
        if (ascii_equal(tag.name, "script")) {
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

static void build_plain_text();

void begin(const char* url) {
    web_js_end();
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
            copy_string(g_page.title, sizeof(g_page.title), "Image response");
            copy_string(g_page.text, sizeof(g_page.text),
                        "This lightweight browser displays document text; image decoding is not enabled.");
            g_page.text_length = strlen(g_page.text);
            g_page.phase = PageReady;
            copy_string(g_page.status, sizeof(g_page.status), "Image bytes received (not rendered)");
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
        build_plain_text();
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
    if (success && body && task.kind == AssetTask::Script) {
        if (body_length <= 8192 && body_length && web_js_execute(body, body_length)) {
            size_t old_length = g_page.html_length;
            inject_script_output();
            if (g_page.html_length > old_length) {
                scan_markup(g_page.html + old_length, g_page.html_length - old_length,
                            g_page.document_url, false);
            }
            copy_console();
            set_page_title_from_html();
            build_plain_text();
        } else {
            g_page.js_failed = true;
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

    /* External scripts are fetched sequentially by the single-PCB client. */
    g_page.current_task = g_page.next_task;
    copy_string(out, out_size, g_page.tasks[g_page.current_task].url);
    g_page.phase = AssetPending;
    snprintf(g_page.status, sizeof(g_page.status), "Loading resource %u/%u",
             (unsigned)(g_page.current_task + 1), (unsigned)g_page.task_count);
    return true;
}

static void append_raw_text(const char* bytes, size_t length) {
    if (!bytes) return;
    for (size_t i = 0; i < length && g_page.text_length < kTextMax; ++i) {
        unsigned char c = (unsigned char)bytes[i];
        if (c == '\r' || c == '\n' || c == '\t' || c == ' ') {
            if (g_page.text_length && g_page.text[g_page.text_length - 1] != ' ' &&
                g_page.text[g_page.text_length - 1] != '\n') {
                g_page.text[g_page.text_length++] = ' ';
            }
            continue;
        }
        if (c == 0) continue;
        g_page.text[g_page.text_length++] = (char)c;
    }
    g_page.text[g_page.text_length] = '\0';
}

static void append_line_break(void) {
    while (g_page.text_length && g_page.text[g_page.text_length - 1] == ' ')
        g_page.text[--g_page.text_length] = '\0';
    if (g_page.text_length && g_page.text[g_page.text_length - 1] != '\n' &&
        g_page.text_length < kTextMax) {
        g_page.text[g_page.text_length++] = '\n';
        g_page.text[g_page.text_length] = '\0';
    }
}

static size_t decode_text_entity(const char* source, size_t remaining, char out[8]) {
    struct Entity { const char* name; const char* value; };
    static const Entity entities[] = {
        {"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""},
        {"&apos;", "'"}, {"&#39;", "'"}, {"&nbsp;", " "}, {"&copy;", "(c)"},
        {"&reg;", "(R)"}, {"&trade;", "TM"}, {"&mdash;", "-"}, {"&ndash;", "-"},
        {"&hellip;", "..."}
    };
    if (!source || remaining < 3 || source[0] != '&') return 0;
    for (size_t i = 0; i < sizeof(entities) / sizeof(entities[0]); ++i) {
        size_t n = strlen(entities[i].name);
        if (n <= remaining && memcmp(source, entities[i].name, n) == 0) {
            size_t count = strlen(entities[i].value);
            memcpy(out, entities[i].value, count);
            out[count] = '\0';
            return n;
        }
    }
    if (source[1] != '#') return 0;
    size_t pos = 2;
    int base = 10;
    if (pos < remaining && (source[pos] == 'x' || source[pos] == 'X')) { base = 16; ++pos; }
    uint32_t cp = 0;
    bool any = false;
    while (pos < remaining && source[pos] != ';') {
        char c = lower_ascii(source[pos]);
        int digit = c >= '0' && c <= '9' ? c - '0' :
                    (base == 16 && c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1);
        if (digit < 0 || digit >= base || cp > 0x10FFFFU / (uint32_t)base) return 0;
        cp = cp * (uint32_t)base + (uint32_t)digit;
        any = true;
        ++pos;
    }
    if (!any || pos >= remaining || source[pos] != ';' || cp == 0 || cp > 0x10FFFFU ||
        (cp >= 0xD800U && cp <= 0xDFFFU)) return 0;
    size_t used = 0;
    if (cp < 0x80U) out[used++] = (char)cp;
    else if (cp < 0x800U) {
        out[used++] = (char)(0xC0U | (cp >> 6));
        out[used++] = (char)(0x80U | (cp & 0x3FU));
    } else if (cp < 0x10000U) {
        out[used++] = (char)(0xE0U | (cp >> 12));
        out[used++] = (char)(0x80U | ((cp >> 6) & 0x3FU));
        out[used++] = (char)(0x80U | (cp & 0x3FU));
    } else {
        out[used++] = (char)(0xF0U | (cp >> 18));
        out[used++] = (char)(0x80U | ((cp >> 12) & 0x3FU));
        out[used++] = (char)(0x80U | ((cp >> 6) & 0x3FU));
        out[used++] = (char)(0x80U | (cp & 0x3FU));
    }
    out[used] = '\0';
    return pos + 1;
}

static void finish_link(int index) {
    if (index < 0 || index >= (int)g_page.link_count) return;
    WebLink& link = g_page.links[index];
    size_t begin = link.text_start;
    size_t end = g_page.text_length;
    while (begin < end && g_page.text[begin] == ' ') ++begin;
    while (end > begin && (g_page.text[end - 1] == ' ' || g_page.text[end - 1] == '\n')) --end;
    size_t count = end - begin;
    if (count >= sizeof(link.text)) count = sizeof(link.text) - 1;
    if (count) memcpy(link.text, g_page.text + begin, count);
    link.text[count] = '\0';
    if (!link.text[0]) copy_string(link.text, sizeof(link.text), link.url);
}

static void build_plain_text(void) {
    g_page.text_length = 0;
    g_page.text[0] = '\0';
    g_page.link_count = 0;
    int hidden_depth = 0;
    char hidden_stack[12][24];
    int active_link = -1;
    for (size_t pos = 0; pos < g_page.html_length;) {
        if (g_page.html[pos] == '<') {
            size_t special_end = skip_special_markup(g_page.html, g_page.html_length, pos);
            if (special_end > pos) { pos = special_end; continue; }
            HtmlTag tag;
            if (!parse_tag(g_page.html, g_page.html_length, pos, &tag)) {
                append_raw_text(g_page.html + pos, 1);
                ++pos;
                continue;
            }
            size_t next = (size_t)(tag.end - g_page.html) + 1;
            if (tag.closing) {
                if (hidden_depth > 0) {
                    if (ascii_equal(tag.name, hidden_stack[hidden_depth - 1])) --hidden_depth;
                    pos = next;
                    continue;
                }
                if (ascii_equal(tag.name, "a") && active_link >= 0) {
                    finish_link(active_link);
                    active_link = -1;
                }
                if (tag_is_block(tag.name)) append_line_break();
                pos = next;
                continue;
            }
            if (hidden_depth > 0) {
                if (tag_is_hidden(tag.name) && !tag.self_closing && hidden_depth < 12)
                    copy_string(hidden_stack[hidden_depth++], sizeof(hidden_stack[0]), tag.name);
                pos = next;
                continue;
            }
            if (tag_is_hidden(tag.name)) {
                if (!tag.self_closing && hidden_depth < 12)
                    copy_string(hidden_stack[hidden_depth++], sizeof(hidden_stack[0]), tag.name);
                pos = next;
                continue;
            }
            if (tag_is_block(tag.name)) append_line_break();
            if (ascii_equal(tag.name, "br") || ascii_equal(tag.name, "hr")) append_line_break();
            if (ascii_equal(tag.name, "li")) append_raw_text("• ", 4);
            if (ascii_equal(tag.name, "a") && g_page.link_count < COS_WEB_MAX_LINKS) {
                char reference[kUrlMax];
                char absolute[kUrlMax];
                if (get_attribute(tag, "href", reference, sizeof(reference)) && reference[0] &&
                    resolve_url(g_page.document_url, reference, absolute, sizeof(absolute))) {
                    size_t index = g_page.link_count++;
                    WebLink& link = g_page.links[index];
                    memset(&link, 0, sizeof(link));
                    copy_string(link.url, sizeof(link.url), absolute);
                    link.text_start = g_page.text_length;
                    active_link = (int)index;
                }
            } else if (ascii_equal(tag.name, "img")) {
                char alt[128];
                if (get_attribute(tag, "alt", alt, sizeof(alt)) && alt[0]) {
                    append_raw_text("[", 1);
                    append_raw_text(alt, strlen(alt));
                    append_raw_text("]", 1);
                }
            }
            pos = next;
            continue;
        }
        if (g_page.html[pos] == '&') {
            char decoded[8];
            size_t consumed = decode_text_entity(g_page.html + pos,
                                                  g_page.html_length - pos, decoded);
            if (consumed) {
                append_raw_text(decoded, strlen(decoded));
                pos += consumed;
                continue;
            }
        }
        append_raw_text(g_page.html + pos, 1);
        ++pos;
    }
    finish_link(active_link);
    while (g_page.text_length &&
           (g_page.text[g_page.text_length - 1] == ' ' || g_page.text[g_page.text_length - 1] == '\n'))
        g_page.text[--g_page.text_length] = '\0';
    if (!g_page.text[0]) {
        copy_string(g_page.text, sizeof(g_page.text), "The page contains no readable text.");
        g_page.text_length = strlen(g_page.text);
    }
}

bool has_document() { return g_page.has_document; }
bool is_loading() { return g_page.phase == MainPending || g_page.phase == AssetsReady || g_page.phase == AssetPending; }
const char* title() { return g_page.title[0] ? g_page.title : "Web page"; }
const char* base_url() { return g_page.document_url; }
const char* document_text() { return g_page.text; }
int link_count() { return (int)g_page.link_count; }
const char* link_text(int index) {
    return index >= 0 && index < (int)g_page.link_count ? g_page.links[index].text : "";
}
const char* link_url(int index) {
    return index >= 0 && index < (int)g_page.link_count ? g_page.links[index].url : "";
}
const char* console_text() { return g_page.console; }
const char* status_text() { return g_page.status[0] ? g_page.status : "Ready"; }

} // namespace cos_web
