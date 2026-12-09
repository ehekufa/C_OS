#include "web_js.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "mjs_core.h"
#include "mjs_exec.h"
#include "mjs_object.h"
#include "mjs_primitive.h"
#include "mjs_string.h"

#define WEB_JS_WRITE_MAX   8192
#define WEB_JS_CONSOLE_MAX 2048
#define WEB_JS_STRING_MAX  512
#define WEB_JS_STEP_BUDGET 50000

static struct mjs* g_vm;
static mjs_val_t g_document;
static char g_written[WEB_JS_WRITE_MAX];
static size_t g_written_len;
static char g_console[WEB_JS_CONSOLE_MAX];
static size_t g_console_len;
static char g_title[WEB_JS_STRING_MAX];
static char g_source[8193];

static void append_limited(char* output, size_t capacity, size_t* length,
                           const char* text, size_t text_length) {
    if (!output || !length || !text || capacity == 0 || *length >= capacity - 1) return;
    size_t available = capacity - 1 - *length;
    if (text_length > available) text_length = available;
    if (text_length) memcpy(output + *length, text, text_length);
    *length += text_length;
    output[*length] = '\0';
}

static size_t value_to_text(struct mjs* vm, mjs_val_t value, char* out, size_t capacity) {
    if (!out || capacity == 0) return 0;
    out[0] = '\0';
    if (mjs_is_string(value)) {
        size_t length = 0;
        const char* string = mjs_get_string(vm, &value, &length);
        if (string) {
            if (length >= capacity) length = capacity - 1;
            memcpy(out, string, length);
            out[length] = '\0';
            return length;
        }
    } else if (mjs_is_number(value)) {
        int count = snprintf(out, capacity, "%g", mjs_get_double(vm, value));
        if (count <= 0) return 0;
        return (size_t)count < capacity ? (size_t)count : capacity - 1;
    } else if (mjs_is_boolean(value)) {
        const char* boolean_text = mjs_get_bool(vm, value) ? "true" : "false";
        size_t length = strlen(boolean_text);
        if (length >= capacity) length = capacity - 1;
        memcpy(out, boolean_text, length);
        out[length] = '\0';
        return length;
    } else if (mjs_is_null(value)) {
        if (capacity > 4) memcpy(out, "null", 5);
        return 4;
    }
    return 0;
}

static void js_document_write(struct mjs* vm) {
    int count = mjs_nargs(vm);
    for (int i = 0; i < count && i < 16; i++) {
        char value[WEB_JS_STRING_MAX];
        size_t length = value_to_text(vm, mjs_arg(vm, i), value, sizeof(value));
        append_limited(g_written, sizeof(g_written), &g_written_len, value, length);
    }
    mjs_return(vm, MJS_UNDEFINED);
}

static void js_document_writeln(struct mjs* vm) {
    js_document_write(vm);
    append_limited(g_written, sizeof(g_written), &g_written_len, "\n", 1);
}

static void js_console_log(struct mjs* vm) {
    int count = mjs_nargs(vm);
    for (int i = 0; i < count && i < 8; i++) {
        char value[WEB_JS_STRING_MAX];
        size_t length = value_to_text(vm, mjs_arg(vm, i), value, sizeof(value));
        if (i != 0) append_limited(g_console, sizeof(g_console), &g_console_len, " ", 1);
        append_limited(g_console, sizeof(g_console), &g_console_len, value, length);
    }
    append_limited(g_console, sizeof(g_console), &g_console_len, "\n", 1);
    mjs_return(vm, MJS_UNDEFINED);
}

static void js_alert(struct mjs* vm) {
    js_console_log(vm);
}

static void set_function(struct mjs* vm, mjs_val_t object, const char* name,
                         mjs_func_ptr_t function) {
    (void)mjs_set(vm, object, name, (size_t)~0,
                  mjs_mk_foreign_func(vm, function));
}

void web_js_end(void) {
    if (g_vm) mjs_destroy(g_vm);
    g_vm = NULL;
    g_document = MJS_UNDEFINED;
    g_written_len = 0;
    g_console_len = 0;
    g_title[0] = '\0';
    g_written[0] = '\0';
    g_console[0] = '\0';
}

void web_js_begin(void) {
    web_js_end();
    g_vm = mjs_create();
    if (!g_vm) return;

    mjs_val_t global = mjs_get_global(g_vm);
    /* These built-ins either access host resources or expose native handles.
     * A web page is untrusted: keep script execution in a restricted VM. */
    static const char* blocked[] = {
        "load", "ffi", "ffi_cb_free", "mkstr", "getMJS", "die", "gc", "s2o", "print"
    };
    for (size_t i = 0; i < sizeof(blocked) / sizeof(blocked[0]); i++) {
        (void)mjs_del(g_vm, global, blocked[i], (size_t)~0);
    }

    g_document = mjs_mk_object(g_vm);
    set_function(g_vm, g_document, "write", (mjs_func_ptr_t)js_document_write);
    set_function(g_vm, g_document, "writeln", (mjs_func_ptr_t)js_document_writeln);
    (void)mjs_set(g_vm, g_document, "title", (size_t)~0,
                  mjs_mk_string(g_vm, "", 0, 1));
    (void)mjs_set(g_vm, global, "document", (size_t)~0, g_document);

    mjs_val_t console = mjs_mk_object(g_vm);
    set_function(g_vm, console, "log", (mjs_func_ptr_t)js_console_log);
    set_function(g_vm, console, "warn", (mjs_func_ptr_t)js_console_log);
    set_function(g_vm, console, "error", (mjs_func_ptr_t)js_console_log);
    (void)mjs_set(g_vm, global, "console", (size_t)~0, console);
    set_function(g_vm, global, "alert", (mjs_func_ptr_t)js_alert);
}

bool web_js_execute(const char* source, size_t length) {
    if (!g_vm || !source || length == 0 || length > 8192 ||
        memchr(source, '\0', length) != NULL) return false;
    memcpy(g_source, source, length);
    g_source[length] = '\0';
    mjs_val_t result = MJS_UNDEFINED;
    g_vm->instruction_budget = WEB_JS_STEP_BUDGET;
    return mjs_exec(g_vm, g_source, &result) == MJS_OK;
}

const char* web_js_written_html(void) {
    return g_written;
}

void web_js_clear_written_html(void) {
    g_written_len = 0;
    g_written[0] = '\0';
}

const char* web_js_console_text(void) {
    return g_console;
}

const char* web_js_document_title(void) {
    if (!g_vm || !mjs_is_object(g_document)) return g_title;
    mjs_val_t title = mjs_get(g_vm, g_document, "title", (size_t)~0);
    size_t length = 0;
    const char* text = mjs_get_string(g_vm, &title, &length);
    if (!text) return g_title;
    if (length >= sizeof(g_title)) length = sizeof(g_title) - 1;
    memcpy(g_title, text, length);
    g_title[length] = '\0';
    return g_title;
}
