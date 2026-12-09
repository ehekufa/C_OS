#include "gdt.h"
#include "string.h"

extern void gdt_flush(uint32_t ptr);
extern void tss_flush(uint32_t selector);

#define GDT_ENTRY_COUNT 6U
#define RING0_STACK_BYTES (16U * 1024U)

typedef struct tss_entry {
    uint32_t prev_tss;
    uint32_t esp0;
    uint32_t ss0;
    uint32_t esp1;
    uint32_t ss1;
    uint32_t esp2;
    uint32_t ss2;
    uint32_t cr3;
    uint32_t eip;
    uint32_t eflags;
    uint32_t eax;
    uint32_t ecx;
    uint32_t edx;
    uint32_t ebx;
    uint32_t esp;
    uint32_t ebp;
    uint32_t esi;
    uint32_t edi;
    uint32_t es;
    uint32_t cs;
    uint32_t ss;
    uint32_t ds;
    uint32_t fs;
    uint32_t gs;
    uint32_t ldt;
    uint16_t trap;
    uint16_t iomap_base;
} PACKED tss_entry_t;

_Static_assert(sizeof(tss_entry_t) == 104, "i386 TSS must be 104 bytes");

static struct gdt_entry gdt[GDT_ENTRY_COUNT];
static struct gdt_ptr   gp;
static tss_entry_t      tss;
static uint8_t          ring0_entry_stack[RING0_STACK_BYTES] __attribute__((aligned(16)));

static void gdt_set_gate(int num, uint32_t base, uint32_t limit, uint8_t access, uint8_t gran) {
    gdt[num].base_low    = (uint16_t)(base & 0xFFFF);
    gdt[num].base_middle = (uint8_t)((base >> 16) & 0xFF);
    gdt[num].base_high   = (uint8_t)((base >> 24) & 0xFF);

    gdt[num].limit_low   = (uint16_t)(limit & 0xFFFF);
    gdt[num].granularity = (uint8_t)(((limit >> 16) & 0x0F) | (gran & 0xF0));
    gdt[num].access      = access;
}

void gdt_init(void) {
    gp.limit = (uint16_t)(sizeof(struct gdt_entry) * GDT_ENTRY_COUNT - 1U);
    gp.base  = (uint32_t)(uintptr_t)gdt;

    memset(gdt, 0, sizeof(gdt));
    memset(&tss, 0, sizeof(tss));

    gdt_set_gate(0, 0, 0,          0x00, 0x00); /* Null descriptor */
    gdt_set_gate(1, 0, 0xFFFFFFFF, 0x9A, 0xCF); /* Kernel code (0x08) */
    gdt_set_gate(2, 0, 0xFFFFFFFF, 0x92, 0xCF); /* Kernel data (0x10) */
    gdt_set_gate(3, 0, 0xFFFFFFFF, 0xFA, 0xCF); /* User code (0x18, RPL3) */
    gdt_set_gate(4, 0, 0xFFFFFFFF, 0xF2, 0xCF); /* User data (0x20, RPL3) */

    tss.ss0 = GDT_KERNEL_DATA_SELECTOR;
    tss.esp0 = (uint32_t)(uintptr_t)(ring0_entry_stack + sizeof(ring0_entry_stack));
    tss.iomap_base = (uint16_t)sizeof(tss); /* No user I/O bitmap: CPL3 I/O is denied. */
    gdt_set_gate(5, (uint32_t)(uintptr_t)&tss, sizeof(tss) - 1U, 0x89, 0x00);

    gdt_flush((uint32_t)(uintptr_t)&gp);
    tss_flush(GDT_TSS_SELECTOR);
}

void gdt_set_kernel_stack(uint32_t stack_top) {
    if (stack_top != 0) tss.esp0 = stack_top;
}

uint32_t gdt_get_kernel_stack(void) {
    return tss.esp0;
}
