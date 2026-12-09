#include "http_client.h"
#include "network.h"
#include "stdio.h"
#include "string.h"

#include "lwip/altcp.h"
#include "lwip/altcp_tcp.h"
#include "lwip/altcp_tls.h"
#include "lwip/dns.h"
#include "lwip/ip_addr.h"

#include "mbedtls/ssl.h"

#define HTTP_URL_MAX       1024
#define HTTP_HOST_MAX      128
#define HTTP_AUTH_MAX      160
#define HTTP_PATH_MAX      768
#define HTTP_REPLY_MAX     (128U * 1024U)
#define HTTP_BODY_MAX      (96U * 1024U)
#define HTTP_REQUEST_MAX   2048
#define HTTP_REDIRECT_MAX  8

struct http_request {
    http_client_state_t state;
    uint32_t generation;
    uint32_t poll_count;
    uint16_t port;
    int response_code;
    bool secure;
    bool truncated;
    uint8_t redirect_count;
    struct altcp_pcb* pcb;
    size_t response_length;
    size_t body_length;
    char url[HTTP_URL_MAX];
    char host[HTTP_HOST_MAX];
    char authority[HTTP_AUTH_MAX];
    char path[HTTP_PATH_MAX];
    char response[HTTP_REPLY_MAX + 1];
    char body[HTTP_BODY_MAX + 1];
    char redirect[HTTP_URL_MAX];
    char content_type[96];
    char message[128];
};

static struct http_request g_http;
static struct altcp_tls_config* g_tls_config;
static bool g_tls_config_failed;

extern const unsigned char cos_ca_bundle[];
extern const uint32_t cos_ca_bundle_size;

static char lower_ascii(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c + ('a' - 'A')) : c;
}

static bool starts_with_case(const char* text, const char* prefix) {
    if (!text || !prefix) return false;
    while (*prefix) {
        if (lower_ascii(*text++) != lower_ascii(*prefix++)) return false;
    }
    return true;
}

static bool header_name_equals(const char* line, size_t length, const char* name) {
    size_t n = strlen(name);
    if (length < n) return false;
    for (size_t i = 0; i < n; i++) {
        if (lower_ascii(line[i]) != lower_ascii(name[i])) return false;
    }
    return length == n || line[n] == ':';
}

static bool header_value_has_token(const char* value, size_t length, const char* token) {
    size_t token_len = strlen(token);
    for (size_t i = 0; i + token_len <= length; i++) {
        size_t j = 0;
        while (j < token_len && lower_ascii(value[i + j]) == lower_ascii(token[j])) j++;
        if (j == token_len) return true;
    }
    return false;
}

static void set_error(const char* message) {
    g_http.state = HTTP_CLIENT_ERROR;
    if (!message) message = "Request failed";
    strncpy(g_http.message, message, sizeof(g_http.message) - 1);
    g_http.message[sizeof(g_http.message) - 1] = '\0';
}

static void abort_current_connection(void) {
    struct altcp_pcb* pcb = g_http.pcb;
    g_http.pcb = NULL;
    if (!pcb) return;

    altcp_arg(pcb, NULL);
    altcp_recv(pcb, NULL);
    altcp_sent(pcb, NULL);
    altcp_poll(pcb, NULL, 0);
    altcp_err(pcb, NULL);
    altcp_abort(pcb);
}

static bool ensure_tls_config(void) {
    if (g_tls_config) return true;
    if (g_tls_config_failed) return false;
    if (cos_ca_bundle_size == 0) {
        g_tls_config_failed = true;
        return false;
    }

    /* Mbed TLS 2.x expects the terminating NUL to be included for PEM input. */
    g_tls_config = altcp_tls_create_config_client(cos_ca_bundle,
                                                   (size_t)cos_ca_bundle_size + 1);
    if (!g_tls_config) {
        g_tls_config_failed = true;
        return false;
    }
    return true;
}

static bool parse_http_url(const char* url) {
    if (!url) return false;
    size_t scheme_len;
    if (starts_with_case(url, "http://")) {
        g_http.secure = false;
        g_http.port = 80;
        scheme_len = 7;
    } else if (starts_with_case(url, "https://")) {
        g_http.secure = true;
        g_http.port = 443;
        scheme_len = 8;
    } else {
        return false;
    }

    const char* authority_start = url + scheme_len;
    const char* authority_end = authority_start;
    while (*authority_end && *authority_end != '/' && *authority_end != '?' && *authority_end != '#') {
        authority_end++;
    }
    size_t authority_length = (size_t)(authority_end - authority_start);
    if (authority_length == 0 || authority_length >= sizeof(g_http.authority)) return false;
    if (memchr(authority_start, '@', authority_length) != NULL) return false;

    memcpy(g_http.authority, authority_start, authority_length);
    g_http.authority[authority_length] = '\0';

    const char* port_sep = NULL;
    for (size_t i = 0; i < authority_length; i++) {
        char c = authority_start[i];
        if (c == ':') {
            if (port_sep) return false; /* IPv6 literals are not supported by this IPv4 port. */
            port_sep = authority_start + i;
        } else if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                     (c >= '0' && c <= '9') || c == '-' || c == '.')) {
            return false;
        }
    }

    size_t host_length = port_sep ? (size_t)(port_sep - authority_start) : authority_length;
    if (host_length == 0 || host_length >= sizeof(g_http.host)) return false;
    for (size_t i = 0; i < host_length; i++) g_http.host[i] = lower_ascii(authority_start[i]);
    g_http.host[host_length] = '\0';

    if (port_sep) {
        const char* p = port_sep + 1;
        if (p >= authority_end) return false;
        uint32_t port = 0;
        while (p < authority_end) {
            if (*p < '0' || *p > '9') return false;
            port = port * 10U + (uint32_t)(*p - '0');
            if (port > 65535U) return false;
            p++;
        }
        if (port == 0) return false;
        g_http.port = (uint16_t)port;
    }

    const char* path_start = authority_end;
    if (*path_start == '#') path_start = "";
    if (*path_start == '\0') {
        strcpy(g_http.path, "/");
    } else if (*path_start == '?') {
        size_t query_length = strcspn(path_start, "#");
        if (query_length + 1 >= sizeof(g_http.path)) return false;
        g_http.path[0] = '/';
        memcpy(g_http.path + 1, path_start, query_length);
        g_http.path[query_length + 1] = '\0';
    } else {
        size_t path_length = strcspn(path_start, "#");
        if (path_length >= sizeof(g_http.path)) return false;
        memcpy(g_http.path, path_start, path_length);
        g_http.path[path_length] = '\0';
    }

    for (size_t i = 0; g_http.path[i]; i++) {
        if (g_http.path[i] == '\r' || g_http.path[i] == '\n') return false;
    }
    return true;
}

static const char* find_query_or_fragment(const char* text) {
    if (!text) return NULL;
    while (*text && *text != '?' && *text != '#') text++;
    return *text ? text : NULL;
}

static bool append_url_part(char* out, size_t out_size, size_t* used,
                            const char* part, size_t length) {
    if (*used + length >= out_size) return false;
    memcpy(out + *used, part, length);
    *used += length;
    out[*used] = '\0';
    return true;
}

static bool resolve_reference(const char* base, const char* reference,
                              char* out, size_t out_size) {
    if (!base || !reference || !out || out_size == 0) return false;
    out[0] = '\0';
    while (*reference == ' ' || *reference == '\t' || *reference == '\r' || *reference == '\n') reference++;
    size_t ref_len = strlen(reference);
    while (ref_len && (reference[ref_len - 1] == ' ' || reference[ref_len - 1] == '\t' ||
                       reference[ref_len - 1] == '\r' || reference[ref_len - 1] == '\n')) ref_len--;
    if (ref_len == 0) return false;

    if (starts_with_case(reference, "http://") || starts_with_case(reference, "https://")) {
        if (ref_len >= out_size) return false;
        memcpy(out, reference, ref_len);
        out[ref_len] = '\0';
        return true;
    }

    const char* scheme_end = strstr(base, "://");
    if (!scheme_end) return false;
    size_t scheme_and_sep = (size_t)(scheme_end - base) + 3;
    const char* authority_end = base + scheme_and_sep;
    while (*authority_end && *authority_end != '/' && *authority_end != '?' && *authority_end != '#') authority_end++;
    size_t origin_len = (size_t)(authority_end - base);
    size_t used = 0;
    if (reference[0] == '/' && reference[1] == '/') {
        size_t scheme_len = (size_t)(scheme_end - base);
        if (!append_url_part(out, out_size, &used, base, scheme_len + 1) ||
            !append_url_part(out, out_size, &used, reference, ref_len)) return false;
        return true;
    }
    if (!append_url_part(out, out_size, &used, base, origin_len)) return false;

    if (reference[0] == '/') {
        return append_url_part(out, out_size, &used, reference, ref_len);
    }
    if (reference[0] == '?') {
        const char* query_or_fragment = find_query_or_fragment(authority_end);
        size_t path_len = query_or_fragment ? (size_t)(query_or_fragment - authority_end)
                                            : strlen(authority_end);
        if (!append_url_part(out, out_size, &used, authority_end, path_len)) return false;
        return append_url_part(out, out_size, &used, reference, ref_len);
    }

    const char* query_or_fragment = find_query_or_fragment(authority_end);
    size_t base_path_len = query_or_fragment ? (size_t)(query_or_fragment - authority_end)
                                             : strlen(authority_end);
    if (base_path_len == 0) {
        if (!append_url_part(out, out_size, &used, "/", 1)) return false;
    } else {
        size_t dir_len = base_path_len;
        while (dir_len && authority_end[dir_len - 1] != '/') dir_len--;
        if (dir_len == 0) dir_len = 1;
        if (!append_url_part(out, out_size, &used, authority_end, dir_len)) return false;
    }
    return append_url_part(out, out_size, &used, reference, ref_len);
}

static bool decode_chunked_body(const char* source, size_t source_length) {
    size_t pos = 0;
    g_http.body_length = 0;
    while (pos < source_length) {
        while (pos + 1 < source_length && source[pos] == '\r' && source[pos + 1] == '\n') pos += 2;
        uint32_t chunk_size = 0;
        bool have_digit = false;
        while (pos < source_length) {
            char c = source[pos];
            uint8_t digit;
            if (c >= '0' && c <= '9') digit = (uint8_t)(c - '0');
            else if (c >= 'a' && c <= 'f') digit = (uint8_t)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') digit = (uint8_t)(c - 'A' + 10);
            else break;
            have_digit = true;
            if (chunk_size > 0x0FFFFFFFU) return false;
            chunk_size = (chunk_size << 4) | digit;
            pos++;
        }
        while (pos < source_length && source[pos] != '\n') pos++; /* Extensions are ignored. */
        if (pos >= source_length || !have_digit) return false;
        pos++;
        if (chunk_size == 0) break;
        if (chunk_size > source_length - pos) return false;

        size_t available = sizeof(g_http.body) - 1 - g_http.body_length;
        size_t copy_len = chunk_size < available ? chunk_size : available;
        if (copy_len) {
            memcpy(g_http.body + g_http.body_length, source + pos, copy_len);
            g_http.body_length += copy_len;
        }
        if (copy_len < chunk_size) g_http.truncated = true;
        pos += chunk_size;
        if (pos + 1 < source_length && source[pos] == '\r' && source[pos + 1] == '\n') pos += 2;
    }
    g_http.body[g_http.body_length] = '\0';
    return true;
}

static void begin_dns_lookup(void);

static void follow_redirect(const char* target) {
    char next_url[HTTP_URL_MAX];
    if (g_http.redirect_count >= HTTP_REDIRECT_MAX ||
        !resolve_reference(g_http.url, target, next_url, sizeof(next_url))) {
        set_error("Too many redirects or invalid redirect target");
        return;
    }

    strncpy(g_http.url, next_url, sizeof(g_http.url) - 1);
    g_http.url[sizeof(g_http.url) - 1] = '\0';
    g_http.redirect_count++;
    g_http.response_length = 0;
    g_http.body_length = 0;
    g_http.truncated = false;
    g_http.response[0] = '\0';
    g_http.body[0] = '\0';
    g_http.content_type[0] = '\0';
    g_http.redirect[0] = '\0';
    g_http.response_code = 0;

    if (!parse_http_url(g_http.url)) {
        set_error("Redirect URL is not a supported HTTP or HTTPS address");
        return;
    }
    g_http.state = HTTP_CLIENT_RESOLVING;
    begin_dns_lookup();
}

static void http_finish_response(void) {
    g_http.response[g_http.response_length] = '\0';
    char* separator = strstr(g_http.response, "\r\n\r\n");
    if (!separator) {
        set_error("Invalid HTTP response (no header terminator)");
        return;
    }

    char* status_line = g_http.response;
    char* status_space = strchr(status_line, ' ');
    if (!status_space || status_space[1] < '0' || status_space[1] > '9' ||
        status_space[2] < '0' || status_space[2] > '9' ||
        status_space[3] < '0' || status_space[3] > '9') {
        set_error("Invalid HTTP status line");
        return;
    }
    g_http.response_code = (status_space[1] - '0') * 100 +
                           (status_space[2] - '0') * 10 + (status_space[3] - '0');

    bool chunked = false;
    uint32_t content_length = 0;
    bool have_content_length = false;
    g_http.redirect[0] = '\0';
    g_http.content_type[0] = '\0';
    char* line = strstr(status_line, "\r\n");
    if (line) line += 2;
    while (line && line < separator) {
        char* line_end = strstr(line, "\r\n");
        if (!line_end || line_end > separator) line_end = separator;
        size_t line_length = (size_t)(line_end - line);
        char* colon = memchr(line, ':', line_length);
        if (colon) {
            size_t name_length = (size_t)(colon - line);
            const char* value = colon + 1;
            size_t value_length = line_length - name_length - 1;
            while (value_length && (*value == ' ' || *value == '\t')) {
                value++;
                value_length--;
            }
            while (value_length && (value[value_length - 1] == ' ' || value[value_length - 1] == '\t')) value_length--;

            if (header_name_equals(line, name_length, "Transfer-Encoding")) {
                chunked = header_value_has_token(value, value_length, "chunked");
            } else if (header_name_equals(line, name_length, "Location")) {
                size_t copy_len = value_length < sizeof(g_http.redirect) - 1
                                ? value_length : sizeof(g_http.redirect) - 1;
                memcpy(g_http.redirect, value, copy_len);
                g_http.redirect[copy_len] = '\0';
            } else if (header_name_equals(line, name_length, "Content-Type")) {
                size_t copy_len = value_length < sizeof(g_http.content_type) - 1
                                ? value_length : sizeof(g_http.content_type) - 1;
                memcpy(g_http.content_type, value, copy_len);
                g_http.content_type[copy_len] = '\0';
            } else if (header_name_equals(line, name_length, "Content-Length")) {
                uint32_t parsed = 0;
                bool valid = value_length != 0;
                for (size_t i = 0; i < value_length; i++) {
                    if (value[i] < '0' || value[i] > '9') { valid = false; break; }
                    parsed = parsed * 10U + (uint32_t)(value[i] - '0');
                }
                if (valid) { content_length = parsed; have_content_length = true; }
            }
        }
        if (line_end == separator) break;
        line = line_end + 2;
    }

    const char* body_start = separator + 4;
    size_t body_input_length = g_http.response_length - (size_t)(body_start - g_http.response);
    g_http.body_length = 0;
    g_http.body[0] = '\0';

    if (chunked) {
        if (!decode_chunked_body(body_start, body_input_length)) {
            set_error("Malformed chunked HTTP response");
            return;
        }
    } else {
        size_t available = sizeof(g_http.body) - 1;
        g_http.body_length = body_input_length < available ? body_input_length : available;
        if (g_http.body_length) memcpy(g_http.body, body_start, g_http.body_length);
        if (body_input_length > available) g_http.truncated = true;
        if (have_content_length && content_length > body_input_length) g_http.truncated = true;
    }
    g_http.body[g_http.body_length] = '\0';

    if ((g_http.response_code == 301 || g_http.response_code == 302 ||
         g_http.response_code == 303 || g_http.response_code == 307 ||
         g_http.response_code == 308) && g_http.redirect[0]) {
        char target[HTTP_URL_MAX];
        strncpy(target, g_http.redirect, sizeof(target) - 1);
        target[sizeof(target) - 1] = '\0';
        follow_redirect(target);
        return;
    }

    g_http.state = HTTP_CLIENT_COMPLETE;
    strncpy(g_http.message, g_http.truncated ? "Response loaded (truncated)" : "Response loaded",
            sizeof(g_http.message) - 1);
    g_http.message[sizeof(g_http.message) - 1] = '\0';
}

static err_t http_tcp_receive(void* arg, struct altcp_pcb* pcb, struct pbuf* p, err_t err) {
    uint32_t generation = (uint32_t)(uintptr_t)arg;
    if (generation != g_http.generation || pcb != g_http.pcb) {
        if (p) pbuf_free(p);
        return ERR_OK;
    }

    if (err != ERR_OK) {
        if (p) pbuf_free(p);
        set_error("TCP receive error");
        return err;
    }

    if (!p) {
        g_http.pcb = NULL;
        altcp_arg(pcb, NULL);
        altcp_recv(pcb, NULL);
        altcp_sent(pcb, NULL);
        altcp_poll(pcb, NULL, 0);
        altcp_err(pcb, NULL);
        if (altcp_close(pcb) != ERR_OK) altcp_abort(pcb);
        if (g_http.state == HTTP_CLIENT_RECEIVING) http_finish_response();
        return ERR_OK;
    }

    u16_t total = p->tot_len;
    size_t room = sizeof(g_http.response) - 1 - g_http.response_length;
    size_t copy_len = total < room ? total : room;
    if (copy_len) {
        u16_t copied = pbuf_copy_partial(p, g_http.response + g_http.response_length,
                                         (u16_t)copy_len, 0);
        g_http.response_length += copied;
        g_http.response[g_http.response_length] = '\0';
        if (copied != copy_len) g_http.truncated = true;
    }
    if (copy_len < total) g_http.truncated = true;

    altcp_recved(pcb, total);
    pbuf_free(p);
    g_http.poll_count = 0;
    return ERR_OK;
}

static err_t http_tcp_poll(void* arg, struct altcp_pcb* pcb) {
    uint32_t generation = (uint32_t)(uintptr_t)arg;
    if (generation != g_http.generation || pcb != g_http.pcb) return ERR_OK;
    if (++g_http.poll_count <= 30) return ERR_OK;

    g_http.pcb = NULL;
    altcp_arg(pcb, NULL);
    altcp_recv(pcb, NULL);
    altcp_sent(pcb, NULL);
    altcp_poll(pcb, NULL, 0);
    altcp_err(pcb, NULL);
    altcp_abort(pcb);
    set_error("HTTP request timed out");
    return ERR_ABRT;
}

static void http_tcp_error(void* arg, err_t err) {
    uint32_t generation = (uint32_t)(uintptr_t)arg;
    if (generation != g_http.generation) return;
    g_http.pcb = NULL;
    if (g_http.state != HTTP_CLIENT_COMPLETE && g_http.state != HTTP_CLIENT_REDIRECT) {
        set_error(err == ERR_RST ? "Remote server closed the connection" : "TCP/TLS connection failed");
    }
}

static err_t http_tcp_connected(void* arg, struct altcp_pcb* pcb, err_t err) {
    uint32_t generation = (uint32_t)(uintptr_t)arg;
    if (generation != g_http.generation || pcb != g_http.pcb) return ERR_ABRT;
    if (err != ERR_OK) {
        set_error(g_http.secure ? "TLS handshake or TCP connection failed" : "Could not connect to the web server");
        g_http.pcb = NULL;
        return err;
    }

    char request[HTTP_REQUEST_MAX];
    int request_length = snprintf(request, sizeof(request),
        "GET %s HTTP/1.0\r\n"
        "Host: %s\r\n"
        "User-Agent: C_OS/0.2\r\n"
        "Accept: text/html,application/xhtml+xml,text/css,application/javascript,image/avif,image/webp,image/png,image/jpeg,image/gif,image/svg+xml,*/*;q=0.7\r\n"
        "Accept-Language: en-US,en;q=0.8\r\n"
        "Accept-Encoding: identity\r\n"
        "Connection: close\r\n\r\n",
        g_http.path, g_http.authority);
    if (request_length <= 0 || (size_t)request_length >= sizeof(request)) {
        set_error("HTTP request is too long");
        return ERR_VAL;
    }

    err_t write_err = altcp_write(pcb, request, (u16_t)request_length, TCP_WRITE_FLAG_COPY);
    if (write_err != ERR_OK) {
        set_error("Could not queue HTTP request");
        return write_err;
    }
    write_err = altcp_output(pcb);
    if (write_err != ERR_OK) {
        set_error("Could not send HTTP request");
        return write_err;
    }
    g_http.state = HTTP_CLIENT_RECEIVING;
    g_http.poll_count = 0;
    return ERR_OK;
}

static void http_dns_found(const char* name, const ip_addr_t* address, void* arg) {
    (void)name;
    uint32_t generation = (uint32_t)(uintptr_t)arg;
    if (generation != g_http.generation || g_http.state != HTTP_CLIENT_RESOLVING) return;
    if (!address || ip_addr_isany(address)) {
        set_error("DNS lookup failed");
        return;
    }

    struct altcp_pcb* pcb = g_http.secure
        ? altcp_tls_new(g_tls_config, IPADDR_TYPE_V4)
        : altcp_tcp_new();
    if (!pcb) {
        set_error("No free TCP/TLS control block");
        return;
    }
    g_http.pcb = pcb;
    if (g_http.secure) {
        mbedtls_ssl_context* ssl = (mbedtls_ssl_context*)altcp_tls_context(pcb);
        if (!ssl || mbedtls_ssl_set_hostname(ssl, g_http.host) != 0) {
            g_http.pcb = NULL;
            altcp_abort(pcb);
            set_error("Could not configure TLS hostname verification");
            return;
        }
    }

    altcp_arg(pcb, (void*)(uintptr_t)generation);
    altcp_recv(pcb, http_tcp_receive);
    altcp_err(pcb, http_tcp_error);
    altcp_poll(pcb, http_tcp_poll, 4); /* 4 * TCP_TMR_INTERVAL is about one second. */

    g_http.state = HTTP_CLIENT_CONNECTING;
    err_t err = altcp_connect(pcb, address, g_http.port, http_tcp_connected);
    if (err != ERR_OK) {
        g_http.pcb = NULL;
        altcp_arg(pcb, NULL);
        altcp_recv(pcb, NULL);
        altcp_poll(pcb, NULL, 0);
        altcp_err(pcb, NULL);
        altcp_abort(pcb);
        set_error("Could not start TCP/TLS connection");
    }
}

static void begin_dns_lookup(void) {
    if (!network_is_ready()) return;
    ip_addr_t address;
    err_t err = dns_gethostbyname(g_http.host, &address, http_dns_found,
                                  (void*)(uintptr_t)g_http.generation);
    if (err == ERR_OK) {
        http_dns_found(g_http.host, &address, (void*)(uintptr_t)g_http.generation);
    } else if (err == ERR_INPROGRESS) {
        g_http.state = HTTP_CLIENT_RESOLVING;
    } else {
        set_error("DNS lookup could not be started");
    }
}

bool http_client_start(const char* url) {
    uint32_t generation = g_http.generation + 1U;
    if (generation == 0) generation = 1;
    abort_current_connection();
    memset(&g_http, 0, sizeof(g_http));
    g_http.generation = generation;
    g_http.state = HTTP_CLIENT_IDLE;

    if (!url || !url[0]) {
        set_error("No address was provided");
        return false;
    }
    strncpy(g_http.url, url, sizeof(g_http.url) - 1);
    g_http.url[sizeof(g_http.url) - 1] = '\0';
    if (!parse_http_url(g_http.url)) {
        set_error("Invalid HTTP or HTTPS URL");
        return false;
    }
    if (g_http.secure && !ensure_tls_config()) {
        set_error("TLS setup failed: entropy or trusted root certificates unavailable");
        return false;
    }

    if (!network_can_attempt()) {
        set_error(network_status_text());
        return false;
    }
    if (!network_is_ready()) {
        g_http.state = HTTP_CLIENT_WAIT_NETWORK;
        strncpy(g_http.message, "Waiting for a DHCP lease from the v86 network relay",
                sizeof(g_http.message) - 1);
        return true;
    }

    g_http.state = HTTP_CLIENT_RESOLVING;
    begin_dns_lookup();
    return g_http.state != HTTP_CLIENT_ERROR;
}

void http_client_cancel(void) {
    uint32_t generation = g_http.generation + 1U;
    if (generation == 0) generation = 1;
    abort_current_connection();
    memset(&g_http, 0, sizeof(g_http));
    g_http.generation = generation;
    g_http.state = HTTP_CLIENT_IDLE;
}

void http_client_poll(void) {
    if (g_http.state == HTTP_CLIENT_WAIT_NETWORK && network_is_ready()) {
        g_http.state = HTTP_CLIENT_RESOLVING;
        begin_dns_lookup();
    }
}

http_client_state_t http_client_state(void) { return g_http.state; }
uint32_t http_client_generation(void) { return g_http.generation; }
int http_client_response_code(void) { return g_http.response_code; }
const char* http_client_content_type(void) { return g_http.content_type; }
const char* http_client_current_url(void) { return g_http.url; }
bool http_client_response_truncated(void) { return g_http.truncated; }
bool http_client_is_secure(void) { return g_http.secure; }
const char* http_client_redirect_target(void) { return g_http.redirect; }

const char* http_client_response_body(size_t* length) {
    if (length) *length = g_http.body_length;
    return g_http.body;
}

const char* http_client_state_text(void) {
    switch (g_http.state) {
        case HTTP_CLIENT_IDLE: return "Idle";
        case HTTP_CLIENT_WAIT_NETWORK: return "Waiting for network";
        case HTTP_CLIENT_RESOLVING: return "Resolving host";
        case HTTP_CLIENT_CONNECTING: return g_http.secure ? "Connecting securely" : "Connecting";
        case HTTP_CLIENT_RECEIVING: return g_http.secure ? "Receiving HTTPS page" : "Receiving HTTP page";
        case HTTP_CLIENT_COMPLETE: return g_http.message[0] ? g_http.message : "Complete";
        case HTTP_CLIENT_REDIRECT: return "Redirecting";
        case HTTP_CLIENT_HTTPS_UNSUPPORTED: return "HTTPS unavailable";
        case HTTP_CLIENT_ERROR: return g_http.message[0] ? g_http.message : "Request failed";
    }
    return "Unknown";
}
