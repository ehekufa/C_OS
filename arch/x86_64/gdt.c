#include "gdt.h"
#include "string.h"

#define GDT_ENTRY_COUNT 7U
#define RING0_STACK_BYTES (16U * 1024U)

typedef struct tss_entry64 {
    uint32_t reserved0;
    uint64_t rsp0;
    uint64_t rsp1;
    uint64_t rsp2;
    uint64_t reserved1;
    uint64_t ist1;
    uint64_t ist2;
    uint64_t ist3;
    uint64_t ist4;
    uint64_t ist5;
    uint64_t ist6;
    uint64_t ist7;
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iomap_base;
} PACKED tss_entry64_t;

_Static_assert(sizeof(tss_entry64_t) == 104, "x86_64 TSS must be 104 bytes");

static uint64_t gdt[GDT_ENTRY_COUNT];
static struct gdt_ptr gp;
static tss_entry64_t tss;
static uint8_t ring0_entry_stack[RING0_STACK_BYTES] __attribute__((aligned(16)));

extern void gdt_flush(const struct gdt_ptr* ptr);
extern void tss_flush(uint32_t selector);

static uint64_t make_tss_descriptor(uintptr_t base, uint32_t limit) {
    uint64_t descriptor = 0;
    descriptor |= (uint64_t)(limit & 0xFFFFU);
    descriptor |= ((uint64_t)(base & 0xFFFFFFU)) << 16;
    descriptor |= (uint64_t)0x89U << 40; /* Present, DPL0, available 64-bit TSS. */
    descriptor |= ((uint64_t)(limit >> 16) & 0x0FU) << 48;
    descriptor |= ((uint64_t)(base >> 24) & 0xFFU) << 56;
    return descriptor;
}

void gdt_init(void) {
    memset(gdt, 0, sizeof(gdt));
    memset(&tss, 0, sizeof(tss));

    gdt[1] = 0x00AF9A000000FFFFULL; /* Kernel code: long mode, ring 0. */
    gdt[2] = 0x00CF92000000FFFFULL; /* Kernel data. */
    gdt[3] = 0x00CFFA000000FFFFULL; /* User code: 32-bit compatibility mode, ring 3. */
    gdt[4] = 0x00CFF2000000FFFFULL; /* User data. */

    tss.rsp0 = (uintptr_t)(ring0_entry_stack + sizeof(ring0_entry_stack));
    tss.iomap_base = (uint16_t)sizeof(tss);
    uintptr_t tss_base = (uintptr_t)&tss;
    gdt[5] = make_tss_descriptor(tss_base, sizeof(tss) - 1U);
    gdt[6] = (uint64_t)(tss_base >> 32);

    gp.limit = (uint16_t)(sizeof(gdt) - 1U);
    gp.base = (uintptr_t)gdt;
    gdt_flush(&gp);
    tss_flush(GDT_TSS_SELECTOR);
}

void gdt_set_kernel_stack(uint32_t stack_top) {
    if (stack_top != 0) tss.rsp0 = (uint64_t)stack_top;
}

uint32_t gdt_get_kernel_stack(void) {
    return (uint32_t)tss.rsp0;
}
