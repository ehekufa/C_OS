/* Controlled CPL0 -> CPL3 transition for a kernel-owned user address space. */
.intel_syntax noprefix
.section .text

.global arch_enter_user_mode
.type arch_enter_user_mode, @function
arch_enter_user_mode:
    mov eax, [esp + 4]       /* User entry point */
    mov edx, [esp + 8]       /* User stack pointer */

    mov cx, 0x23             /* GDT user data selector, RPL3 */
    mov ds, cx
    mov es, cx
    mov fs, cx
    mov gs, cx

    push 0x23                /* User SS */
    push edx                 /* User ESP */
    push 0x202               /* EFLAGS: reserved bit 1 + IF; IOPL remains 0 */
    push 0x1B                /* User CS */
    push eax                 /* User EIP */

    /* Do not expose kernel register contents to the new user context. */
    xor eax, eax
    xor ebx, ebx
    xor ecx, ecx
    xor edx, edx
    xor esi, esi
    xor edi, edi
    xor ebp, ebp
    iretd

.size arch_enter_user_mode, . - arch_enter_user_mode

/* SYSENTER has no return frame; route it to a kernel-owned process-abort handler. */
.global arch_sysenter_user_violation
.type arch_sysenter_user_violation, @function
.extern process_handle_unsupported_sysenter
arch_sysenter_user_violation:
    cli
    cld
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    and esp, 0xFFFFFFF0
    call process_handle_unsupported_sysenter

.sysenter_halt:
    cli
    hlt
    jmp .sysenter_halt

.size arch_sysenter_user_violation, . - arch_sysenter_user_violation
.section .note.GNU-stack,"",@progbits
