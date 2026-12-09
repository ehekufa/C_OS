#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <float.h>

int cos_snprintf(char* buffer, size_t capacity, const char* format, ...);
int cos_vsnprintf(char* buffer, size_t capacity, const char* format, va_list args);
int cos_sprintf(char* buffer, const char* format, ...);

static int fail(const char* label, const char* expected, const char* actual,
                int expected_count, int actual_count) {
    fprintf(stderr, "%s: expected [%s] (%d), got [%s] (%d)\n",
            label, expected, expected_count, actual, actual_count);
    return 1;
}

#define CHECK_FORMAT(label, format, ...) do { \
    char expected[256]; \
    char actual[256]; \
    int expected_count = snprintf(expected, sizeof(expected), format, __VA_ARGS__); \
    int actual_count = cos_snprintf(actual, sizeof(actual), format, __VA_ARGS__); \
    if (expected_count != actual_count || strcmp(expected, actual) != 0) \
        return fail(label, expected, actual, expected_count, actual_count); \
} while (0)

static int check_large_fixed(double value) {
    for (int precision = 0; precision <= 12; ++precision) {
        char format[16];
        char expected[384];
        char actual[384];
        snprintf(format, sizeof(format), "%%.%df", precision);
        int expected_count = snprintf(expected, sizeof(expected), format, value);
        int actual_count = cos_snprintf(actual, sizeof(actual), format, value);
        if (expected_count != actual_count || strcmp(expected, actual) != 0)
            return fail("large fixed float", expected, actual,
                        expected_count, actual_count);
    }
    return 0;
}

static int host_vformat(char* buffer, size_t capacity, const char* format, ...) {
    va_list args;
    va_start(args, format);
    int result = vsnprintf(buffer, capacity, format, args);
    va_end(args);
    return result;
}

static int custom_vformat(char* buffer, size_t capacity, const char* format, ...) {
    va_list args;
    va_start(args, format);
    int result = cos_vsnprintf(buffer, capacity, format, args);
    va_end(args);
    return result;
}

int main(void) {
    CHECK_FORMAT("clock/date", "%02u:%02u %04u", 9U, 7U, 2026U);
    CHECK_FORMAT("signed padding", "%+08d", -42);
    CHECK_FORMAT("alternate octal", "%#.3o", 1U);
    CHECK_FORMAT("alternate zero octal", "%#.0o", 0U);
    CHECK_FORMAT("alternate hex", "%#08x", 0x12U);
    CHECK_FORMAT("integer lengths", "%hhu %hu %ld %llu", 255, 65535,
                 -234L, 18446744073709551615ULL);
    CHECK_FORMAT("bounded string", "%10.3s", "abcdef");
    CHECK_FORMAT("string precision zero", "%.*s", 0, "not emitted");
    CHECK_FORMAT("fixed float", "%+08.2f", -3.14);
    CHECK_FORMAT("fixed rounding", "%.0f", 2.5);
    CHECK_FORMAT("scientific carry", "%.2e", 9.999);
    CHECK_FORMAT("scientific precision carry", "%.8e", 123456789.5);
    CHECK_FORMAT("general integer zeroes", "%.3g", 100.0);
    CHECK_FORMAT("general rounding carry", "%.3g", 9999.5);
    CHECK_FORMAT("general small exponent", "%.6g", 0.00001);
    CHECK_FORMAT("alternate float", "%#.0f", 2.0);
    CHECK_FORMAT("special floats", "%F %E", NAN, INFINITY);

    char truncated_expected[5];
    char truncated_actual[5];
    int expected_count = snprintf(truncated_expected, sizeof(truncated_expected), "%s", "abcdef");
    int actual_count = cos_snprintf(truncated_actual, sizeof(truncated_actual), "%s", "abcdef");
    if (expected_count != actual_count || strcmp(truncated_expected, truncated_actual) != 0)
        return fail("truncated buffer", truncated_expected, truncated_actual,
                    expected_count, actual_count);

    char expected[256];
    char actual[256];
    expected_count = sprintf(expected, "formatted %u", 17U);
    actual_count = cos_sprintf(actual, "formatted %u", 17U);
    if (expected_count != actual_count || strcmp(expected, actual) != 0)
        return fail("sprintf", expected, actual, expected_count, actual_count);

    expected_count = host_vformat(expected, sizeof(expected), "%#x:%g", 0x2aU, 0.125);
    actual_count = custom_vformat(actual, sizeof(actual), "%#x:%g", 0x2aU, 0.125);
    if (expected_count != actual_count || strcmp(expected, actual) != 0)
        return fail("va_list formatting", expected, actual, expected_count, actual_count);

    expected_count = snprintf(NULL, 0, "%u/%s", 42U, "count only");
    actual_count = cos_snprintf(NULL, 0, "%u/%s", 42U, "count only");
    if (expected_count != actual_count)
        return fail("zero-capacity count", "", "", expected_count, actual_count);

    if (check_large_fixed(0x1.fffffffffffffp63) ||
        check_large_fixed(0x1p64) ||
        check_large_fixed(0x1.0000000000001p64) ||
        check_large_fixed(DBL_MAX) ||
        check_large_fixed(-DBL_MAX)) return 1;

    puts("freestanding stdio formatter tests passed");
    return 0;
}
