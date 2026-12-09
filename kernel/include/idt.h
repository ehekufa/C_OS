#ifndef COS_IDT_H
#define COS_IDT_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#if defined(__x86_64__)
struct idt_entry {
    uint16_t base_lo;
    uint16_t sel;
    uint8_t  ist;
    uint8_t  flags;
    uint16_t base_mid;
    uint32_t base_hi;
    uint32_t reserved;
} PACKED;

struct idt_ptr {
    uint16_t limit;
    uint64_t base;
} PACKED;

typedef struct registers {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t edi, esi, ebp, ebx, edx, ecx, eax;
    uint64_t int_no, err_code;
    uint64_t eip, cs, eflags, useresp, ss;
} registers_t;
#else
struct idt_entry {
    uint16_t base_lo;
    uint16_t sel;
    uint8_t  always0;
    uint8_t  flags;
    uint16_t base_hi;
} PACKED;

struct idt_ptr {
    uint16_t limit;
    uint32_t base;
} PACKED;

typedef struct registers {
    uint32_t ds;
    uint32_t edi, esi, ebp, esp, ebx, edx, ecx, eax;
    uint32_t int_no, err_code;
    uint32_t eip, cs, eflags, useresp, ss;
} registers_t;
#endif

typedef void (*irq_callback_t)(registers_t* regs);

void idt_init(void);
bool idt_is_initialized(void);
void irq_register_handler(uint8_t irq, irq_callback_t handler);
uint32_t irq_get_count(uint8_t irq);

#ifdef __cplusplus
}
#endif

#endif
