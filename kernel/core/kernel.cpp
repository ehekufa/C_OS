#include "types.h"
#include "io.h"
#include "string.h"
#include "gdt.h"
#include "idt.h"
#include "multiboot.h"
#include "pmm.h"
#include "pit.h"
#include "rtc.h"
#include "pci.h"
#include "ata.h"
#include "storage.h"
#include "system_install.h"
#include "cpu.h"
#include "network.h"
#include "vbe.h"
#include "keyboard.h"
#include "mouse.h"
#include "vfs.h"
#include "paging.h"
#include "bootsplash.hpp"
#include "installer.hpp"
#include "desktop.hpp"
#include "vectras_boot_test.h"
#include "serial.h"

#if defined(VECTRAS_BOOT_TEST) || defined(SYSTEM_INSTALL_BOOT_TEST)
extern "C" void vectras_boot_test_report(const char* event) {
    serial_write("[VECTRAS-BOOT] ");
    serial_write(event);
    serial_write("\r\n");
}
#endif

#ifdef PROCESS_BOOT_TEST
#include "process.h"
#include "pe.h"
#include "cxe_format.h"
#include "mbedtls/sha256.h"
#include "stdio.h"

extern "C" {
extern const uint8_t process_smoke_exit_start[];
extern const uint8_t process_smoke_exit_end[];
extern const uint8_t process_smoke_initial_registers_start[];
extern const uint8_t process_smoke_initial_registers_end[];
extern const uint8_t process_smoke_enosys_start[];
extern const uint8_t process_smoke_enosys_end[];
extern const uint8_t process_smoke_user_page_fault_start[];
extern const uint8_t process_smoke_user_page_fault_end[];
extern const uint8_t process_smoke_user_io_start[];
extern const uint8_t process_smoke_user_io_end[];
extern const uint8_t process_smoke_invalid_opcode_start[];
extern const uint8_t process_smoke_invalid_opcode_end[];
extern const uint8_t process_smoke_sysenter_start[];
extern const uint8_t process_smoke_sysenter_end[];
extern const uint8_t process_smoke_syscall_start[];
extern const uint8_t process_smoke_syscall_end[];
extern const uint8_t process_smoke_timeout_start[];
extern const uint8_t process_smoke_timeout_end[];
}

static void process_boot_serial_init(void) {
    outb(0x3F9, 0x00);
    outb(0x3FB, 0x80);
    outb(0x3F8, 0x03);
    outb(0x3F9, 0x00);
    outb(0x3FB, 0x03);
    outb(0x3FA, 0xC7);
    outb(0x3FC, 0x0B);
}

static void process_boot_serial_putc(char c) {
    while ((inb(0x3FD) & 0x20U) == 0) {}
    outb(0x3F8, (uint8_t)c);
}

static void process_boot_serial_puts(const char* text) {
    while (*text) process_boot_serial_putc(*text++);
}

static void process_boot_serial_hex(uint32_t value) {
    static const char digits[] = "0123456789ABCDEF";
    process_boot_serial_puts("0x");
    for (int shift = 28; shift >= 0; shift -= 4) {
        process_boot_serial_putc(digits[(value >> shift) & 0xFU]);
    }
}

static void process_boot_finish(bool passed) __attribute__((noreturn));
static void process_boot_finish(bool passed) {
    cpu_cli();
    outl(0xF4, passed ? 0x10U : 0x11U); /* QEMU isa-debug-exit: 33 = pass, 35 = fail. */
    for (;;) cpu_hlt();
}

static void process_boot_case(const char* name, const uint8_t* image, const uint8_t* image_end,
                              process_stop_reason_t reason, int32_t exit_code,
                              uint32_t fault_vector, uint32_t fault_error,
                              uint32_t fault_address, uint32_t elapsed_ticks) {
    process_result_t result;
    uint32_t image_size = (uint32_t)((uintptr_t)image_end - (uintptr_t)image);
    process_boot_serial_puts("[CPL3] starting case: ");
    process_boot_serial_puts(name);
    process_boot_serial_puts("\r\n");
    bool started = process_run_native(image, image_size, 0, &result);
    /* A 1 kHz PIT interrupt can race quick payloads; zero skips exact tick matching. */
    bool ticks_match = elapsed_ticks == 0 || result.elapsed_ticks == elapsed_ticks;
    bool passed = started && result.reason == reason && result.exit_code == exit_code &&
        result.fault_vector == fault_vector && result.fault_error == fault_error &&
        result.fault_address == fault_address && ticks_match;

    process_boot_serial_puts("[CPL3] ");
    process_boot_serial_puts(name);
    process_boot_serial_puts(passed ? ": PASS\r\n" : ": FAIL\r\n");
    if (!passed) {
        process_boot_serial_puts("  reason="); process_boot_serial_hex((uint32_t)result.reason);
        process_boot_serial_puts(" start_error="); process_boot_serial_hex((uint32_t)result.start_error);
        process_boot_serial_puts(" exit="); process_boot_serial_hex((uint32_t)result.exit_code);
        process_boot_serial_puts(" vector="); process_boot_serial_hex(result.fault_vector);
        process_boot_serial_puts(" error="); process_boot_serial_hex(result.fault_error);
        process_boot_serial_puts(" cr2="); process_boot_serial_hex(result.fault_address);
        process_boot_serial_puts(" ticks="); process_boot_serial_hex(result.elapsed_ticks);
        process_boot_serial_puts("\r\n");
        process_boot_finish(false);
    }
}

static void process_boot_put16(uint8_t* bytes, uint32_t offset, uint16_t value) {
    bytes[offset] = (uint8_t)value;
    bytes[offset + 1U] = (uint8_t)(value >> 8);
}

static void process_boot_put32(uint8_t* bytes, uint32_t offset, uint32_t value) {
    bytes[offset] = (uint8_t)value;
    bytes[offset + 1U] = (uint8_t)(value >> 8);
    bytes[offset + 2U] = (uint8_t)(value >> 16);
    bytes[offset + 3U] = (uint8_t)(value >> 24);
}

static void process_boot_pe32_case(void) {
    static const uint32_t file_size = 0x400U;
    static const uint32_t pe_offset = 0x80U;
    static const uint32_t optional_offset = 0x98U;
    static const uint32_t section_offset = 0x178U;
    static const uint32_t raw_offset = 0x200U;
    uint8_t file[0x400U];
    process_result_t result;

    memset(file, 0, sizeof(file));
    file[0] = 'M'; file[1] = 'Z';
    process_boot_put32(file, 0x3CU, pe_offset);
    file[pe_offset] = 'P'; file[pe_offset + 1U] = 'E';
    process_boot_put16(file, pe_offset + 4U, PE_MACHINE_I386);
    process_boot_put16(file, pe_offset + 6U, 1U);
    process_boot_put16(file, pe_offset + 20U, 0xE0U);
    process_boot_put16(file, pe_offset + 22U, 0x0102U);
    process_boot_put16(file, optional_offset, 0x010BU);
    process_boot_put32(file, optional_offset + 16U, 0x1000U);
    process_boot_put32(file, optional_offset + 28U, PAGING_USER_BASE);
    process_boot_put32(file, optional_offset + 32U, 0x1000U);
    process_boot_put32(file, optional_offset + 36U, 0x200U);
    process_boot_put32(file, optional_offset + 56U, 0x2000U);
    process_boot_put32(file, optional_offset + 60U, 0x200U);
    process_boot_put16(file, optional_offset + 68U, PE_SUBSYSTEM_WINDOWS_CUI);
    process_boot_put32(file, optional_offset + 92U, 16U);
    memcpy(file + section_offset, ".text", 5U);
    process_boot_put32(file, section_offset + 8U, 0x200U);
    process_boot_put32(file, section_offset + 12U, 0x1000U);
    process_boot_put32(file, section_offset + 16U, 0x200U);
    process_boot_put32(file, section_offset + 20U, raw_offset);
    process_boot_put32(file, section_offset + 36U, 0x60000020U);
    file[raw_offset] = 0xB8U; /* mov eax, 7; ret */
    file[raw_offset + 1U] = 7U;
    file[raw_offset + 5U] = 0xC3U;

    process_boot_serial_puts("[CPL3] starting case: import-free PE32 returns through C_OS ABI\r\n");
    const bool started = process_run_pe32_console(file, file_size, &result);
    const bool passed = started && result.reason == PROCESS_STOP_EXITED &&
        result.exit_code == 7;
    process_boot_serial_puts(passed ? "[CPL3] PE32 return: PASS\r\n"
                                    : "[CPL3] PE32 return: FAIL\r\n");
    if (!passed) {
        process_boot_serial_puts("  reason="); process_boot_serial_hex((uint32_t)result.reason);
        process_boot_serial_puts(" start_error="); process_boot_serial_hex((uint32_t)result.start_error);
        process_boot_serial_puts(" exit="); process_boot_serial_hex((uint32_t)result.exit_code);
        process_boot_serial_puts(" vector="); process_boot_serial_hex(result.fault_vector);
        process_boot_serial_puts("\r\n");
        process_boot_finish(false);
    }
}

static void process_boot_pe32_exitprocess_case(void) {
    static const uint32_t pe_offset = 0x80U;
    static const uint32_t optional_offset = 0x98U;
    static const uint32_t section_offset = 0x178U;
    static const uint32_t text_raw = 0x200U;
    static const uint32_t idata_raw = 0x400U;
    uint8_t file[0x600U];
    process_result_t result;

    memset(file, 0, sizeof(file));
    file[0] = 'M'; file[1] = 'Z';
    process_boot_put32(file, 0x3CU, pe_offset);
    file[pe_offset] = 'P'; file[pe_offset + 1U] = 'E';
    process_boot_put16(file, pe_offset + 4U, PE_MACHINE_I386);
    process_boot_put16(file, pe_offset + 6U, 2U);
    process_boot_put16(file, pe_offset + 20U, 0xE0U);
    process_boot_put16(file, pe_offset + 22U, 0x0102U);

    process_boot_put16(file, optional_offset, 0x010BU);
    process_boot_put32(file, optional_offset + 16U, 0x1000U);
    process_boot_put32(file, optional_offset + 28U, PAGING_USER_BASE);
    process_boot_put32(file, optional_offset + 32U, 0x1000U);
    process_boot_put32(file, optional_offset + 36U, 0x200U);
    process_boot_put32(file, optional_offset + 56U, 0x3000U);
    process_boot_put32(file, optional_offset + 60U, 0x200U);
    process_boot_put16(file, optional_offset + 68U, PE_SUBSYSTEM_WINDOWS_CUI);
    process_boot_put32(file, optional_offset + 92U, 16U);
    process_boot_put32(file, optional_offset + 96U + 8U, 0x2000U);
    process_boot_put32(file, optional_offset + 96U + 12U, 40U);
    process_boot_put32(file, optional_offset + 96U + 12U * 8U, 0x2048U);
    process_boot_put32(file, optional_offset + 96U + 12U * 8U + 4U, 8U);

    memcpy(file + section_offset, ".text", 5U);
    process_boot_put32(file, section_offset + 8U, 0x200U);
    process_boot_put32(file, section_offset + 12U, 0x1000U);
    process_boot_put32(file, section_offset + 16U, 0x200U);
    process_boot_put32(file, section_offset + 20U, text_raw);
    process_boot_put32(file, section_offset + 36U, 0x60000020U);
    file[text_raw] = 0x68U; /* push 7; call [IAT]; ud2 */
    file[text_raw + 1U] = 7U;
    file[text_raw + 5U] = 0xFFU;
    file[text_raw + 6U] = 0x15U;
    process_boot_put32(file, text_raw + 7U, PAGING_USER_BASE + 0x2048U);
    file[text_raw + 11U] = 0x0FU;
    file[text_raw + 12U] = 0x0BU;

    memcpy(file + section_offset + 40U, ".idata", 6U);
    process_boot_put32(file, section_offset + 48U, 0x200U);
    process_boot_put32(file, section_offset + 52U, 0x2000U);
    process_boot_put32(file, section_offset + 56U, 0x200U);
    process_boot_put32(file, section_offset + 60U, idata_raw);
    process_boot_put32(file, section_offset + 76U, 0xC0000040U);
    process_boot_put32(file, idata_raw, 0x2040U);
    process_boot_put32(file, idata_raw + 12U, 0x2030U);
    process_boot_put32(file, idata_raw + 16U, 0x2048U);
    memcpy(file + idata_raw + 0x30U, "KERNEL32.dll", sizeof("KERNEL32.dll"));
    process_boot_put32(file, idata_raw + 0x40U, 0x2050U);
    process_boot_put32(file, idata_raw + 0x48U, 0x2050U);
    memcpy(file + idata_raw + 0x52U, "ExitProcess", sizeof("ExitProcess"));

    process_boot_serial_puts("[CPL3] starting case: PE32 KERNEL32 ExitProcess import\r\n");
    const bool started = process_run_pe32_console(file, sizeof(file), &result);
    const bool passed = started && result.reason == PROCESS_STOP_EXITED &&
        result.exit_code == 7;
    process_boot_serial_puts(passed ? "[CPL3] PE32 ExitProcess: PASS\r\n"
                                    : "[CPL3] PE32 ExitProcess: FAIL\r\n");
    if (!passed) {
        process_boot_serial_puts("  reason="); process_boot_serial_hex((uint32_t)result.reason);
        process_boot_serial_puts(" start_error="); process_boot_serial_hex((uint32_t)result.start_error);
        process_boot_serial_puts(" exit="); process_boot_serial_hex((uint32_t)result.exit_code);
        process_boot_serial_puts(" vector="); process_boot_serial_hex(result.fault_vector);
        process_boot_serial_puts("\r\n");
        process_boot_finish(false);
    }
}

typedef struct process_boot_console_capture {
    uint32_t calls;
    uint32_t bytes;
    bool valid;
} process_boot_console_capture_t;

static bool process_boot_console_write(uint32_t handle, const uint8_t* bytes,
                                      uint32_t length, void* context) {
    static const char expected[] = "Hello PE32!\n";
    process_boot_console_capture_t* capture = (process_boot_console_capture_t*)context;
    if (!capture || (!bytes && length != 0)) return false;
    capture->calls++;
    capture->bytes += length;
    if (handle != PROCESS_CONSOLE_STDOUT_HANDLE ||
        length != sizeof(expected) - 1U || memcmp(bytes, expected, sizeof(expected) - 1U) != 0) {
        capture->valid = false;
    }
    process_boot_serial_puts("[PE32 stdout] ");
    for (uint32_t i = 0; i < length; ++i) process_boot_serial_putc((char)bytes[i]);
    process_boot_serial_puts("\r\n");
    return true;
}

static void process_boot_pe32_console_case(void) {
    static const uint32_t pe_offset = 0x80U;
    static const uint32_t optional_offset = 0x98U;
    static const uint32_t section_offset = 0x178U;
    static const uint32_t text_raw = 0x200U;
    static const uint32_t idata_raw = 0x400U;
    uint8_t file[0x600U];
    process_result_t result;
    process_boot_console_capture_t capture = { 0, 0, true };

    memset(file, 0, sizeof(file));
    file[0] = 'M'; file[1] = 'Z';
    process_boot_put32(file, 0x3CU, pe_offset);
    file[pe_offset] = 'P'; file[pe_offset + 1U] = 'E';
    process_boot_put16(file, pe_offset + 4U, PE_MACHINE_I386);
    process_boot_put16(file, pe_offset + 6U, 2U);
    process_boot_put16(file, pe_offset + 20U, 0xE0U);
    process_boot_put16(file, pe_offset + 22U, 0x0102U);

    process_boot_put16(file, optional_offset, 0x010BU);
    process_boot_put32(file, optional_offset + 16U, 0x1000U);
    process_boot_put32(file, optional_offset + 28U, PAGING_USER_BASE);
    process_boot_put32(file, optional_offset + 32U, 0x1000U);
    process_boot_put32(file, optional_offset + 36U, 0x200U);
    process_boot_put32(file, optional_offset + 56U, 0x3000U);
    process_boot_put32(file, optional_offset + 60U, 0x200U);
    process_boot_put16(file, optional_offset + 68U, PE_SUBSYSTEM_WINDOWS_CUI);
    process_boot_put32(file, optional_offset + 92U, 16U);
    process_boot_put32(file, optional_offset + 96U + 8U, 0x2000U);
    process_boot_put32(file, optional_offset + 96U + 12U, 40U);
    process_boot_put32(file, optional_offset + 96U + 12U * 8U, 0x2060U);
    process_boot_put32(file, optional_offset + 96U + 12U * 8U + 4U, 16U);

    memcpy(file + section_offset, ".text", 5U);
    process_boot_put32(file, section_offset + 8U, 0x200U);
    process_boot_put32(file, section_offset + 12U, 0x1000U);
    process_boot_put32(file, section_offset + 16U, 0x200U);
    process_boot_put32(file, section_offset + 20U, text_raw);
    process_boot_put32(file, section_offset + 36U, 0x60000020U);
    uint32_t code = text_raw;
    file[code] = 0x68U;
    process_boot_put32(file, code + 1U, PROCESS_CONSOLE_STDOUT_REQUEST);
    file[code + 5U] = 0xFFU; file[code + 6U] = 0x15U;
    process_boot_put32(file, code + 7U, PAGING_USER_BASE + 0x2060U);
    file[code + 11U] = 0x6AU; file[code + 12U] = 0U;
    file[code + 13U] = 0x68U;
    process_boot_put32(file, code + 14U, PAGING_USER_BASE + 0x20B0U);
    file[code + 18U] = 0x6AU; file[code + 19U] = 12U;
    file[code + 20U] = 0x68U;
    process_boot_put32(file, code + 21U, PAGING_USER_BASE + 0x20A0U);
    file[code + 25U] = 0x50U;
    file[code + 26U] = 0xFFU; file[code + 27U] = 0x15U;
    process_boot_put32(file, code + 28U, PAGING_USER_BASE + 0x2064U);
    file[code + 32U] = 0x6AU; file[code + 33U] = 7U;
    file[code + 34U] = 0xFFU; file[code + 35U] = 0x15U;
    process_boot_put32(file, code + 36U, PAGING_USER_BASE + 0x2068U);
    file[code + 40U] = 0x0FU; file[code + 41U] = 0x0BU;

    memcpy(file + section_offset + 40U, ".idata", 6U);
    process_boot_put32(file, section_offset + 48U, 0x200U);
    process_boot_put32(file, section_offset + 52U, 0x2000U);
    process_boot_put32(file, section_offset + 56U, 0x200U);
    process_boot_put32(file, section_offset + 60U, idata_raw);
    process_boot_put32(file, section_offset + 76U, 0xC0000040U);
    process_boot_put32(file, idata_raw, 0x2040U);
    process_boot_put32(file, idata_raw + 12U, 0x2030U);
    process_boot_put32(file, idata_raw + 16U, 0x2060U);
    memcpy(file + idata_raw + 0x30U, "KERNEL32.dll", sizeof("KERNEL32.dll"));
    process_boot_put32(file, idata_raw + 0x40U, 0x2070U);
    process_boot_put32(file, idata_raw + 0x44U, 0x2080U);
    process_boot_put32(file, idata_raw + 0x48U, 0x2090U);
    process_boot_put32(file, idata_raw + 0x60U, 0x2070U);
    process_boot_put32(file, idata_raw + 0x64U, 0x2080U);
    process_boot_put32(file, idata_raw + 0x68U, 0x2090U);
    memcpy(file + idata_raw + 0x72U, "GetStdHandle", sizeof("GetStdHandle"));
    memcpy(file + idata_raw + 0x82U, "WriteFile", sizeof("WriteFile"));
    memcpy(file + idata_raw + 0x92U, "ExitProcess", sizeof("ExitProcess"));
    memcpy(file + idata_raw + 0xA0U, "Hello PE32!\n", sizeof("Hello PE32!\n"));

    process_boot_serial_puts("[CPL3] starting case: PE32 GetStdHandle/WriteFile console output\r\n");
    const bool started = process_run_pe32_console_with_output(file, sizeof(file),
        process_boot_console_write, &capture, &result);
    const bool passed = started && result.reason == PROCESS_STOP_EXITED &&
        result.exit_code == 7 && capture.valid && capture.calls == 1U && capture.bytes == 12U;
    process_boot_serial_puts(passed ? "[CPL3] PE32 console output: PASS\r\n"
                                    : "[CPL3] PE32 console output: FAIL\r\n");
    if (!passed) {
        process_boot_serial_puts("  reason="); process_boot_serial_hex((uint32_t)result.reason);
        process_boot_serial_puts(" start_error="); process_boot_serial_hex((uint32_t)result.start_error);
        process_boot_serial_puts(" exit="); process_boot_serial_hex((uint32_t)result.exit_code);
        process_boot_serial_puts(" output_calls="); process_boot_serial_hex(capture.calls);
        process_boot_serial_puts(" output_bytes="); process_boot_serial_hex(capture.bytes);
        process_boot_serial_puts("\r\n");
        process_boot_finish(false);
    }
}

static bool process_boot_sha256(const uint8_t* bytes, size_t length,
                                uint8_t digest[32]) {
    mbedtls_sha256_context context;
    mbedtls_sha256_init(&context);
    int rc = mbedtls_sha256_starts_ret(&context, 0);
    if (rc == 0) rc = mbedtls_sha256_update_ret(&context, bytes, length);
    if (rc == 0) rc = mbedtls_sha256_finish_ret(&context, digest);
    mbedtls_sha256_free(&context);
    return rc == 0;
}

static void process_boot_digest_hex(const uint8_t digest[32], char output[65]) {
    static const char digits[] = "0123456789abcdef";
    for (uint32_t i = 0; i < 32U; ++i) {
        output[i * 2U] = digits[digest[i] >> 4];
        output[i * 2U + 1U] = digits[digest[i] & 0x0FU];
    }
    output[64] = '\0';
}

static bool process_boot_native_console_write(uint32_t handle, const uint8_t* bytes,
                                               uint32_t length, void* context) {
    static const char expected[] = "Hello CXE native!\n";
    process_boot_console_capture_t* capture = (process_boot_console_capture_t*)context;
    if (!capture || (!bytes && length != 0)) return false;
    capture->calls++;
    capture->bytes += length;
    if (handle != PROCESS_CONSOLE_STDOUT_HANDLE ||
        length != sizeof(expected) - 1U || memcmp(bytes, expected, sizeof(expected) - 1U) != 0)
        capture->valid = false;
    process_boot_serial_puts("[native-i386 stdout] ");
    for (uint32_t i = 0; i < length; ++i) process_boot_serial_putc((char)bytes[i]);
    process_boot_serial_puts("\r\n");
    return true;
}

static void process_boot_cxe_native_case(void) {
    static const uint32_t message_offset = 64U;
    static const char message[] = "Hello CXE native!\n";
    uint8_t payload[96];
    uint8_t package_bytes[1024];
    char manifest[512];
    char payload_hash_hex[65];
    uint8_t manifest_hash[32];
    uint8_t payload_hash[32];
    memset(payload, 0, sizeof(payload));
    memset(package_bytes, 0, sizeof(package_bytes));

    payload[0] = 0xB8U; /* mov eax, PROCESS_SYSCALL_WRITE */
    process_boot_put32(payload, 1U, PROCESS_SYSCALL_WRITE);
    payload[5] = 0xBBU; /* mov ebx, stdout */
    process_boot_put32(payload, 6U, PROCESS_CONSOLE_STDOUT_HANDLE);
    payload[10] = 0xB9U; /* mov ecx, pointer to the embedded message */
    process_boot_put32(payload, 11U, PAGING_USER_BASE + message_offset);
    payload[15] = 0xBAU; /* mov edx, message length */
    process_boot_put32(payload, 16U, sizeof(message) - 1U);
    payload[20] = 0xCDU; payload[21] = 0x80U; /* int 0x80: write */
    payload[22] = 0xB8U; /* mov eax, PROCESS_SYSCALL_EXIT */
    process_boot_put32(payload, 23U, PROCESS_SYSCALL_EXIT);
    payload[27] = 0xBBU; /* mov ebx, exit code 7 */
    process_boot_put32(payload, 28U, 7U);
    payload[32] = 0xCDU; payload[33] = 0x80U; /* int 0x80: exit */
    memcpy(payload + message_offset, message, sizeof(message) - 1U);
    const uint32_t payload_size = message_offset + (uint32_t)sizeof(message) - 1U;

    if (!process_boot_sha256(payload, payload_size, payload_hash)) {
        process_boot_serial_puts("[CPL3] CXE native setup: SHA-256 failed\r\n");
        process_boot_finish(false);
    }
    process_boot_digest_hex(payload_hash, payload_hash_hex);
    int manifest_length = snprintf(manifest, sizeof(manifest),
        "{\"format\":\"cxe\",\"version\":2,"
        "\"application\":{\"name\":\"CPL3 smoke\","
        "\"source_file\":\"smoke.bin\",\"source_extension\":\".bin\","
        "\"source_platform\":\"native-i386\",\"payload_size\":%u,"
        "\"payload_sha256\":\"%s\"},"
        "\"execution\":{\"target\":\"native-i386\","
        "\"runtime\":\"c_os-cpl3\",\"architecture\":\"i386\","
        "\"state\":\"sandboxed\"}}",
        payload_size, payload_hash_hex);
    if (manifest_length <= 0 || (size_t)manifest_length >= sizeof(manifest) ||
        !process_boot_sha256((const uint8_t*)manifest, (size_t)manifest_length,
                             manifest_hash)) {
        process_boot_serial_puts("[CPL3] CXE native setup: manifest failed\r\n");
        process_boot_finish(false);
    }

    cxe_disk_header_t* header = (cxe_disk_header_t*)package_bytes;
    header->magic[0] = CXE_MAGIC_0;
    header->magic[1] = CXE_MAGIC_1;
    header->magic[2] = CXE_MAGIC_2;
    header->magic[3] = CXE_MAGIC_3;
    header->version = CXE_FORMAT_VERSION_V2;
    header->flags = CXE_FLAGS_V2;
    header->manifest_size = (uint32_t)manifest_length;
    header->payload_size = payload_size;
    memcpy(header->manifest_sha256, manifest_hash, sizeof(manifest_hash));
    memcpy(header->payload_sha256, payload_hash, sizeof(payload_hash));
    uint8_t* manifest_bytes = package_bytes + CXE_HEADER_BYTES;
    memcpy(manifest_bytes, manifest, (size_t)manifest_length);
    memcpy(manifest_bytes + manifest_length, payload, payload_size);
    const size_t package_size = CXE_HEADER_BYTES + (size_t)manifest_length + payload_size;

    cxe_package_view_t view;
    cxe_execution_target_t target = CXE_TARGET_UNKNOWN;
    cxe_status_t status = cxe_open(package_bytes, package_size, &view);
    if (status == CXE_STATUS_OK) status = cxe_manifest_target(&view, &target);
    if (status != CXE_STATUS_OK || target != CXE_TARGET_NATIVE_I386 ||
        view.payload_size != payload_size) {
        process_boot_serial_puts("[CPL3] CXE native validation: FAIL status=");
        process_boot_serial_hex((uint32_t)status);
        process_boot_serial_puts("\r\n");
        process_boot_finish(false);
    }

    process_boot_console_capture_t capture = { 0, 0, true };
    process_result_t result;
    process_boot_serial_puts("[CPL3] starting case: verified native-i386 CXE sys_write\r\n");
    const bool started = process_run_native_with_output(view.payload, payload_size, 0,
        process_boot_native_console_write, &capture, &result);
    const bool passed = started && result.reason == PROCESS_STOP_EXITED &&
        result.exit_code == 7 && capture.valid && capture.calls == 1U &&
        capture.bytes == sizeof(message) - 1U;
    process_boot_serial_puts(passed ? "[CPL3] native CXE sys_write/exit: PASS\r\n"
                                    : "[CPL3] native CXE sys_write/exit: FAIL\r\n");
    if (!passed) {
        process_boot_serial_puts("  reason="); process_boot_serial_hex((uint32_t)result.reason);
        process_boot_serial_puts(" start_error="); process_boot_serial_hex((uint32_t)result.start_error);
        process_boot_serial_puts(" exit="); process_boot_serial_hex((uint32_t)result.exit_code);
        process_boot_serial_puts(" output_calls="); process_boot_serial_hex(capture.calls);
        process_boot_serial_puts(" output_bytes="); process_boot_serial_hex(capture.bytes);
        process_boot_serial_puts("\r\n");
        process_boot_finish(false);
    }

    package_bytes[package_size - 1U] ^= 0x01U;
    status = cxe_open(package_bytes, package_size, &view);
    process_boot_serial_puts(status == CXE_STATUS_BAD_PAYLOAD_HASH
        ? "[CPL3] CXE tamper rejection: PASS\r\n"
        : "[CPL3] CXE tamper rejection: FAIL\r\n");
    if (status != CXE_STATUS_BAD_PAYLOAD_HASH) process_boot_finish(false);
}

static void process_boot_self_test(void) {
    process_boot_serial_init();
    process_boot_serial_puts("[CPL3] starting hardware smoke tests\r\n");
    if (!paging_is_active()) {
        process_boot_serial_puts("[CPL3] FAIL: paging/PSE unavailable\r\n");
        process_boot_finish(false);
    }

    process_boot_case("exit syscall", process_smoke_exit_start, process_smoke_exit_end,
                      PROCESS_STOP_EXITED, 42, 0, 0, 0, 0);
    process_boot_case("user entry state is sanitized",
                      process_smoke_initial_registers_start, process_smoke_initial_registers_end,
                      PROCESS_STOP_EXITED, 0, 0, 0, 0, 0);
    process_boot_case("unknown syscall returns ENOSYS",
                      process_smoke_enosys_start, process_smoke_enosys_end,
                      PROCESS_STOP_EXITED, 0, 0, 0, 0, 0);
    process_boot_case("supervisor PTE is inaccessible",
                      process_smoke_user_page_fault_start, process_smoke_user_page_fault_end,
                      PROCESS_STOP_FAULTED, 0, 14, 5, PAGING_USER_BASE + PAGING_PAGE_SIZE, 0);
    process_boot_case("user I/O is denied", process_smoke_user_io_start, process_smoke_user_io_end,
                      PROCESS_STOP_FAULTED, 0, 13, 0, 0, 0);
    const cpu_info_t* cpu = cpu_get_info();
    uint32_t sysenter_fault = cpu && (cpu->features_edx & (1U << 11))
        ? PROCESS_FAULT_SYSENTER : 6U;
    process_boot_case("SYSENTER is contained",
                      process_smoke_sysenter_start, process_smoke_sysenter_end,
                      PROCESS_STOP_FAULTED, 0, sysenter_fault, 0, 0, 0);
    process_boot_case("SYSCALL cannot enter the kernel",
                      process_smoke_syscall_start, process_smoke_syscall_end,
                      PROCESS_STOP_FAULTED, 0, 6, 0, 0, 0);
    process_boot_case("invalid opcode is isolated",
                      process_smoke_invalid_opcode_start, process_smoke_invalid_opcode_end,
                      PROCESS_STOP_FAULTED, 0, 6, 0, 0, 0);
    process_boot_case("PIT timeout", process_smoke_timeout_start, process_smoke_timeout_end,
                      PROCESS_STOP_TIMED_OUT, 0, 0, 0, 0, PROCESS_EXECUTION_MAX_TICKS);
    process_boot_pe32_case();
    process_boot_pe32_exitprocess_case();
    process_boot_pe32_console_case();
    process_boot_cxe_native_case();

    process_boot_serial_puts("[CPL3] all hardware smoke tests passed\r\n");
    process_boot_finish(true);
}
#endif

#ifdef STORAGE_BOOT_TEST
static void storage_test_serial_init(void) {
    outb(0x3F9, 0x00);
    outb(0x3FB, 0x80);
    outb(0x3F8, 0x03);
    outb(0x3F9, 0x00);
    outb(0x3FB, 0x03);
    outb(0x3FA, 0xC7);
    outb(0x3FC, 0x0B);
}

static void storage_test_serial_puts(const char* text) {
    while (*text) {
        while ((inb(0x3FD) & 0x20U) == 0) {}
        outb(0x3F8, (uint8_t)*text++);
    }
}

static void storage_test_finish(bool passed) __attribute__((noreturn));
static void storage_test_finish(bool passed) {
    storage_test_serial_puts(passed ? "[ATA-PERSIST] PASS\r\n" : "[ATA-PERSIST] FAIL\r\n");
    cpu_cli();
    outl(0xF4, passed ? 0x10U : 0x11U);
    for (;;) cpu_hlt();
}

static void storage_boot_self_test(void) {
    static const char marker[] = "C_OS ATA PIO persistence smoke test\n";
    static const char locale_config[] =
        "LANG=en_US.UTF-8\nREGION=US\nKEYBOARD=us\nPROFILE_NAME=Storage Test\n";
    static const char appearance_config[] = "DARK_MODE=1\nACCENT=3\nWALLPAPER=2\n";
    storage_test_serial_init();
    storage_test_serial_puts("[ATA-PERSIST] checking ATA PIO and C_OSFS\r\n");
    if (!storage_get_drive()) storage_test_finish(false);

    storage_state_t state = storage_get_state();
    if (state == STORAGE_STATE_BLANK) {
        int user_dir = vfs_resolve("/home/user", 0);
        int etc_dir = vfs_resolve("/etc", 0);
        if (user_dir < 0 || etc_dir < 0 ||
            vfs_create_file(user_dir, "storage-smoke.txt", marker) < 0 ||
            vfs_create_file(etc_dir, "locale.conf", locale_config) < 0 ||
            vfs_create_file(etc_dir, "appearance.conf", appearance_config) < 0 ||
            !vfs_sync() || storage_get_state() != STORAGE_STATE_MOUNTED ||
            storage_get_generation() == 0) {
            storage_test_finish(false);
        }
        storage_test_serial_puts("[ATA-PERSIST] initial files and preferences committed\r\n");
        storage_test_finish(true);
    }

    if (state == STORAGE_STATE_MOUNTED) {
        int marker_idx = vfs_resolve("/home/user/storage-smoke.txt", 0);
        const vfs_node_t* node = vfs_get_node(marker_idx);
        int locale_idx = vfs_resolve("/etc/locale.conf", 0);
        const vfs_node_t* locale = vfs_get_node(locale_idx);
        int appearance_idx = vfs_resolve("/etc/appearance.conf", 0);
        const vfs_node_t* appearance = vfs_get_node(appearance_idx);
        if (!node || node->type != VFS_TYPE_FILE ||
            (node->flags & VFS_NODE_FLAG_BINARY) != 0 ||
            node->size != sizeof(marker) - 1U ||
            memcmp(node->data, marker, sizeof(marker) - 1U) != 0 ||
            !locale || locale->type != VFS_TYPE_FILE ||
            locale->size != sizeof(locale_config) - 1U ||
            memcmp(locale->data, locale_config, sizeof(locale_config) - 1U) != 0 ||
            !appearance || appearance->type != VFS_TYPE_FILE ||
            appearance->size != sizeof(appearance_config) - 1U ||
            memcmp(appearance->data, appearance_config, sizeof(appearance_config) - 1U) != 0) {
            storage_test_finish(false);
        }
        storage_test_serial_puts("[ATA-PERSIST] reboot restored files and preferences\r\n");
        storage_test_finish(true);
    }
    storage_test_finish(false);
}
#endif

/* ==================== Freestanding C++ Runtime Support ==================== */

void* operator new(size_t size) {
    return kmalloc(size);
}

void* operator new[](size_t size) {
    return kmalloc(size);
}

void operator delete(void* ptr) noexcept {
    kfree(ptr);
}

void operator delete(void* ptr, size_t size) noexcept {
    (void)size;
    kfree(ptr);
}

void operator delete[](void* ptr) noexcept {
    kfree(ptr);
}

void operator delete[](void* ptr, size_t size) noexcept {
    (void)size;
    kfree(ptr);
}

extern "C" void __cxa_pure_virtual() {
    for (;;) cpu_hlt();
}

typedef void (*ctor_func_t)();
extern "C" ctor_func_t __init_array_start[];
extern "C" ctor_func_t __init_array_end[];

static void run_global_constructors() {
    for (ctor_func_t* fn = __init_array_start; fn < __init_array_end; fn++) {
        if (*fn) (*fn)();
    }
}

static uint32_t detect_multiboot_ram_kb(uint32_t magic, uint32_t mbi_addr) {
    if (magic == MULTIBOOT1_BOOTLOADER_MAGIC && mbi_addr != 0) {
        const multiboot1_info_t* mbi = (const multiboot1_info_t*)(uintptr_t)mbi_addr;
        if (mbi->flags & 0x01) {
            return 1024U + mbi->mem_upper;
        }
    } else if (magic == MULTIBOOT2_BOOTLOADER_MAGIC && mbi_addr != 0) {
        const uint8_t* ptr = (const uint8_t*)(uintptr_t)(mbi_addr + 8);
        uint32_t total = *(const uint32_t*)(uintptr_t)mbi_addr;
        const uint8_t* end = (const uint8_t*)(uintptr_t)(mbi_addr + total);
        while (ptr + sizeof(mb2_tag_t) <= end) {
            const mb2_tag_t* tag = (const mb2_tag_t*)ptr;
            if (tag->type == 0) break;
            if (tag->type == 4) {
                const mb2_tag_basic_meminfo_t* mem = (const mb2_tag_basic_meminfo_t*)ptr;
                return 1024U + mem->mem_upper;
            }
            uint32_t step = (tag->size + 7U) & ~7U;
            if (step == 0) break;
            ptr += step;
        }
    }
    return 256U * 1024U; /* Default 256 MiB */
}

static void vga_text_fallback(const char* msg) {
    volatile uint16_t* vga = (volatile uint16_t*)0xB8000;
    for (int i = 0; i < 80 * 25; i++) vga[i] = 0x1F20;
    for (int i = 0; msg[i]; i++) {
        vga[80 + 2 + i] = (uint16_t)(0x1F00U | (uint8_t)msg[i]);
    }
}

/* ==================== Bare-Metal Kernel Entry Point ==================== */

extern "C" void kmain(uint32_t mb_magic, uint32_t mb_addr) {
    serial_log("BOOT", "boot-start");
#if defined(__x86_64__)
    serial_log("BOOT", "arch-x86_64");
#else
    serial_log("BOOT", "arch-i386");
#endif
    gdt_init();
    idt_init();
    serial_log("BOOT", "idt-ready");
    vectras_boot_test_report("idt-ready");

    system_install_capture_multiboot(mb_magic, mb_addr);
    uint32_t ram_kb = detect_multiboot_ram_kb(mb_magic, mb_addr);
    memory_init(ram_kb, system_install_reserved_memory_end());
    run_global_constructors();

    cpu_detect();
    const cpu_info_t* cpu = cpu_get_info();
#if defined(__x86_64__)
    if (!paging_init(cpu ? cpu->features_edx : 0))
        serial_log("MEM", "x86_64-bootstrap-paging-attach-failed");
    else
        serial_log("MEM", "x86_64-bootstrap-PML4-ready");
#else
    (void)paging_init(cpu ? cpu->features_edx : 0);
#endif
    pit_init(1000);
#ifdef PROCESS_BOOT_TEST
    cpu_sti();
    process_boot_self_test();
#endif
    pci_init();
    ata_init();
    vfs_init();
    storage_init();
    serial_log("BOOT", "storage-ready");
    if (storage_is_installed_system()) {
        serial_log("BOOT", "installed-system-detected");
        vectras_boot_test_report("installed-system-detected");
    }
    vectras_boot_test_report("storage-ready");
#if defined(STORAGE_BOOT_TEST) || defined(VECTRAS_BOOT_TEST)
    /* Test boots need a stable view of blank-disk persistence before setup. */
    while (storage_get_state() == STORAGE_STATE_SCANNING) storage_poll();
#endif
#ifdef STORAGE_BOOT_TEST
    storage_boot_self_test();
#endif

    if (!vbe_init(mb_magic, mb_addr)) {
        serial_log("BOOT", "vbe-init-failed");
        vectras_boot_test_report("vbe-init-failed");
        vga_text_fallback("C_OS Error: VESA VBE / Bochs BGA linear framebuffer not available.");
        for (;;) cpu_hlt();
    }
    serial_log("BOOT", "vbe-ready");
    vectras_boot_test_report("vbe-ready");

    const vbe_mode_t* mode = vbe_get_mode();
    keyboard_init();
    serial_log("BOOT", "keyboard-ready");
    vectras_boot_test_report("keyboard-ready");
    mouse_init((int32_t)mode->width, (int32_t)mode->height);
    serial_log("BOOT", "mouse-ready");
    vectras_boot_test_report("mouse-ready");

    /* Enable hardware interrupts (PIT 1000Hz, PS/2 Keyboard, PS/2 Mouse) */
    cpu_sti();
    serial_log("BOOT", "display-input-ready");
    vectras_boot_test_report("display-input-ready");

    /* Load saved locale preferences, then show a short splash with optional F2 setup. */
    cos_installer::load_boot_preferences();
    bool setup_requested = cos_bootsplash::run((int)mode->width, (int)mode->height);
#ifdef VECTRAS_BOOT_TEST
    /* Keep the scripted first-run setup path covered in the boot smoke test. */
    setup_requested = true;
#endif
#ifdef SYSTEM_INSTALL_BOOT_TEST
    setup_requested = true;
#endif
    serial_log("BOOT", "bootsplash-done");
    vectras_boot_test_report("bootsplash-done");

    serial_log("BOOT", "installer-start");
    if (setup_requested) {
        cos_installer::run_installer((int)mode->width, (int)mode->height);
    } else {
        serial_log("BOOT", "installer-skipped");
        vectras_boot_test_report("installer-skipped");
    }
    serial_log("BOOT", "installer-done");
    vectras_boot_test_report("installer-done");

    /* Keep first-run region/account setup, but avoid the longer installer unless F2 was requested. */
    cos_installer::run_oobe((int)mode->width, (int)mode->height);
    serial_log("BOOT", "oobe-done");
    vectras_boot_test_report("oobe-done");

    /* Optional network probing now starts after the desktop's first frame. */

    /* Initialize & run the Xfce-inspired C_OS desktop environment. */
    serial_log("BOOT", "desktop-init-start");
    cos_desktop::init((int)mode->width, (int)mode->height);
    serial_log("BOOT", "desktop-init-done");
    vectras_boot_test_report("desktop-init");
    cos_desktop::run_loop();
}
