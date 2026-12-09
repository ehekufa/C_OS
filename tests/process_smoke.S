/* Raw user-mode smoke payloads linked into a PROCESS_BOOT_TEST kernel only. */
.intel_syntax noprefix
.code32
.section .rodata.process_smoke,"a",@progbits
.balign 4

.global process_smoke_exit_start
.global process_smoke_exit_end
process_smoke_exit_start:
    mov eax, 1
    mov ebx, 42
    int 0x80
    ud2
process_smoke_exit_end:

.balign 4
.global process_smoke_initial_registers_start
.global process_smoke_initial_registers_end
process_smoke_initial_registers_start:
    cmp eax, 0
    jne process_smoke_initial_registers_failed
    cmp ebx, 0
    jne process_smoke_initial_registers_failed
    cmp ecx, 0
    jne process_smoke_initial_registers_failed
    cmp edx, 0
    jne process_smoke_initial_registers_failed
    cmp esi, 0
    jne process_smoke_initial_registers_failed
    cmp edi, 0
    jne process_smoke_initial_registers_failed
    cmp ebp, 0
    jne process_smoke_initial_registers_failed
    cmp esp, 0x7FFFFFF0
    jne process_smoke_initial_registers_failed
    pushfd
    pop eax
    and eax, 0x3700            /* IF set; IOPL and TF clear. */
    cmp eax, 0x0200
    jne process_smoke_initial_registers_failed
    mov ax, cs
    cmp ax, 0x1B
    jne process_smoke_initial_registers_failed
    mov ax, ss
    cmp ax, 0x23
    jne process_smoke_initial_registers_failed
    mov ax, ds
    cmp ax, 0x23
    jne process_smoke_initial_registers_failed
    mov ax, es
    cmp ax, 0x23
    jne process_smoke_initial_registers_failed
    mov ax, fs
    cmp ax, 0x23
    jne process_smoke_initial_registers_failed
    mov ax, gs
    cmp ax, 0x23
    jne process_smoke_initial_registers_failed
    xor ebx, ebx
    jmp process_smoke_initial_registers_exit
process_smoke_initial_registers_failed:
    mov ebx, 1
process_smoke_initial_registers_exit:
    mov eax, 1
    int 0x80
    ud2
process_smoke_initial_registers_end:

.balign 4
.global process_smoke_enosys_start
.global process_smoke_enosys_end
process_smoke_enosys_start:
    mov eax, 99
    int 0x80
    cmp eax, -38
    jne process_smoke_enosys_failed
    mov ebx, 0
    jmp process_smoke_enosys_exit
process_smoke_enosys_failed:
    mov ebx, 1
process_smoke_enosys_exit:
    mov eax, 1
    int 0x80
    ud2
process_smoke_enosys_end:

.balign 4
.global process_smoke_user_page_fault_start
.global process_smoke_user_page_fault_end
process_smoke_user_page_fault_start:
    mov eax, dword ptr [0x40001000]
    ud2
process_smoke_user_page_fault_end:

.balign 4
.global process_smoke_user_io_start
.global process_smoke_user_io_end
process_smoke_user_io_start:
    in al, 0x80
    ud2
process_smoke_user_io_end:

.balign 4
.global process_smoke_invalid_opcode_start
.global process_smoke_invalid_opcode_end
process_smoke_invalid_opcode_start:
    ud2
process_smoke_invalid_opcode_end:

.balign 4
.global process_smoke_sysenter_start
.global process_smoke_sysenter_end
process_smoke_sysenter_start:
    .byte 0x0F, 0x34            /* SYSENTER */
    ud2
process_smoke_sysenter_end:

.balign 4
.global process_smoke_syscall_start
.global process_smoke_syscall_end
process_smoke_syscall_start:
    .byte 0x0F, 0x05            /* SYSCALL; SCE is disabled during CPL3. */
    ud2
process_smoke_syscall_end:

.balign 4
.global process_smoke_timeout_start
.global process_smoke_timeout_end
process_smoke_timeout_start:
process_smoke_timeout_loop:
    jmp process_smoke_timeout_loop
process_smoke_timeout_end:

.section .note.GNU-stack,"",@progbits
