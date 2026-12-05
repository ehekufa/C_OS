/*
 * GDT reload & segment descriptor flush in pure x86 Assembly
 */
.intel_syntax noprefix
.section .text

.global gdt_flush
.type gdt_flush, @function
gdt_flush:
    mov eax, [esp + 4]
    lgdt [eax]

    mov ax, 0x10        /* Kernel Data Segment selector */
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    jmp 0x08:.flush_cs  /* Far jump to Kernel Code Segment selector */
.flush_cs:
    ret

.global tss_flush
.type tss_flush, @function
tss_flush:
    mov eax, [esp + 4]
    ltr ax
    ret

.section .note.GNU-stack,"",@progbits
