#ifndef COS_MINI_PYTHON_H
#define COS_MINI_PYTHON_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MINI_PYTHON_MAX_SOURCE 8192U

typedef enum mini_python_status {
    MINI_PYTHON_OK = 0,
    MINI_PYTHON_SYNTAX_ERROR,
    MINI_PYTHON_NAME_ERROR,
    MINI_PYTHON_TYPE_ERROR,
    MINI_PYTHON_ARITHMETIC_ERROR,
    MINI_PYTHON_LIMIT_ERROR
} mini_python_status_t;

typedef void (*mini_python_emit_fn)(void* context, const char* bytes, size_t length);

/*
 * Small, memory-bounded Python-like runner for shell examples (not CPython).
 * Supports comments, pass/exit(), integer and quoted-string assignments,
 * arithmetic (+, -, *, //), and print(...). No imports, filesystem access,
 * loops, or dynamic code execution are provided.
 */
mini_python_status_t mini_python_run(const char* source, size_t source_size,
                                     mini_python_emit_fn emit, void* context,
                                     uint32_t* error_line_out);
const char* mini_python_status_name(mini_python_status_t status);

#ifdef __cplusplus
}
#endif

#endif
