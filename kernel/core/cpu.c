#include "cpu.h"
#include "io.h"
#include "serial.h"
#include "string.h"

extern void asm_cpuid(uint32_t leaf, uint32_t subleaf,
                      uint32_t* eax, uint32_t* ebx, uint32_t* ecx, uint32_t* edx);

static cpu_info_t g_cpu;
static bool       g_cpu_detected;

void cpu_detect(void) {
    g_cpu_detected = false;
    memset(&g_cpu, 0, sizeof(g_cpu));

    uint32_t eax = 0, ebx = 0, ecx = 0, edx = 0;
    asm_cpuid(0, 0, &eax, &ebx, &ecx, &edx);

    memcpy(&g_cpu.vendor[0], &ebx, 4);
    memcpy(&g_cpu.vendor[4], &edx, 4);
    memcpy(&g_cpu.vendor[8], &ecx, 4);
    g_cpu.vendor[12] = '\0';

    if (eax >= 1) {
        uint32_t a1, b1, c1, d1;
        asm_cpuid(1, 0, &a1, &b1, &c1, &d1);
        g_cpu.stepping     = a1 & 0xF;
        g_cpu.model        = (a1 >> 4) & 0xF;
        g_cpu.family       = (a1 >> 8) & 0xF;
        g_cpu.features_ecx = c1;
        g_cpu.features_edx = d1;
    }

    uint32_t max_ext = 0;
    asm_cpuid(0x80000000U, 0, &max_ext, &ebx, &ecx, &edx);
    if (max_ext >= 0x80000001U) {
        uint32_t ext_eax, ext_ebx, ext_ecx, ext_edx;
        asm_cpuid(0x80000001U, 0, &ext_eax, &ext_ebx, &ext_ecx, &ext_edx);
        g_cpu.features_ext_edx = ext_edx;
    }

    if (max_ext >= 0x80000004U) {
        uint32_t regs[12];
        asm_cpuid(0x80000002U, 0, &regs[0], &regs[1], &regs[2],  &regs[3]);
        asm_cpuid(0x80000003U, 0, &regs[4], &regs[5], &regs[6],  &regs[7]);
        asm_cpuid(0x80000004U, 0, &regs[8], &regs[9], &regs[10], &regs[11]);
        memcpy(g_cpu.brand, regs, 48);
        g_cpu.brand[48] = '\0';

        /* Trim leading spaces */
        char* p = g_cpu.brand;
        while (*p == ' ') p++;
        if (p != g_cpu.brand) memmove(g_cpu.brand, p, strlen(p) + 1);
    }

    if (g_cpu.brand[0] == '\0') {
        ksnprintf(g_cpu.brand, sizeof(g_cpu.brand), "%s x86 Processor (Fam %u Mod %u)",
                  g_cpu.vendor[0] ? g_cpu.vendor : "Generic", g_cpu.family, g_cpu.model);
    }
    g_cpu_detected = true;
}

bool cpu_is_detected(void) {
    return g_cpu_detected;
}

const cpu_info_t* cpu_get_info(void) {
    return &g_cpu;
}

void system_reboot(void) {
    serial_log("RESET", "reboot-requested");
    cpu_cli();
    uint8_t good = 0x02;
    int guard = 100000;
    while ((good & 0x02) && guard-- > 0) {
        good = inb(0x64);
    }
    outb(0x64, 0xFE);
    for (;;) cpu_hlt();
}

void system_poweroff(void) {
    serial_log("RESET", "poweroff-requested");
    cpu_cli();
    /* QEMU / Bochs / VirtualBox ACPI poweroff ports */
    outw(0x604,  0x2000);
    outw(0xB004, 0x2000);
    outw(0x4004, 0x3400);
    for (;;) cpu_hlt();
}
