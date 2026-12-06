/* Reload the long-mode GDT and task register. */
.intel_syntax noprefix
.section .text

.global gdt_flush
.type gdt_flush, @function
gdt_flush:
    lgdt [rdi]
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    push 0x08
    lea rax, [rip + .Lreload_cs]
    push rax
    lretq
.Lreload_cs:
    ret
.size gdt_flush, . - gdt_flush

.global tss_flush
.type tss_flush, @function
tss_flush:
    mov ax, di
    ltr ax
    ret
.size tss_flush, . - tss_flush

.section .note.GNU-stack,"",@progbits
