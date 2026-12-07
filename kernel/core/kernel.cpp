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

    /* Run the interactive Live setup flow before the boot animation. */
    serial_log("BOOT", "installer-start");
    cos_installer::run_installer((int)mode->width, (int)mode->height);
    serial_log("BOOT", "installer-done");
    vectras_boot_test_report("installer-done");

    /* Show the graphical boot animation, then perform first-run region/account setup. */
    cos_bootsplash::run((int)mode->width, (int)mode->height);
    serial_log("BOOT", "bootsplash-done");
    vectras_boot_test_report("bootsplash-done");
    cos_installer::run_oobe((int)mode->width, (int)mode->height);
    serial_log("BOOT", "oobe-done");
    vectras_boot_test_report("oobe-done");

    /* Optional networking must not block the interactive first-run screens. */
    (void)network_init();
    serial_log("BOOT", "network-init-done");
    vectras_boot_test_report("network-init-done");

    /* Initialize & run the Xfce-inspired C_OS desktop environment. */
    serial_log("BOOT", "desktop-init-start");
    cos_desktop::init((int)mode->width, (int)mode->height);
    serial_log("BOOT", "desktop-init-done");
    vectras_boot_test_report("desktop-init");
    cos_desktop::run_loop();
}
