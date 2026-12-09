#include "ran_runtime.h"
#include "serial.h"

static void ran_stop(const char* message) {
    serial_log("Ran", message ? message : "runtime fault");
    for (;;) __asm__ volatile("cli; hlt");
}

void rn_i64_overflow(void) {
    ran_stop("checked integer overflow");
}

void rn_i64_div_zero(void) {
    ran_stop("integer division by zero");
}

int64_t rn_i64_neg(int64_t value) {
    if (value == INT64_MIN) rn_i64_overflow();
    return -value;
}

int64_t rn_i64_add(int64_t left, int64_t right) {
    int64_t result;
    if (__builtin_add_overflow(left, right, &result)) rn_i64_overflow();
    return result;
}

int64_t rn_i64_sub(int64_t left, int64_t right) {
    int64_t result;
    if (__builtin_sub_overflow(left, right, &result)) rn_i64_overflow();
    return result;
}

/* The embedded app uses only these checked scalar helpers. */
void rn_print_i64(int64_t value) { UNUSED(value); }
void rn_set_arguments(int argc, char** argv) { UNUSED(argc); UNUSED(argv); }
void rn_missing_return(const char* function_name) {
    UNUSED(function_name);
    ran_stop("Ran function ended without returning a value");
}
