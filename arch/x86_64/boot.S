/*
 * C_OS x86_64 Multiboot2 entry.
 * GRUB enters in 32-bit protected mode; this stub builds an identity map for
 * the first 4 GiB, enables long mode, and calls the 64-bit kernel entry point.
 */
.intel_syntax noprefix

.set MB2_MAGIC, 0xE85250D6
.set MB2_ARCH,  0

.section .multiboot, "a"
.align 8
mb2_header_start:
    .long MB2_MAGIC
    .long MB2_ARCH
    .long mb2_header_end - mb2_header_start
    .long -(MB2_MAGIC + MB2_ARCH + (mb2_header_end - mb2_header_start))

    /* Prefer a lighter 1024x600x32 framebuffer for software-rendered, emulated CPUs. */
    .align 8
    .short 5
    .short 0
    .long 20
    .long 1024
    .long 600
    .long 32

    .align 8
    .short 0
    .short 0
    .long 8
mb2_header_end:

.section .text
.code32
.global _start
.type _start, @function
.extern kmain
_start:
    cli
    cld
    mov dword ptr [boot_magic], eax
    mov dword ptr [boot_info], ebx

    /* Install a tiny transition GDT before setting EFER.LME. */
    lgdt [boot_gdt_ptr]
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    /* Map 0..4 GiB with 2 MiB pages so RAM, Multiboot data and VBE LFB stay visible. */
    mov edi, OFFSET FLAT:pd0
    xor ebx, ebx
    mov ecx, 2048
.Lfill_pd:
    mov eax, ebx
    or eax, 0x83                  /* Present | Writable | Page Size (2 MiB) */
    mov dword ptr [edi], eax
    mov dword ptr [edi + 4], 0
    add ebx, 0x200000
    add edi, 8
    loop .Lfill_pd

    mov eax, OFFSET FLAT:pd0
    or eax, 0x03
    mov dword ptr [pdpt_table + 0], eax
    mov dword ptr [pdpt_table + 4], 0
    mov eax, OFFSET FLAT:pd1
    or eax, 0x03
    mov dword ptr [pdpt_table + 8], eax
    mov dword ptr [pdpt_table + 12], 0
    mov eax, OFFSET FLAT:pd2
    or eax, 0x03
    mov dword ptr [pdpt_table + 16], eax
    mov dword ptr [pdpt_table + 20], 0
    mov eax, OFFSET FLAT:pd3
    or eax, 0x03
    mov dword ptr [pdpt_table + 24], eax
    mov dword ptr [pdpt_table + 28], 0

    mov eax, OFFSET FLAT:pdpt_table
    or eax, 0x03
    mov dword ptr [pml4_table], eax
    mov dword ptr [pml4_table + 4], 0

    mov eax, cr4
    or eax, (1 << 5) | (1 << 9) | (1 << 10) /* PAE | OSFXSR | OSXMMEXCPT */
    mov cr4, eax
    mov eax, OFFSET FLAT:pml4_table
    mov cr3, eax

    mov ecx, 0xC0000080             /* IA32_EFER */
    rdmsr
    or eax, 1 << 8                  /* EFER.LME */
    wrmsr

    mov eax, cr0
    and eax, ~((1 << 2) | (1 << 3)) /* Clear CR0.EM and CR0.TS */
    or eax, (1 << 1) | (1 << 0) | (1 << 31) /* MP | PE | PG */
    mov cr0, eax

    mov esp, OFFSET FLAT:boot_stack_top
    and esp, 0xFFFFFFF0
    ljmp 0x08:long_mode_entry

.size _start, . - _start

.code64
long_mode_entry:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    fninit

    lea rsp, [rip + boot_stack_top]
    and rsp, -16
    xor rbp, rbp
    mov edi, dword ptr [rip + boot_magic]
    mov esi, dword ptr [rip + boot_info]
    call kmain

.Lhalt:
    cli
    hlt
    jmp .Lhalt

/* System V AMD64 CPUID wrapper. */
.global asm_cpuid
.type asm_cpuid, @function
asm_cpuid:
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov r12, rdx
    mov r13, rcx
    mov r14, r8
    mov r15, r9
    mov eax, edi
    mov ecx, esi
    cpuid
    mov dword ptr [r12], eax
    mov dword ptr [r13], ebx
    mov dword ptr [r14], ecx
    mov dword ptr [r15], edx
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    ret
.size asm_cpuid, . - asm_cpuid

/* Fast dword helpers used by the shared kernel string routines. */
.global asm_memset32
.type asm_memset32, @function
asm_memset32:
    mov eax, esi
    mov ecx, edx
    cld
    rep stosd
    ret
.size asm_memset32, . - asm_memset32

.global asm_memcpy32
.type asm_memcpy32, @function
asm_memcpy32:
    mov ecx, edx
    cld
    rep movsd
    ret
.size asm_memcpy32, . - asm_memcpy32

/* System V AMD64 setjmp/longjmp: save all callee-preserved state and the return PC. */
.global setjmp
.type setjmp, @function
setjmp:
    mov qword ptr [rdi + 0], rbx
    mov qword ptr [rdi + 8], rbp
    mov qword ptr [rdi + 16], r12
    mov qword ptr [rdi + 24], r13
    mov qword ptr [rdi + 32], r14
    mov qword ptr [rdi + 40], r15
    lea rax, [rsp + 8]
    mov qword ptr [rdi + 48], rax
    mov rax, qword ptr [rsp]
    mov qword ptr [rdi + 56], rax
    xor eax, eax
    ret
.size setjmp, . - setjmp

.global longjmp
.type longjmp, @function
longjmp:
    mov rdx, rdi
    mov eax, esi
    test eax, eax
    jnz .Llongjmp_value_ready
    inc eax
.Llongjmp_value_ready:
    mov rbx, qword ptr [rdx + 0]
    mov rbp, qword ptr [rdx + 8]
    mov r12, qword ptr [rdx + 16]
    mov r13, qword ptr [rdx + 24]
    mov r14, qword ptr [rdx + 32]
    mov r15, qword ptr [rdx + 40]
    mov rsp, qword ptr [rdx + 48]
    jmp qword ptr [rdx + 56]
.size longjmp, . - longjmp

/* Enter an i386-compatible CPL3 segment using the shared 4-level page tables. */
.global arch_enter_user_mode
.type arch_enter_user_mode, @function
arch_enter_user_mode:
    mov eax, edi                    /* 32-bit payload entry point */
    mov edx, esi                    /* 32-bit user stack pointer */
    mov cx, 0x23                    /* User data selector, RPL3 */
    mov ds, cx
    mov es, cx
    mov fs, cx
    mov gs, cx

    push 0x23                       /* User SS */
    push rdx                        /* User RSP */
    push 0x202                      /* IF + reserved EFLAGS bit */
    push 0x1B                       /* 32-bit compatibility code selector */
    push rax                        /* User EIP */

    /* Do not expose kernel register contents to the new user context. */
    xor eax, eax
    xor ebx, ebx
    xor ecx, ecx
    xor edx, edx
    xor esi, esi
    xor edi, edi
    xor ebp, ebp
    xor r8d, r8d
    xor r9d, r9d
    xor r10d, r10d
    xor r11d, r11d
    xor r12d, r12d
    xor r13d, r13d
    xor r14d, r14d
    xor r15d, r15d
    iretq
.size arch_enter_user_mode, . - arch_enter_user_mode

.global arch_sysenter_user_violation
.type arch_sysenter_user_violation, @function
.extern process_handle_unsupported_sysenter
arch_sysenter_user_violation:
    cli
    cld
    call process_handle_unsupported_sysenter
.Lsysenter_halt:
    cli
    hlt
    jmp .Lsysenter_halt
.size arch_sysenter_user_violation, . - arch_sysenter_user_violation

.section .rodata
.balign 8
boot_gdt:
    .quad 0x0000000000000000
    .quad 0x00AF9A000000FFFF              /* 64-bit kernel code */
    .quad 0x00CF92000000FFFF              /* Flat kernel data */
boot_gdt_end:
boot_gdt_ptr:
    .word boot_gdt_end - boot_gdt - 1
    .long boot_gdt

.section .bss
.balign 8
boot_magic:
    .skip 4
boot_info:
    .skip 4

.balign 4096
.global pml4_table
pml4_table:
    .skip 4096
.balign 4096
pdpt_table:
    .skip 4096
.balign 4096
pd0:
    .skip 4096
.balign 4096
pd1:
    .skip 4096
.balign 4096
pd2:
    .skip 4096
.balign 4096
pd3:
    .skip 4096
.balign 16
boot_stack_bottom:
    .skip 524288
boot_stack_top:

.section .note.GNU-stack,"",@progbits
