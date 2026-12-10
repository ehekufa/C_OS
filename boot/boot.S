/*
 * C_OS Bare-Metal x86 Bootloader Entry (Multiboot 1 & Multiboot 2)
 * Pure 32-bit Protected Mode Assembly (Intel Syntax)
 */
.intel_syntax noprefix

/* Multiboot 1 constants */
.set MB1_MAGIC,    0x1BADB002
.set MB1_ALIGN,    (1 << 0)
.set MB1_MEMINFO,  (1 << 1)
.set MB1_VIDEO,    (1 << 2)
.set MB1_FLAGS,    (MB1_ALIGN | MB1_MEMINFO | MB1_VIDEO)
.set MB1_CHECKSUM, -(MB1_MAGIC + MB1_FLAGS)

/* Multiboot 2 constants */
.set MB2_MAGIC,    0xE85250D6
.set MB2_ARCH,     0

.section .multiboot, "a"
.align 8

/* --- Multiboot 2 Header (GRUB2 multiboot2) --- */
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

    /* End tag (type=0, flags=0, size=8) */
    .align 8
    .short 0
    .short 0
    .long 8
mb2_header_end:

/* --- Multiboot 1 Header (GRUB legacy / QEMU -kernel / v86) --- */
.align 4
mb1_header_start:
    .long MB1_MAGIC
    .long MB1_FLAGS
    .long MB1_CHECKSUM
    /* Address fields (unused since bit 16 of flags is 0) */
    .long 0
    .long 0
    .long 0
    .long 0
    .long 0
    /* Video mode preferences: linear graphics 1024x600x32 */
    .long 0
    .long 1024
    .long 600
    .long 32

.section .bss
.align 16
stack_bottom:
    .skip 524288    /* 512 KiB kernel stack for LVGL + TinyTTF + PlutoVG */
stack_top:

.section .text
.global _start
.type _start, @function
.extern kmain

_start:
    cli
    cld

    /* Set up 16-byte aligned kernel stack */
    lea esp, [stack_top]
    and esp, 0xFFFFFFF0

    /* Reset EFLAGS */
    push 0
    popfd

    /* Initialize x87 FPU cleanly */
    mov edx, cr0
    and edx, ~(1 << 2)      /* Clear CR0.EM */
    or  edx,  (1 << 1)      /* Set CR0.MP */
    mov cr0, edx
    fninit

    /* Push Multiboot arguments: kmain(uint32_t magic, uint32_t mbi_addr) */
    sub esp, 8
    push ebx                /* Multiboot info physical pointer */
    push eax                /* Multiboot magic value */
    call kmain

.hang:
    cli
    hlt
    jmp .hang

.size _start, . - _start

/* CPUID wrapper callable from C/C++:
 * void asm_cpuid(uint32_t leaf, uint32_t subleaf, uint32_t* eax, uint32_t* ebx, uint32_t* ecx, uint32_t* edx)
 */
.global asm_cpuid
.type asm_cpuid, @function
asm_cpuid:
    push ebp
    mov ebp, esp
    push ebx
    push esi
    push edi

    mov eax, [ebp + 8]
    mov ecx, [ebp + 12]
    cpuid

    mov edi, [ebp + 16]
    mov [edi], eax
    mov edi, [ebp + 20]
    mov [edi], ebx
    mov edi, [ebp + 24]
    mov [edi], ecx
    mov edi, [ebp + 28]
    mov [edi], edx

    pop edi
    pop esi
    pop ebx
    pop ebp
    ret

/* Fast 32-bit pixel fill: void asm_memset32(uint32_t* dst, uint32_t val, uint32_t count) */
.global asm_memset32
.type asm_memset32, @function
asm_memset32:
    push edi
    mov edi, [esp + 8]
    mov eax, [esp + 12]
    mov ecx, [esp + 16]
    cld
    rep stosd
    pop edi
    ret

/* Fast 32-bit pixel copy: void asm_memcpy32(uint32_t* dst, const uint32_t* src, uint32_t count) */
.global asm_memcpy32
.type asm_memcpy32, @function
asm_memcpy32:
    push esi
    push edi
    mov edi, [esp + 12]
    mov esi, [esp + 16]
    mov ecx, [esp + 20]
    cld
    rep movsd
    pop edi
    pop esi
    ret

/* System V i386 setjmp: int setjmp(jmp_buf env) */
.global setjmp
.type setjmp, @function
setjmp:
    mov eax, [esp + 4]      /* env pointer */
    mov [eax + 0], ebx
    mov [eax + 4], esi
    mov [eax + 8], edi
    mov [eax + 12], ebp
    lea ecx, [esp + 4]      /* caller esp after ret */
    mov [eax + 16], ecx
    mov ecx, [esp]          /* return eip */
    mov [eax + 20], ecx
    xor eax, eax
    ret

/* System V i386 longjmp: void longjmp(jmp_buf env, int val) */
.global longjmp
.type longjmp, @function
longjmp:
    mov edx, [esp + 4]      /* env pointer */
    mov eax, [esp + 8]      /* val */
    test eax, eax
    jnz 1f
    inc eax
1:
    mov ebx, [edx + 0]
    mov esi, [edx + 4]
    mov edi, [edx + 8]
    mov ebp, [edx + 12]
    mov esp, [edx + 16]
    jmp dword ptr [edx + 20]

.section .note.GNU-stack,"",@progbits
