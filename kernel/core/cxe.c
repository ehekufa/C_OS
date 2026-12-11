#include "cxe_format.h"
#include "mbedtls/sha256.h"
#include "string.h"

static int cxe_sha256(const uint8_t* data, size_t size, uint8_t digest[32]) {
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    int rc = mbedtls_sha256_starts_ret(&ctx, 0);
    if (rc == 0) rc = mbedtls_sha256_update_ret(&ctx, data, size);
    if (rc == 0) rc = mbedtls_sha256_finish_ret(&ctx, digest);
    mbedtls_sha256_free(&ctx);
    return rc;
}

static cxe_status_t cxe_check_digest(const uint8_t* data, size_t size,
                                     const uint8_t expected[32], cxe_status_t mismatch) {
    uint8_t actual[32];
    if (cxe_sha256(data, size, actual) != 0) return CXE_STATUS_HASH_ERROR;
    return memcmp(actual, expected, sizeof(actual)) == 0 ? CXE_STATUS_OK : mismatch;
}

cxe_status_t cxe_open(const void* bytes, size_t size, cxe_package_view_t* out_view) {
    if (!out_view) return CXE_STATUS_INVALID_ARGUMENT;
    memset(out_view, 0, sizeof(*out_view));
    if (!bytes) return CXE_STATUS_INVALID_ARGUMENT;
    if (size < CXE_HEADER_BYTES) return CXE_STATUS_TOO_SMALL;

    const uint8_t* raw = (const uint8_t*)bytes;
    const cxe_disk_header_t* header = (const cxe_disk_header_t*)raw;
    if (header->magic[0] != CXE_MAGIC_0 || header->magic[1] != CXE_MAGIC_1 ||
        header->magic[2] != CXE_MAGIC_2 || header->magic[3] != CXE_MAGIC_3) {
        return CXE_STATUS_BAD_MAGIC;
    }
    if (header->version != CXE_FORMAT_VERSION_V1 &&
        header->version != CXE_FORMAT_VERSION_V2) {
        return CXE_STATUS_UNSUPPORTED_VERSION;
    }
    if ((header->version == CXE_FORMAT_VERSION_V1 && header->flags != CXE_FLAGS_V1) ||
        (header->version == CXE_FORMAT_VERSION_V2 && header->flags != CXE_FLAGS_V2)) {
        return CXE_STATUS_UNSUPPORTED_FLAGS;
    }
    if (header->manifest_size == 0 || header->manifest_size > CXE_MANIFEST_MAX_BYTES) {
        return CXE_STATUS_BAD_LENGTH;
    }

    const size_t bytes_after_header = size - CXE_HEADER_BYTES;
    if ((size_t)header->manifest_size > bytes_after_header) return CXE_STATUS_BAD_LENGTH;
    const size_t payload_size = bytes_after_header - (size_t)header->manifest_size;
    if (header->payload_size != (uint64_t)payload_size) return CXE_STATUS_BAD_LENGTH;

    const uint8_t* manifest = raw + CXE_HEADER_BYTES;
    const uint8_t* payload = manifest + header->manifest_size;
    cxe_status_t digest_status = cxe_check_digest(
        manifest, header->manifest_size, header->manifest_sha256, CXE_STATUS_BAD_MANIFEST_HASH);
    if (digest_status != CXE_STATUS_OK) return digest_status;
    digest_status = cxe_check_digest(
        payload, payload_size, header->payload_sha256, CXE_STATUS_BAD_PAYLOAD_HASH);
    if (digest_status != CXE_STATUS_OK) return digest_status;

    out_view->version = header->version;
    out_view->manifest = manifest;
    out_view->manifest_size = header->manifest_size;
    out_view->payload = payload;
    out_view->payload_size = payload_size;
    memcpy(out_view->payload_sha256, header->payload_sha256,
           sizeof(out_view->payload_sha256));
    return CXE_STATUS_OK;
}

typedef struct cxe_json_cursor {
    const uint8_t* data;
    size_t size;
    size_t position;
} cxe_json_cursor_t;

typedef struct cxe_manifest_fields {
    char format[8];
    size_t format_length;
    uint64_t version;
    bool has_format;
    bool has_version;
    bool has_application;
    bool has_execution;

    char source_extension[8];
    size_t source_extension_length;
    char source_platform[24];
    size_t source_platform_length;
    uint64_t payload_size;
    char payload_sha256[65];
    size_t payload_sha256_length;
    bool has_source_extension;
    bool has_source_platform;
    bool has_payload_size;
    bool has_payload_sha256;

    char execution_target[24];
    size_t execution_target_length;
    char runtime[32];
    size_t runtime_length;
    char architecture[32];
    size_t architecture_length;
    char state[24];
    size_t state_length;
    bool has_execution_target;
    bool has_runtime;
    bool has_architecture;
    bool has_state;
} cxe_manifest_fields_t;

#define CXE_JSON_MAX_DEPTH 16U

static bool cxe_json_valid_utf8(const uint8_t* data, size_t size) {
    if (!data && size) return false;
    size_t position = 0;
    while (position < size) {
        uint8_t first = data[position++];
        if (first <= 0x7FU) continue;
        uint32_t codepoint;
        uint32_t minimum;
        unsigned continuation_count;
        if (first >= 0xC2U && first <= 0xDFU) {
            codepoint = first & 0x1FU;
            minimum = 0x80U;
            continuation_count = 1U;
        } else if (first >= 0xE0U && first <= 0xEFU) {
            codepoint = first & 0x0FU;
            minimum = 0x800U;
            continuation_count = 2U;
        } else if (first >= 0xF0U && first <= 0xF4U) {
            codepoint = first & 0x07U;
            minimum = 0x10000U;
            continuation_count = 3U;
        } else {
            return false;
        }
        if (size - position < continuation_count) return false;
        for (unsigned i = 0; i < continuation_count; ++i) {
            uint8_t next = data[position++];
            if ((next & 0xC0U) != 0x80U) return false;
            codepoint = (codepoint << 6) | (next & 0x3FU);
        }
        if (codepoint < minimum || codepoint > 0x10FFFFU ||
            (codepoint >= 0xD800U && codepoint <= 0xDFFFU)) return false;
    }
    return true;
}

static bool cxe_json_is_space(uint8_t c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static void cxe_json_skip_space(cxe_json_cursor_t* cursor) {
    while (cursor->position < cursor->size &&
           cxe_json_is_space(cursor->data[cursor->position])) {
        ++cursor->position;
    }
}

static bool cxe_json_expect(cxe_json_cursor_t* cursor, uint8_t expected) {
    cxe_json_skip_space(cursor);
    if (cursor->position >= cursor->size ||
        cursor->data[cursor->position] != expected) return false;
    ++cursor->position;
    return true;
}

static void cxe_json_append(char* output, size_t capacity, size_t* length,
                            const uint8_t* bytes, size_t count) {
    if (output && capacity && *length < capacity - 1U) {
        size_t available = capacity - 1U - *length;
        size_t copy = count < available ? count : available;
        if (copy) memcpy(output + *length, bytes, copy);
    }
    *length += count;
}

static bool cxe_json_append_codepoint(char* output, size_t capacity,
                                      size_t* length, uint32_t codepoint) {
    uint8_t encoded[4];
    size_t count;
    if (codepoint <= 0x7FU) {
        encoded[0] = (uint8_t)codepoint;
        count = 1;
    } else if (codepoint <= 0x7FFU) {
        encoded[0] = (uint8_t)(0xC0U | (codepoint >> 6));
        encoded[1] = (uint8_t)(0x80U | (codepoint & 0x3FU));
        count = 2;
    } else if (codepoint <= 0xFFFFU) {
        encoded[0] = (uint8_t)(0xE0U | (codepoint >> 12));
        encoded[1] = (uint8_t)(0x80U | ((codepoint >> 6) & 0x3FU));
        encoded[2] = (uint8_t)(0x80U | (codepoint & 0x3FU));
        count = 3;
    } else if (codepoint <= 0x10FFFFU) {
        encoded[0] = (uint8_t)(0xF0U | (codepoint >> 18));
        encoded[1] = (uint8_t)(0x80U | ((codepoint >> 12) & 0x3FU));
        encoded[2] = (uint8_t)(0x80U | ((codepoint >> 6) & 0x3FU));
        encoded[3] = (uint8_t)(0x80U | (codepoint & 0x3FU));
        count = 4;
    } else {
        return false;
    }
    cxe_json_append(output, capacity, length, encoded, count);
    return true;
}

static int cxe_json_hex_digit(uint8_t c) {
    if (c >= '0' && c <= '9') return (int)(c - '0');
    if (c >= 'a' && c <= 'f') return (int)(c - 'a') + 10;
    if (c >= 'A' && c <= 'F') return (int)(c - 'A') + 10;
    return -1;
}

static bool cxe_json_read_hex4(cxe_json_cursor_t* cursor, uint32_t* value) {
    if (!value || cursor->size - cursor->position < 4U) return false;
    uint32_t result = 0;
    for (unsigned i = 0; i < 4U; ++i) {
        int digit = cxe_json_hex_digit(cursor->data[cursor->position++]);
        if (digit < 0) return false;
        result = (result << 4) | (uint32_t)digit;
    }
    *value = result;
    return true;
}

/* Decodes a JSON string into a bounded buffer; NULL output validates without storing. */
static bool cxe_json_read_string(cxe_json_cursor_t* cursor, char* output,
                                 size_t capacity, size_t* length_out) {
    size_t length = 0;
    if (output && capacity) output[0] = '\0';
    if (!cxe_json_expect(cursor, '"')) return false;
    while (cursor->position < cursor->size) {
        uint8_t c = cursor->data[cursor->position++];
        if (c == '"') {
            if (output && capacity) {
                size_t terminator = length < capacity ? length : capacity - 1U;
                output[terminator] = '\0';
            }
            if (length_out) *length_out = length;
            return !output || length < capacity;
        }
        if (c < 0x20U) return false;
        if (c != '\\') {
            cxe_json_append(output, capacity, &length, &c, 1U);
            continue;
        }
        if (cursor->position >= cursor->size) return false;
        uint8_t escape = cursor->data[cursor->position++];
        uint8_t decoded;
        switch (escape) {
            case '"': decoded = '"'; break;
            case '\\': decoded = '\\'; break;
            case '/': decoded = '/'; break;
            case 'b': decoded = '\b'; break;
            case 'f': decoded = '\f'; break;
            case 'n': decoded = '\n'; break;
            case 'r': decoded = '\r'; break;
            case 't': decoded = '\t'; break;
            case 'u': {
                uint32_t codepoint;
                if (!cxe_json_read_hex4(cursor, &codepoint)) return false;
                if (codepoint >= 0xD800U && codepoint <= 0xDBFFU) {
                    if (cursor->size - cursor->position < 6U ||
                        cursor->data[cursor->position] != '\\' ||
                        cursor->data[cursor->position + 1U] != 'u') return false;
                    cursor->position += 2U;
                    uint32_t low;
                    if (!cxe_json_read_hex4(cursor, &low) ||
                        low < 0xDC00U || low > 0xDFFFU) return false;
                    codepoint = 0x10000U + ((codepoint - 0xD800U) << 10) +
                                (low - 0xDC00U);
                } else if (codepoint >= 0xDC00U && codepoint <= 0xDFFFU) {
                    return false;
                }
                if (!cxe_json_append_codepoint(output, capacity, &length, codepoint))
                    return false;
                continue;
            }
            default: return false;
        }
        cxe_json_append(output, capacity, &length, &decoded, 1U);
    }
    return false;
}

static bool cxe_json_read_application_text(cxe_json_cursor_t* cursor,
                                           bool is_source_file) {
    char decoded[513];
    size_t length = 0;
    if (!cxe_json_read_string(cursor, decoded, sizeof(decoded), &length) ||
        length == 0 || strlen(decoded) != length) return false;
    if (is_source_file) {
        if (strcmp(decoded, ".") == 0 || strcmp(decoded, "..") == 0 ||
            strchr(decoded, '/') || strchr(decoded, '\\')) return false;
    } else {
        size_t characters = 0;
        bool has_non_space = false;
        for (size_t i = 0; i < length; ++i) {
            uint8_t byte = (uint8_t)decoded[i];
            if ((byte & 0xC0U) == 0x80U) continue;
            ++characters;
            if (byte != ' ' && byte != '\t' && byte != '\r' && byte != '\n' &&
                byte != '\f' && byte != '\v') has_non_space = true;
        }
        if (!has_non_space || characters > 128U) return false;
    }
    return true;
}

static bool cxe_json_string_is(const char* value, size_t length,
                               const char* expected) {
    size_t expected_length = strlen(expected);
    return value && length == expected_length &&
           memcmp(value, expected, expected_length) == 0;
}

static bool cxe_json_parse_number(cxe_json_cursor_t* cursor,
                                  uint64_t* unsigned_integer_out,
                                  bool require_unsigned_integer) {
    size_t start = cursor->position;
    bool negative = false;
    bool integer_form = true;
    bool overflow = false;
    uint64_t value = 0;
    if (cursor->position < cursor->size && cursor->data[cursor->position] == '-') {
        if (require_unsigned_integer) return false;
        negative = true;
        ++cursor->position;
    }
    if (cursor->position >= cursor->size) return false;
    uint8_t first = cursor->data[cursor->position];
    if (first == '0') {
        ++cursor->position;
        if (cursor->position < cursor->size &&
            cursor->data[cursor->position] >= '0' && cursor->data[cursor->position] <= '9')
            return false;
    } else if (first >= '1' && first <= '9') {
        while (cursor->position < cursor->size) {
            uint8_t digit = cursor->data[cursor->position];
            if (digit < '0' || digit > '9') break;
            if (unsigned_integer_out &&
                value > (UINT64_MAX - (uint64_t)(digit - '0')) / 10U) {
                overflow = true;
            } else if (unsigned_integer_out) {
                value = value * 10U + (uint64_t)(digit - '0');
            }
            ++cursor->position;
        }
    } else {
        return false;
    }
    if (cursor->position < cursor->size && cursor->data[cursor->position] == '.') {
        integer_form = false;
        ++cursor->position;
        size_t fraction_start = cursor->position;
        while (cursor->position < cursor->size &&
               cursor->data[cursor->position] >= '0' && cursor->data[cursor->position] <= '9')
            ++cursor->position;
        if (cursor->position == fraction_start) return false;
    }
    if (cursor->position < cursor->size &&
        (cursor->data[cursor->position] == 'e' || cursor->data[cursor->position] == 'E')) {
        integer_form = false;
        ++cursor->position;
        if (cursor->position < cursor->size &&
            (cursor->data[cursor->position] == '+' || cursor->data[cursor->position] == '-'))
            ++cursor->position;
        size_t exponent_start = cursor->position;
        while (cursor->position < cursor->size &&
               cursor->data[cursor->position] >= '0' && cursor->data[cursor->position] <= '9')
            ++cursor->position;
        if (cursor->position == exponent_start) return false;
    }
    if (cursor->position == start || (require_unsigned_integer &&
        (negative || !integer_form || overflow))) return false;
    if (unsigned_integer_out) *unsigned_integer_out = value;
    return true;
}

static bool cxe_json_skip_value(cxe_json_cursor_t* cursor, unsigned depth);

static bool cxe_json_skip_object(cxe_json_cursor_t* cursor, unsigned depth) {
    if (depth > CXE_JSON_MAX_DEPTH || !cxe_json_expect(cursor, '{')) return false;
    cxe_json_skip_space(cursor);
    if (cursor->position < cursor->size && cursor->data[cursor->position] == '}') {
        ++cursor->position;
        return true;
    }
    for (;;) {
        if (!cxe_json_read_string(cursor, NULL, 0, NULL) ||
            !cxe_json_expect(cursor, ':') || !cxe_json_skip_value(cursor, depth + 1U))
            return false;
        cxe_json_skip_space(cursor);
        if (cursor->position >= cursor->size) return false;
        uint8_t separator = cursor->data[cursor->position++];
        if (separator == '}') return true;
        if (separator != ',') return false;
    }
}

static bool cxe_json_skip_array(cxe_json_cursor_t* cursor, unsigned depth) {
    if (depth > CXE_JSON_MAX_DEPTH || !cxe_json_expect(cursor, '[')) return false;
    cxe_json_skip_space(cursor);
    if (cursor->position < cursor->size && cursor->data[cursor->position] == ']') {
        ++cursor->position;
        return true;
    }
    for (;;) {
        if (!cxe_json_skip_value(cursor, depth + 1U)) return false;
        cxe_json_skip_space(cursor);
        if (cursor->position >= cursor->size) return false;
        uint8_t separator = cursor->data[cursor->position++];
        if (separator == ']') return true;
        if (separator != ',') return false;
    }
}

static bool cxe_json_skip_value(cxe_json_cursor_t* cursor, unsigned depth) {
    if (depth > CXE_JSON_MAX_DEPTH) return false;
    cxe_json_skip_space(cursor);
    if (cursor->position >= cursor->size) return false;
    uint8_t c = cursor->data[cursor->position];
    if (c == '"') return cxe_json_read_string(cursor, NULL, 0, NULL);
    if (c == '{') return cxe_json_skip_object(cursor, depth);
    if (c == '[') return cxe_json_skip_array(cursor, depth);
    if (c == 't') {
        static const uint8_t literal[] = "true";
        if (cursor->size - cursor->position < sizeof(literal) - 1U ||
            memcmp(cursor->data + cursor->position, literal, sizeof(literal) - 1U) != 0)
            return false;
        cursor->position += sizeof(literal) - 1U;
        return true;
    }
    if (c == 'f') {
        static const uint8_t literal[] = "false";
        if (cursor->size - cursor->position < sizeof(literal) - 1U ||
            memcmp(cursor->data + cursor->position, literal, sizeof(literal) - 1U) != 0)
            return false;
        cursor->position += sizeof(literal) - 1U;
        return true;
    }
    if (c == 'n') {
        static const uint8_t literal[] = "null";
        if (cursor->size - cursor->position < sizeof(literal) - 1U ||
            memcmp(cursor->data + cursor->position, literal, sizeof(literal) - 1U) != 0)
            return false;
        cursor->position += sizeof(literal) - 1U;
        return true;
    }
    if (c == '-' || (c >= '0' && c <= '9'))
        return cxe_json_parse_number(cursor, NULL, false);
    return false;
}

static bool cxe_json_read_key(cxe_json_cursor_t* cursor, char key[64], size_t* length) {
    size_t decoded_length = SIZE_MAX;
    bool fits = cxe_json_read_string(cursor, key, 64U, &decoded_length);
    if (!fits) {
        if (decoded_length == SIZE_MAX) return false;
        key[0] = '\0'; /* Long, valid keys cannot match any routing field. */
    }
    if (length) *length = decoded_length;
    return cxe_json_expect(cursor, ':');
}

static bool cxe_json_parse_application(cxe_json_cursor_t* cursor,
                                       cxe_manifest_fields_t* fields) {
    uint32_t seen = 0;
    if (!cxe_json_expect(cursor, '{')) return false;
    cxe_json_skip_space(cursor);
    if (cursor->position < cursor->size && cursor->data[cursor->position] == '}') {
        ++cursor->position;
        return false;
    }
    for (;;) {
        char key[64];
        size_t key_length = 0;
        uint64_t number = 0;
        if (!cxe_json_read_key(cursor, key, &key_length)) return false;
        if (cxe_json_string_is(key, key_length, "name") ||
            cxe_json_string_is(key, key_length, "source_file")) {
            uint32_t bit = cxe_json_string_is(key, key_length, "name") ? 1U : 2U;
            if ((seen & bit) || !cxe_json_read_application_text(cursor, bit == 2U))
                return false;
            seen |= bit;
        } else if (cxe_json_string_is(key, key_length, "source_extension")) {
            if ((seen & 4U) || !cxe_json_read_string(cursor, fields->source_extension,
                    sizeof(fields->source_extension), &fields->source_extension_length)) return false;
            seen |= 4U; fields->has_source_extension = true;
        } else if (cxe_json_string_is(key, key_length, "source_platform")) {
            if ((seen & 8U) || !cxe_json_read_string(cursor, fields->source_platform,
                    sizeof(fields->source_platform), &fields->source_platform_length)) return false;
            seen |= 8U; fields->has_source_platform = true;
        } else if (cxe_json_string_is(key, key_length, "payload_size")) {
            if ((seen & 16U) || !cxe_json_parse_number(cursor, &number, true)) return false;
            fields->payload_size = number;
            seen |= 16U; fields->has_payload_size = true;
        } else if (cxe_json_string_is(key, key_length, "payload_sha256")) {
            if ((seen & 32U) || !cxe_json_read_string(cursor, fields->payload_sha256,
                    sizeof(fields->payload_sha256), &fields->payload_sha256_length)) return false;
            seen |= 32U; fields->has_payload_sha256 = true;
        } else if (!cxe_json_skip_value(cursor, 2U)) {
            return false;
        }
        cxe_json_skip_space(cursor);
        if (cursor->position >= cursor->size) return false;
        uint8_t separator = cursor->data[cursor->position++];
        if (separator == '}') break;
        if (separator != ',') return false;
    }
    return (seen & 63U) == 63U;
}

static bool cxe_json_parse_execution(cxe_json_cursor_t* cursor,
                                     cxe_manifest_fields_t* fields) {
    uint32_t seen = 0;
    if (!cxe_json_expect(cursor, '{')) return false;
    cxe_json_skip_space(cursor);
    if (cursor->position < cursor->size && cursor->data[cursor->position] == '}') {
        ++cursor->position;
        return false;
    }
    for (;;) {
        char key[64];
        size_t key_length = 0;
        char* value = NULL;
        size_t capacity = 0;
        size_t* value_length = NULL;
        uint32_t bit = 0;
        if (!cxe_json_read_key(cursor, key, &key_length)) return false;
        if (cxe_json_string_is(key, key_length, "target")) {
            value = fields->execution_target; capacity = sizeof(fields->execution_target);
            value_length = &fields->execution_target_length; bit = 1U;
        } else if (cxe_json_string_is(key, key_length, "runtime")) {
            value = fields->runtime; capacity = sizeof(fields->runtime);
            value_length = &fields->runtime_length; bit = 2U;
        } else if (cxe_json_string_is(key, key_length, "architecture")) {
            value = fields->architecture; capacity = sizeof(fields->architecture);
            value_length = &fields->architecture_length; bit = 4U;
        } else if (cxe_json_string_is(key, key_length, "state")) {
            value = fields->state; capacity = sizeof(fields->state);
            value_length = &fields->state_length; bit = 8U;
        }
        if (bit) {
            if ((seen & bit) || !cxe_json_read_string(cursor, value, capacity, value_length))
                return false;
            seen |= bit;
        } else if (!cxe_json_skip_value(cursor, 2U)) {
            return false;
        }
        cxe_json_skip_space(cursor);
        if (cursor->position >= cursor->size) return false;
        uint8_t separator = cursor->data[cursor->position++];
        if (separator == '}') break;
        if (separator != ',') return false;
    }
    fields->has_execution_target = (seen & 1U) != 0;
    fields->has_runtime = (seen & 2U) != 0;
    fields->has_architecture = (seen & 4U) != 0;
    fields->has_state = (seen & 8U) != 0;
    return seen == 15U;
}

static bool cxe_json_parse_manifest(const cxe_package_view_t* view,
                                    cxe_manifest_fields_t* fields) {
    cxe_json_cursor_t cursor;
    uint32_t seen = 0;
    if (!view || !fields || !view->manifest || view->manifest_size == 0 ||
        !cxe_json_valid_utf8(view->manifest, view->manifest_size)) return false;
    memset(fields, 0, sizeof(*fields));
    cursor.data = view->manifest;
    cursor.size = view->manifest_size;
    cursor.position = 0;
    if (!cxe_json_expect(&cursor, '{')) return false;
    cxe_json_skip_space(&cursor);
    if (cursor.position < cursor.size && cursor.data[cursor.position] == '}') return false;
    for (;;) {
        char key[64];
        size_t key_length = 0;
        uint64_t number = 0;
        if (!cxe_json_read_key(&cursor, key, &key_length)) return false;
        if (cxe_json_string_is(key, key_length, "format")) {
            if ((seen & 1U) || !cxe_json_read_string(&cursor, fields->format,
                    sizeof(fields->format), &fields->format_length)) return false;
            seen |= 1U; fields->has_format = true;
        } else if (cxe_json_string_is(key, key_length, "version")) {
            if ((seen & 2U) || !cxe_json_parse_number(&cursor, &number, true)) return false;
            fields->version = number;
            seen |= 2U; fields->has_version = true;
        } else if (cxe_json_string_is(key, key_length, "application")) {
            if ((seen & 4U) || !cxe_json_parse_application(&cursor, fields)) return false;
            seen |= 4U; fields->has_application = true;
        } else if (cxe_json_string_is(key, key_length, "execution")) {
            if ((seen & 8U) || !cxe_json_parse_execution(&cursor, fields)) return false;
            seen |= 8U; fields->has_execution = true;
        } else if (!cxe_json_skip_value(&cursor, 1U)) {
            return false;
        }
        cxe_json_skip_space(&cursor);
        if (cursor.position >= cursor.size) return false;
        uint8_t separator = cursor.data[cursor.position++];
        if (separator == '}') break;
        if (separator != ',') return false;
    }
    cxe_json_skip_space(&cursor);
    return cursor.position == cursor.size && fields->has_format && fields->has_version &&
           fields->has_application && cxe_json_string_is(fields->format,
                fields->format_length, "cxe");
}

static bool cxe_manifest_sha_matches(const char* text, size_t length,
                                     const uint8_t digest[32]) {
    if (!text || length != 64U || !digest) return false;
    for (size_t i = 0; i < 32U; ++i) {
        int high = cxe_json_hex_digit((uint8_t)text[i * 2U]);
        int low = cxe_json_hex_digit((uint8_t)text[i * 2U + 1U]);
        if (high < 0 || low < 0 || (uint8_t)((high << 4) | low) != digest[i]) return false;
    }
    return true;
}

cxe_status_t cxe_manifest_target(const cxe_package_view_t* view,
                                 cxe_execution_target_t* out_target) {
    cxe_manifest_fields_t fields;
    if (!view || !out_target) return CXE_STATUS_INVALID_ARGUMENT;
    *out_target = CXE_TARGET_UNKNOWN;
    if (!cxe_json_parse_manifest(view, &fields) ||
        !fields.has_source_extension || !fields.has_source_platform ||
        !fields.has_payload_size || !fields.has_payload_sha256 ||
        fields.version != view->version || fields.payload_size != view->payload_size ||
        !cxe_manifest_sha_matches(fields.payload_sha256,
                                  fields.payload_sha256_length,
                                  view->payload_sha256)) {
        return CXE_STATUS_BAD_MANIFEST;
    }

    cxe_execution_target_t target;
    const char* expected_platform;
    const char* expected_runtime;
    if (cxe_json_string_is(fields.source_extension, fields.source_extension_length, ".bin") &&
        cxe_json_string_is(fields.source_platform, fields.source_platform_length, "native-i386")) {
        target = CXE_TARGET_NATIVE_I386;
        expected_platform = "native-i386";
        expected_runtime = CXE_NATIVE_I386_RUNTIME;
    } else if (cxe_json_string_is(fields.source_extension, fields.source_extension_length, ".apk") &&
               cxe_json_string_is(fields.source_platform, fields.source_platform_length, "android")) {
        target = CXE_TARGET_ANDROID;
        expected_platform = "android";
        expected_runtime = "android-apk";
    } else if (cxe_json_string_is(fields.source_extension, fields.source_extension_length, ".exe") &&
               cxe_json_string_is(fields.source_platform, fields.source_platform_length, "windows")) {
        target = CXE_TARGET_WINDOWS;
        expected_platform = "windows";
        expected_runtime = "windows-exe";
    } else {
        return CXE_STATUS_UNSUPPORTED_TARGET;
    }

    if (view->version == CXE_FORMAT_VERSION_V1) {
        if (fields.has_execution || target == CXE_TARGET_NATIVE_I386)
            return CXE_STATUS_BAD_MANIFEST;
        *out_target = target;
        return CXE_STATUS_OK;
    }
    if (view->version != CXE_FORMAT_VERSION_V2 || !fields.has_execution ||
        !fields.has_execution_target || !fields.has_runtime ||
        !fields.has_architecture || !fields.has_state ||
        !cxe_json_string_is(fields.execution_target, fields.execution_target_length,
                            expected_platform) ||
        !cxe_json_string_is(fields.runtime, fields.runtime_length, expected_runtime)) {
        return CXE_STATUS_BAD_MANIFEST;
    }
    if (target == CXE_TARGET_NATIVE_I386) {
        if (!cxe_json_string_is(fields.architecture, fields.architecture_length, "i386") ||
            !cxe_json_string_is(fields.state, fields.state_length, CXE_NATIVE_I386_STATE))
            return CXE_STATUS_BAD_MANIFEST;
    } else if (!cxe_json_string_is(fields.state, fields.state_length, "wrapped-only") ||
               fields.architecture_length == 0) {
        return CXE_STATUS_BAD_MANIFEST;
    }
    *out_target = target;
    return CXE_STATUS_OK;
}
