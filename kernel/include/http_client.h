#ifndef COS_HTTP_CLIENT_H
#define COS_HTTP_CLIENT_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    HTTP_CLIENT_IDLE = 0,
    HTTP_CLIENT_WAIT_NETWORK,
    HTTP_CLIENT_RESOLVING,
    HTTP_CLIENT_CONNECTING,
    HTTP_CLIENT_RECEIVING,
    HTTP_CLIENT_COMPLETE,
    HTTP_CLIENT_REDIRECT,
    HTTP_CLIENT_HTTPS_UNSUPPORTED, /* Kept for callers built against the old API. */
    HTTP_CLIENT_ERROR
} http_client_state_t;

bool http_client_start(const char* url);
void http_client_cancel(void);
void http_client_poll(void);
http_client_state_t http_client_state(void);
uint32_t http_client_generation(void);
int http_client_response_code(void);
const char* http_client_state_text(void);
const char* http_client_response_body(size_t* length);
const char* http_client_content_type(void);
const char* http_client_current_url(void);
bool http_client_response_truncated(void);
bool http_client_is_secure(void);
const char* http_client_redirect_target(void);

#ifdef __cplusplus
}
#endif

#endif
