#ifndef COS_WEB_JS_H
#define COS_WEB_JS_H

#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void web_js_begin(void);
void web_js_end(void);
bool web_js_execute(const char* source, size_t length);
const char* web_js_written_html(void);
void web_js_clear_written_html(void);
const char* web_js_console_text(void);
const char* web_js_document_title(void);

#ifdef __cplusplus
}
#endif

#endif /* COS_WEB_JS_H */
