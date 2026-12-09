#include "mini_python.h"
#ifdef MINI_PYTHON_HOST_TEST
#include <string.h>
#else
#include "string.h"
#endif

#define MINI_PYTHON_LINE_MAX 256U
#define MINI_PYTHON_VARIABLES 16U
#define MINI_PYTHON_NAME_MAX 32U
#define MINI_PYTHON_STRING_MAX 96U

typedef struct mini_value {
    bool is_string;
    int32_t integer;
    char string[MINI_PYTHON_STRING_MAX];
} mini_value_t;

typedef struct mini_variable {
    bool used;
    char name[MINI_PYTHON_NAME_MAX];
    mini_value_t value;
} mini_variable_t;

typedef struct mini_parser {
    const char* cursor;
    mini_variable_t variables[MINI_PYTHON_VARIABLES];
    uint32_t variable_count;
    mini_python_status_t status;
} mini_parser_t;

static void skip_spaces(mini_parser_t* parser) {
    while (*parser->cursor == ' ' || *parser->cursor == '\t') ++parser->cursor;
}

static bool identifier_start(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static bool identifier_continue(char c) {
    return identifier_start(c) || (c >= '0' && c <= '9');
}

static bool parse_identifier(mini_parser_t* parser, char* output, size_t capacity) {
    if (!identifier_start(*parser->cursor) || capacity < 2) return false;
    size_t length = 0;
    while (identifier_continue(*parser->cursor)) {
        if (length + 1 >= capacity) {
            parser->status = MINI_PYTHON_LIMIT_ERROR;
            return false;
        }
        output[length++] = *parser->cursor++;
    }
    output[length] = '\0';
    return true;
}

static mini_variable_t* find_variable(mini_parser_t* parser, const char* name) {
    for (uint32_t i = 0; i < parser->variable_count; ++i) {
        if (parser->variables[i].used && strcmp(parser->variables[i].name, name) == 0)
            return &parser->variables[i];
    }
    return NULL;
}

static bool parse_string(mini_parser_t* parser, mini_value_t* value) {
    const char quote = *parser->cursor++;
    size_t length = 0;
    value->is_string = true;
    value->integer = 0;
    value->string[0] = '\0';
    while (*parser->cursor && *parser->cursor != quote) {
        char c = *parser->cursor++;
        if (c == '\\') {
            if (!*parser->cursor) {
                parser->status = MINI_PYTHON_SYNTAX_ERROR;
                return false;
            }
            c = *parser->cursor++;
            switch (c) {
                case 'n': c = '\n'; break;
                case 'r': c = '\r'; break;
                case 't': c = '\t'; break;
                case '\\': case '\'': case '"': break;
                default:
                    parser->status = MINI_PYTHON_SYNTAX_ERROR;
                    return false;
            }
        }
        if (length + 1 >= sizeof(value->string)) {
            parser->status = MINI_PYTHON_LIMIT_ERROR;
            return false;
        }
        value->string[length++] = c;
    }
    if (*parser->cursor != quote) {
        parser->status = MINI_PYTHON_SYNTAX_ERROR;
        return false;
    }
    ++parser->cursor;
    value->string[length] = '\0';
    return true;
}

static bool parse_number(mini_parser_t* parser, mini_value_t* value) {
    uint32_t number = 0;
    if (*parser->cursor < '0' || *parser->cursor > '9') return false;
    while (*parser->cursor >= '0' && *parser->cursor <= '9') {
        uint32_t digit = (uint32_t)(*parser->cursor++ - '0');
        if (number > ((uint32_t)INT32_MAX - digit) / 10U) {
            parser->status = MINI_PYTHON_ARITHMETIC_ERROR;
            return false;
        }
        number = number * 10U + digit;
    }
    value->is_string = false;
    value->integer = (int32_t)number;
    value->string[0] = '\0';
    return true;
}

static bool parse_expression(mini_parser_t* parser, mini_value_t* value);

static bool parse_factor(mini_parser_t* parser, mini_value_t* value) {
    skip_spaces(parser);
    if (*parser->cursor == '+' || *parser->cursor == '-') {
        char sign = *parser->cursor++;
        if (!parse_factor(parser, value)) return false;
        if (value->is_string) {
            parser->status = MINI_PYTHON_TYPE_ERROR;
            return false;
        }
        if (sign == '-') {
            if (value->integer == INT32_MIN) {
                parser->status = MINI_PYTHON_ARITHMETIC_ERROR;
                return false;
            }
            value->integer = -value->integer;
        }
        return true;
    }
    if (*parser->cursor == '\'' || *parser->cursor == '"')
        return parse_string(parser, value);
    if (*parser->cursor >= '0' && *parser->cursor <= '9')
        return parse_number(parser, value);
    if (*parser->cursor == '(') {
        ++parser->cursor;
        if (!parse_expression(parser, value)) return false;
        skip_spaces(parser);
        if (*parser->cursor != ')') {
            parser->status = MINI_PYTHON_SYNTAX_ERROR;
            return false;
        }
        ++parser->cursor;
        return true;
    }
    if (identifier_start(*parser->cursor)) {
        char name[MINI_PYTHON_NAME_MAX];
        if (!parse_identifier(parser, name, sizeof(name))) return false;
        mini_variable_t* variable = find_variable(parser, name);
        if (!variable) {
            parser->status = MINI_PYTHON_NAME_ERROR;
            return false;
        }
        *value = variable->value;
        return true;
    }
    parser->status = MINI_PYTHON_SYNTAX_ERROR;
    return false;
}

static bool apply_product(mini_parser_t* parser, mini_value_t* left,
                          char operation, const mini_value_t* right) {
    if (left->is_string || right->is_string) {
        parser->status = MINI_PYTHON_TYPE_ERROR;
        return false;
    }
    if (operation == '*') {
        int64_t product = (int64_t)left->integer * (int64_t)right->integer;
        if (product < INT32_MIN || product > INT32_MAX) {
            parser->status = MINI_PYTHON_ARITHMETIC_ERROR;
            return false;
        }
        left->integer = (int32_t)product;
        return true;
    }
    if (right->integer == 0) {
        parser->status = MINI_PYTHON_ARITHMETIC_ERROR;
        return false;
    }
    if (left->integer == INT32_MIN && right->integer == -1) {
        parser->status = MINI_PYTHON_ARITHMETIC_ERROR;
        return false;
    }
    left->integer /= right->integer;
    return true;
}

static bool parse_term(mini_parser_t* parser, mini_value_t* value) {
    if (!parse_factor(parser, value)) return false;
    for (;;) {
        skip_spaces(parser);
        char operation = 0;
        if (*parser->cursor == '*') {
            operation = '*';
            ++parser->cursor;
        } else if (parser->cursor[0] == '/' && parser->cursor[1] == '/') {
            operation = '/';
            parser->cursor += 2;
        } else {
            return true;
        }
        mini_value_t right;
        if (!parse_factor(parser, &right) ||
            !apply_product(parser, value, operation, &right)) return false;
    }
}

static bool apply_sum(mini_parser_t* parser, mini_value_t* left,
                      char operation, const mini_value_t* right) {
    if (operation == '+' && left->is_string && right->is_string) {
        size_t left_size = strlen(left->string);
        size_t right_size = strlen(right->string);
        if (left_size + right_size >= sizeof(left->string)) {
            parser->status = MINI_PYTHON_LIMIT_ERROR;
            return false;
        }
        memcpy(left->string + left_size, right->string, right_size + 1U);
        return true;
    }
    if (left->is_string || right->is_string) {
        parser->status = MINI_PYTHON_TYPE_ERROR;
        return false;
    }
    int64_t result = operation == '+'
        ? (int64_t)left->integer + right->integer
        : (int64_t)left->integer - right->integer;
    if (result < INT32_MIN || result > INT32_MAX) {
        parser->status = MINI_PYTHON_ARITHMETIC_ERROR;
        return false;
    }
    left->integer = (int32_t)result;
    return true;
}

static bool parse_expression(mini_parser_t* parser, mini_value_t* value) {
    if (!parse_term(parser, value)) return false;
    for (;;) {
        skip_spaces(parser);
        char operation = *parser->cursor;
        if (operation != '+' && operation != '-') return true;
        ++parser->cursor;
        mini_value_t right;
        if (!parse_term(parser, &right) ||
            !apply_sum(parser, value, operation, &right)) return false;
    }
}

static void emit_bytes(mini_python_emit_fn emit, void* context,
                       const char* text, size_t length) {
    if (emit && length) emit(context, text, length);
}

static void emit_integer(mini_python_emit_fn emit, void* context, int32_t value) {
    char buffer[16];
    size_t length = 0;
    uint32_t magnitude;
    if (value < 0) {
        emit_bytes(emit, context, "-", 1);
        magnitude = (uint32_t)(-(value + 1)) + 1U;
    } else {
        magnitude = (uint32_t)value;
    }
    do {
        buffer[length++] = (char)('0' + magnitude % 10U);
        magnitude /= 10U;
    } while (magnitude && length < sizeof(buffer));
    while (length) {
        char digit = buffer[--length];
        emit_bytes(emit, context, &digit, 1);
    }
}

static void emit_value(mini_python_emit_fn emit, void* context,
                       const mini_value_t* value) {
    if (value->is_string) {
        emit_bytes(emit, context, value->string, strlen(value->string));
    } else {
        emit_integer(emit, context, value->integer);
    }
}

static void strip_comment(char* line) {
    char quote = 0;
    bool escaped = false;
    for (char* p = line; *p; ++p) {
        if (escaped) { escaped = false; continue; }
        if (*p == '\\' && quote) { escaped = true; continue; }
        if (quote) {
            if (*p == quote) quote = 0;
        } else if (*p == '\'' || *p == '"') {
            quote = *p;
        } else if (*p == '#') {
            *p = '\0';
            return;
        }
    }
}

static void trim_line(char* line) {
    size_t size = strlen(line);
    size_t start = 0;
    while (start < size && (line[start] == ' ' || line[start] == '\t')) ++start;
    while (size > start && (line[size - 1] == ' ' || line[size - 1] == '\t')) --size;
    if (start) memmove(line, line + start, size - start);
    line[size - start] = '\0';
}

static bool line_is(const char* line, const char* keyword) {
    size_t n = strlen(keyword);
    return strncmp(line, keyword, n) == 0 &&
        (line[n] == '\0' || line[n] == '(' || line[n] == ' ' || line[n] == '\t');
}

static bool run_print(mini_parser_t* parser, mini_python_emit_fn emit, void* context) {
    parser->cursor += 5;
    skip_spaces(parser);
    if (*parser->cursor != '(') {
        parser->status = MINI_PYTHON_SYNTAX_ERROR;
        return false;
    }
    ++parser->cursor;
    skip_spaces(parser);
    if (*parser->cursor != ')') {
        bool first = true;
        for (;;) {
            mini_value_t value;
            if (!parse_expression(parser, &value)) return false;
            if (!first) emit_bytes(emit, context, " ", 1);
            emit_value(emit, context, &value);
            first = false;
            skip_spaces(parser);
            if (*parser->cursor != ',') break;
            ++parser->cursor;
            skip_spaces(parser);
        }
    }
    if (*parser->cursor != ')') {
        parser->status = MINI_PYTHON_SYNTAX_ERROR;
        return false;
    }
    ++parser->cursor;
    skip_spaces(parser);
    if (*parser->cursor != '\0') {
        parser->status = MINI_PYTHON_SYNTAX_ERROR;
        return false;
    }
    emit_bytes(emit, context, "\n", 1);
    return true;
}

static bool run_assignment(mini_parser_t* parser) {
    char name[MINI_PYTHON_NAME_MAX];
    if (!parse_identifier(parser, name, sizeof(name))) {
        if (parser->status == MINI_PYTHON_OK) parser->status = MINI_PYTHON_SYNTAX_ERROR;
        return false;
    }
    skip_spaces(parser);
    if (*parser->cursor != '=' || parser->cursor[1] == '=') {
        parser->status = MINI_PYTHON_SYNTAX_ERROR;
        return false;
    }
    ++parser->cursor;
    mini_value_t value;
    if (!parse_expression(parser, &value)) return false;
    skip_spaces(parser);
    if (*parser->cursor != '\0') {
        parser->status = MINI_PYTHON_SYNTAX_ERROR;
        return false;
    }

    mini_variable_t* variable = find_variable(parser, name);
    if (!variable) {
        if (parser->variable_count >= MINI_PYTHON_VARIABLES) {
            parser->status = MINI_PYTHON_LIMIT_ERROR;
            return false;
        }
        variable = &parser->variables[parser->variable_count++];
        memset(variable, 0, sizeof(*variable));
        variable->used = true;
        size_t length = strlen(name);
        memcpy(variable->name, name, length + 1U);
    }
    variable->value = value;
    return true;
}

mini_python_status_t mini_python_run(const char* source, size_t source_size,
                                     mini_python_emit_fn emit, void* context,
                                     uint32_t* error_line_out) {
    if (error_line_out) *error_line_out = 0;
    if ((!source && source_size) || source_size > MINI_PYTHON_MAX_SOURCE)
        return MINI_PYTHON_LIMIT_ERROR;

    mini_parser_t parser;
    memset(&parser, 0, sizeof(parser));
    parser.status = MINI_PYTHON_OK;
    uint32_t line_number = 1;
    size_t cursor = 0;
    char line[MINI_PYTHON_LINE_MAX];

    while (cursor < source_size) {
        size_t start = cursor;
        while (cursor < source_size && source[cursor] != '\n' && source[cursor] != '\r') {
            if (source[cursor] == '\0') {
                if (error_line_out) *error_line_out = line_number;
                return MINI_PYTHON_SYNTAX_ERROR;
            }
            ++cursor;
        }
        size_t length = cursor - start;
        if (length >= sizeof(line)) {
            if (error_line_out) *error_line_out = line_number;
            return MINI_PYTHON_LIMIT_ERROR;
        }
        memcpy(line, source + start, length);
        line[length] = '\0';
        if (cursor < source_size && source[cursor] == '\r') ++cursor;
        if (cursor < source_size && source[cursor] == '\n') ++cursor;

        strip_comment(line);
        trim_line(line);
        if (line[0] && strcmp(line, "pass") != 0) {
            if (line_is(line, "exit")) {
                if (strcmp(line, "exit()") != 0) {
                    if (error_line_out) *error_line_out = line_number;
                    return MINI_PYTHON_SYNTAX_ERROR;
                }
                return MINI_PYTHON_OK;
            }
            parser.cursor = line;
            parser.status = MINI_PYTHON_OK;
            bool ok = line_is(line, "print")
                ? run_print(&parser, emit, context)
                : run_assignment(&parser);
            if (!ok) {
                if (error_line_out) *error_line_out = line_number;
                return parser.status == MINI_PYTHON_OK
                    ? MINI_PYTHON_SYNTAX_ERROR : parser.status;
            }
        }
        ++line_number;
    }
    return MINI_PYTHON_OK;
}

const char* mini_python_status_name(mini_python_status_t status) {
    switch (status) {
        case MINI_PYTHON_OK: return "ok";
        case MINI_PYTHON_SYNTAX_ERROR: return "SyntaxError";
        case MINI_PYTHON_NAME_ERROR: return "NameError";
        case MINI_PYTHON_TYPE_ERROR: return "TypeError";
        case MINI_PYTHON_ARITHMETIC_ERROR: return "ArithmeticError";
        case MINI_PYTHON_LIMIT_ERROR: return "LimitError";
        default: return "RuntimeError";
    }
}
