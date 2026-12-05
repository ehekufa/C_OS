/*
 * IDT loader, CPU Exception ISRs (0..31), and Hardware PIC IRQs (0..15)
 * Pure 32-bit x86 Assembly
 */
.intel_syntax noprefix
.section .text

.global idt_flush
.type idt_flush, @function
idt_flush:
    mov eax, [esp + 4]
    lidt [eax]
    ret

.extern isr_handler
.extern irq_handler

.macro ISR_NOERR num
.global isr\num
isr\num:
    cli
    push 0
    push \num
    jmp isr_common_stub
.endm

.macro ISR_ERR num
.global isr\num
isr\num:
    cli
    push \num
    jmp isr_common_stub
.endm

.macro IRQ num, vec
.global irq\num
irq\num:
    cli
    push 0
    push \vec
    jmp irq_common_stub
.endm

ISR_NOERR 0
ISR_NOERR 1
ISR_NOERR 2
ISR_NOERR 3
ISR_NOERR 4
ISR_NOERR 5
ISR_NOERR 6
ISR_NOERR 7
/* CPU error-code vectors: 8, 10-14, 17, 20 (#VE), 21 (#CP), 29 (#VC), and 30 (#SX). */
ISR_ERR   8
ISR_NOERR 9
ISR_ERR   10
ISR_ERR   11
ISR_ERR   12
ISR_ERR   13
ISR_ERR   14
ISR_NOERR 15
ISR_NOERR 16
ISR_ERR   17
ISR_NOERR 18
ISR_NOERR 19
ISR_ERR   20
ISR_ERR   21
ISR_NOERR 22
ISR_NOERR 23
ISR_NOERR 24
ISR_NOERR 25
ISR_NOERR 26
ISR_NOERR 27
ISR_NOERR 28
ISR_ERR   29
ISR_ERR   30
ISR_NOERR 31
ISR_NOERR 128

IRQ 0,  32
IRQ 1,  33
IRQ 2,  34
IRQ 3,  35
IRQ 4,  36
IRQ 5,  37
IRQ 6,  38
IRQ 7,  39
IRQ 8,  40
IRQ 9,  41
IRQ 10, 42
IRQ 11, 43
IRQ 12, 44
IRQ 13, 45
IRQ 14, 46
IRQ 15, 47

isr_common_stub:
    cld                     /* User code may set DF; kernel C runs with DF clear. */
    pusha
    xor eax, eax
    mov ax, ds
    push eax

    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    mov eax, esp
    push eax
    call isr_handler
    add esp, 4

    pop eax
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    popa
    add esp, 8
    iretd

irq_common_stub:
    cld                     /* Preserve user EFLAGS on the interrupt frame, but sanitize C ABI. */
    pusha
    xor eax, eax
    mov ax, ds
    push eax

    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    mov eax, esp
    push eax
    call irq_handler
    add esp, 4

    pop eax
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    popa
    add esp, 8
    iretd

.section .note.GNU-stack,"",@progbits
