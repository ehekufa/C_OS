#ifndef COS_GDT_H
#define COS_GDT_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GDT_KERNEL_CODE_SELECTOR 0x08U
#define GDT_KERNEL_DATA_SELECTOR 0x10U
#define GDT_USER_CODE_SELECTOR   0x1BU
#define GDT_USER_DATA_SELECTOR   0x23U
#define GDT_TSS_SELECTOR        0x28U

struct gdt_entry {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t  base_middle;
    uint8_t  access;
    uint8_t  granularity;
    uint8_t  base_high;
} PACKED;

struct gdt_ptr {
    uint16_t limit;
#if defined(__x86_64__)
    uint64_t base;
#else
    uint32_t base;
#endif
} PACKED;

void gdt_init(void);
void gdt_set_kernel_stack(uint32_t stack_top);
uint32_t gdt_get_kernel_stack(void);

#ifdef __cplusplus
}
#endif

#endif
