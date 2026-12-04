#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include "string.h"

/* libc entry points used by the compact MJS and optional image-decoder code.
 * Output and file I/O are intentionally inert in this freestanding GUI build. */
int putchar(int c) { return c; }
int fputc(int c, FILE* stream) { (void)stream; return c; }
int vfprintf(FILE* stream, const char* format, va_list args) {
    (void)stream; (void)format; (void)args;
    return 0;
}

int tolower(int c) {
    return (c >= 'A' && c <= 'Z') ? c + ('a' - 'A') : c;
}

double modf(double value, double* integer_part) {
    if (!integer_part) return value;
    if (value >= 9223372036854775808.0 || value <= -9223372036854775808.0) {
        *integer_part = value;
        return 0.0;
    }
    int64_t integral = (int64_t)value;
    *integer_part = (double)integral;
    return value - *integer_part;
}

char* strpbrk(const char* text, const char* accept) {
    if (!text || !accept) return NULL;
    for (; *text; text++) {
        for (const char* p = accept; *p; p++) {
            if (*text == *p) return (char*)text;
        }
    }
    return NULL;
}

/* GCC emits this helper for signed 64-bit division with a remainder on i386. */
extern int64_t __divdi3(int64_t a, int64_t b);
extern int64_t __moddi3(int64_t a, int64_t b);
int64_t __divmoddi4(int64_t a, int64_t b, int64_t* remainder) {
    if (b == 0) {
        if (remainder) *remainder = 0;
        return 0;
    }
    int64_t quotient = __divdi3(a, b);
    if (remainder) *remainder = __moddi3(a, b);
    return quotient;
}
