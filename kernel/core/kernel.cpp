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
#include "cpu.h"
#include "network.h"
#include "vbe.h"
#include "keyboard.h"
#include "mouse.h"
#include "vfs.h"
#include "bootsplash.hpp"
#include "installer.hpp"
#include "desktop.hpp"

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
    gdt_init();
    idt_init();

    uint32_t ram_kb = detect_multiboot_ram_kb(mb_magic, mb_addr);
    memory_init(ram_kb);
    run_global_constructors();

    cpu_detect();
    pci_init();
    pit_init(1000);
    vfs_init();

    if (!vbe_init(mb_magic, mb_addr)) {
        vga_text_fallback("C_OS Error: VESA VBE / Bochs BGA linear framebuffer not available.");
        for (;;) cpu_hlt();
    }

    const vbe_mode_t* mode = vbe_get_mode();
    keyboard_init();
    mouse_init((int32_t)mode->width, (int32_t)mode->height);

    /* Enable hardware interrupts (PIT 1000Hz, PS/2 Keyboard, PS/2 Mouse) */
    cpu_sti();

    /* Bring up the v86/Bochs NE2000 virtual Ethernet device and DHCP. */
    (void)network_init();

    /* Run the interactive, RAM-only installation flow before the boot animation. */
    cos_installer::run_installer((int)mode->width, (int)mode->height);

    /* Show the graphical boot animation, then perform first-run region/account setup. */
    cos_bootsplash::run((int)mode->width, (int)mode->height);
    cos_installer::run_oobe((int)mode->width, (int)mode->height);

    /* Initialize & run the Windows-inspired C_OS desktop environment. */
    cos_desktop::init((int)mode->width, (int)mode->height);
    cos_desktop::run_loop();
}
