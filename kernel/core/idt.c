#include "idt.h"
#include "io.h"
#include "process.h"
#include "string.h"

extern void idt_flush(uint32_t ptr);

extern void isr0(void);  extern void isr1(void);  extern void isr2(void);  extern void isr3(void);
extern void isr4(void);  extern void isr5(void);  extern void isr6(void);  extern void isr7(void);
extern void isr8(void);  extern void isr9(void);  extern void isr10(void); extern void isr11(void);
extern void isr12(void); extern void isr13(void); extern void isr14(void); extern void isr15(void);
extern void isr16(void); extern void isr17(void); extern void isr18(void); extern void isr19(void);
extern void isr20(void); extern void isr21(void); extern void isr22(void); extern void isr23(void);
extern void isr24(void); extern void isr25(void); extern void isr26(void); extern void isr27(void);
extern void isr28(void); extern void isr29(void); extern void isr30(void); extern void isr31(void);
extern void isr128(void);

extern void irq0(void);  extern void irq1(void);  extern void irq2(void);  extern void irq3(void);
extern void irq4(void);  extern void irq5(void);  extern void irq6(void);  extern void irq7(void);
extern void irq8(void);  extern void irq9(void);  extern void irq10(void); extern void irq11(void);
extern void irq12(void); extern void irq13(void); extern void irq14(void); extern void irq15(void);

static struct idt_entry idt[256];
static struct idt_ptr   idtp;
static irq_callback_t   irq_handlers[16];
static volatile uint32_t irq_counts[16];
static bool              idt_ready;

static void idt_set_gate(uint8_t num, uint32_t base, uint16_t sel, uint8_t flags) {
    idt[num].base_lo = (uint16_t)(base & 0xFFFF);
    idt[num].base_hi = (uint16_t)((base >> 16) & 0xFFFF);
    idt[num].sel     = sel;
    idt[num].always0 = 0;
    idt[num].flags   = flags;
}

static void pic_remap(void) {
    /* Remap Master PIC to 0x20..0x27 and Slave PIC to 0x28..0x2F */
    outb(0x20, 0x11); io_wait();
    outb(0xA0, 0x11); io_wait();

    outb(0x21, 0x20); io_wait();
    outb(0xA1, 0x28); io_wait();

    outb(0x21, 0x04); io_wait(); /* Slave on IRQ2 */
    outb(0xA1, 0x02); io_wait(); /* Cascade identity */

    outb(0x21, 0x01); io_wait(); /* 8086 mode */
    outb(0xA1, 0x01); io_wait();

    /* Unmask IRQ0 (PIT), IRQ1 (Keyboard), IRQ2 (Slave cascade), IRQ12 (PS/2 Mouse), IRQ8 (RTC) */
    outb(0x21, 0xF8); /* 11111000 -> IRQ0, IRQ1, IRQ2 active */
    outb(0xA1, 0xEF); /* 11101111 -> IRQ12 active */
}

void idt_init(void) {
    idt_ready = false;
    idtp.limit = (uint16_t)(sizeof(struct idt_entry) * 256 - 1);
    idtp.base  = (uint32_t)&idt;

    memset(&idt, 0, sizeof(idt));
    memset(irq_handlers, 0, sizeof(irq_handlers));
    memset((void*)irq_counts, 0, sizeof(irq_counts));

    pic_remap();

    idt_set_gate(0,  (uint32_t)isr0,  0x08, 0x8E);
    idt_set_gate(1,  (uint32_t)isr1,  0x08, 0x8E);
    idt_set_gate(2,  (uint32_t)isr2,  0x08, 0x8E);
    idt_set_gate(3,  (uint32_t)isr3,  0x08, 0x8E);
    idt_set_gate(4,  (uint32_t)isr4,  0x08, 0x8E);
    idt_set_gate(5,  (uint32_t)isr5,  0x08, 0x8E);
    idt_set_gate(6,  (uint32_t)isr6,  0x08, 0x8E);
    idt_set_gate(7,  (uint32_t)isr7,  0x08, 0x8E);
    idt_set_gate(8,  (uint32_t)isr8,  0x08, 0x8E);
    idt_set_gate(9,  (uint32_t)isr9,  0x08, 0x8E);
    idt_set_gate(10, (uint32_t)isr10, 0x08, 0x8E);
    idt_set_gate(11, (uint32_t)isr11, 0x08, 0x8E);
    idt_set_gate(12, (uint32_t)isr12, 0x08, 0x8E);
    idt_set_gate(13, (uint32_t)isr13, 0x08, 0x8E);
    idt_set_gate(14, (uint32_t)isr14, 0x08, 0x8E);
    idt_set_gate(15, (uint32_t)isr15, 0x08, 0x8E);
    idt_set_gate(16, (uint32_t)isr16, 0x08, 0x8E);
    idt_set_gate(17, (uint32_t)isr17, 0x08, 0x8E);
    idt_set_gate(18, (uint32_t)isr18, 0x08, 0x8E);
    idt_set_gate(19, (uint32_t)isr19, 0x08, 0x8E);
    idt_set_gate(20, (uint32_t)isr20, 0x08, 0x8E);
    idt_set_gate(21, (uint32_t)isr21, 0x08, 0x8E);
    idt_set_gate(22, (uint32_t)isr22, 0x08, 0x8E);
    idt_set_gate(23, (uint32_t)isr23, 0x08, 0x8E);
    idt_set_gate(24, (uint32_t)isr24, 0x08, 0x8E);
    idt_set_gate(25, (uint32_t)isr25, 0x08, 0x8E);
    idt_set_gate(26, (uint32_t)isr26, 0x08, 0x8E);
    idt_set_gate(27, (uint32_t)isr27, 0x08, 0x8E);
    idt_set_gate(28, (uint32_t)isr28, 0x08, 0x8E);
    idt_set_gate(29, (uint32_t)isr29, 0x08, 0x8E);
    idt_set_gate(30, (uint32_t)isr30, 0x08, 0x8E);
    idt_set_gate(31, (uint32_t)isr31, 0x08, 0x8E);

    idt_set_gate(32, (uint32_t)irq0,  0x08, 0x8E);
    idt_set_gate(33, (uint32_t)irq1,  0x08, 0x8E);
    idt_set_gate(34, (uint32_t)irq2,  0x08, 0x8E);
    idt_set_gate(35, (uint32_t)irq3,  0x08, 0x8E);
    idt_set_gate(36, (uint32_t)irq4,  0x08, 0x8E);
    idt_set_gate(37, (uint32_t)irq5,  0x08, 0x8E);
    idt_set_gate(38, (uint32_t)irq6,  0x08, 0x8E);
    idt_set_gate(39, (uint32_t)irq7,  0x08, 0x8E);
    idt_set_gate(40, (uint32_t)irq8,  0x08, 0x8E);
    idt_set_gate(41, (uint32_t)irq9,  0x08, 0x8E);
    idt_set_gate(42, (uint32_t)irq10, 0x08, 0x8E);
    idt_set_gate(43, (uint32_t)irq11, 0x08, 0x8E);
    idt_set_gate(44, (uint32_t)irq12, 0x08, 0x8E);
    idt_set_gate(45, (uint32_t)irq13, 0x08, 0x8E);
    idt_set_gate(46, (uint32_t)irq14, 0x08, 0x8E);
    idt_set_gate(47, (uint32_t)irq15, 0x08, 0x8E);

    /* Only the initial syscall vector is callable from CPL3. */
    idt_set_gate(128, (uint32_t)isr128, 0x08, 0xEE);

    idt_flush((uint32_t)&idtp);
    idt_ready = true;
}

bool idt_is_initialized(void) {
    return idt_ready;
}

void irq_register_handler(uint8_t irq, irq_callback_t handler) {
    if (irq < 16) {
        irq_handlers[irq] = handler;
    }
}

uint32_t irq_get_count(uint8_t irq) {
    return (irq < 16) ? irq_counts[irq] : 0;
}

static void serial_init_once(void) {
    static int inited = 0;
    if (inited) return;
    inited = 1;
    outb(0x3F8 + 1, 0x00);
    outb(0x3F8 + 3, 0x80);
    outb(0x3F8 + 0, 0x03);
    outb(0x3F8 + 1, 0x00);
    outb(0x3F8 + 3, 0x03);
    outb(0x3F8 + 2, 0xC7);
    outb(0x3F8 + 4, 0x0B);
}
static void serial_putc(char c) {
    serial_init_once();
    while ((inb(0x3F8 + 5) & 0x20) == 0) {}
    outb(0x3F8, (uint8_t)c);
}
static void serial_puts(const char* s) {
    while (*s) serial_putc(*s++);
}
static void serial_hex32(uint32_t v) {
    const char* h = "0123456789ABCDEF";
    serial_puts("0x");
    for (int i = 7; i >= 0; i--) serial_putc(h[(v >> (i * 4)) & 0xF]);
}

void isr_handler(registers_t* regs) {
    if ((regs->cs & 0x3U) != 0) {
        process_handle_user_trap(regs);
        return; /* Only unsupported syscalls return; faults and exit longjmp to the kernel. */
    }

    /* Non-fatal breakpoint/debug return; halt cleanly on CPU fault */
    if (regs->int_no == 3 || regs->int_no == 1) {
        return;
    }
    serial_puts("\n[EXC] int=");
    serial_hex32(regs->int_no);
    serial_puts(" eip=");
    serial_hex32(regs->eip);
    serial_puts(" err=");
    serial_hex32(regs->err_code);
    serial_puts("\n");
    for (;;) {
        __asm__ volatile ("cli; hlt");
    }
}

void irq_handler(registers_t* regs) {
    uint8_t irq = (uint8_t)(regs->int_no - 32);
    if (irq < 16) {
        irq_counts[irq]++;
        if (irq_handlers[irq]) {
            irq_handlers[irq](regs);
        }
    }
    if (regs->int_no >= 40) {
        outb(0xA0, 0x20);
    }
    outb(0x20, 0x20);

    /* A bounded user run must be interrupted only after the PIC has been acked. */
    if (irq == 0) process_on_timer_tick();
}
