#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "mini_python.h"

#define OUTPUT_CAPACITY 2048U

static char output[OUTPUT_CAPACITY];
static size_t output_size;

static void capture(void* context, const char* bytes, size_t length) {
    size_t* size = (size_t*)context;
    if (*size + length >= OUTPUT_CAPACITY) return;
    memcpy(output + *size, bytes, length);
    *size += length;
    output[*size] = '\0';
}

static mini_python_status_t run(const char* source, uint32_t* line_out) {
    output_size = 0;
    output[0] = '\0';
    return mini_python_run(source, strlen(source), capture, &output_size, line_out);
}

static void test_assignments_print_and_arithmetic(void) {
    const char* source =
        "# tiny shell script\n"
        "name = 'C_OS'\n"
        "answer = 6 * 7\n"
        "print('Hello', name)\n"
        "print(answer + 1)\n"
        "print((18 - 6) // 3)\n";
    uint32_t line = 99;
    assert(run(source, &line) == MINI_PYTHON_OK);
    assert(line == 0);
    assert(strcmp(output, "Hello C_OS\n43\n4\n") == 0);
}

static void test_escapes_comments_and_exit(void) {
    const char* source =
        "label = \"first\\nsecond\"  # comment\n"
        "print(label)\n"
        "pass\n"
        "exit()\n"
        "print('not reached')\n";
    uint32_t line = 0;
    assert(run(source, &line) == MINI_PYTHON_OK);
    assert(strcmp(output, "first\nsecond\n") == 0);
}

static void test_errors_are_bounded_and_located(void) {
    uint32_t line = 0;
    assert(run("print(missing)\n", &line) == MINI_PYTHON_NAME_ERROR);
    assert(line == 1);
    assert(run("value = 1 + 'x'\n", &line) == MINI_PYTHON_TYPE_ERROR);
    assert(line == 1);
    assert(run("value = 9 // 0\n", &line) == MINI_PYTHON_ARITHMETIC_ERROR);
    assert(line == 1);
    assert(run("value = 2\nprint(value\n", &line) == MINI_PYTHON_SYNTAX_ERROR);
    assert(line == 2);
    assert(run("exit(2)\n", &line) == MINI_PYTHON_SYNTAX_ERROR);
}

static void test_limits(void) {
    char oversized[MINI_PYTHON_MAX_SOURCE + 2U];
    memset(oversized, ' ', sizeof(oversized));
    uint32_t line = 0;
    assert(mini_python_run(oversized, sizeof(oversized), capture, &output_size, &line) ==
           MINI_PYTHON_LIMIT_ERROR);

    char long_line[300];
    memset(long_line, ' ', sizeof(long_line) - 1U);
    long_line[sizeof(long_line) - 1U] = '\0';
    assert(run(long_line, &line) == MINI_PYTHON_LIMIT_ERROR);
    assert(line == 1);
}

int main(void) {
    test_assignments_print_and_arithmetic();
    test_escapes_comments_and_exit();
    test_errors_are_bounded_and_located();
    test_limits();
    puts("mini Python subset tests passed");
    return 0;
}
