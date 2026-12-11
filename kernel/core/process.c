#include "process.h"
#include "pe.h"
#include "cpu.h"
#include "gdt.h"
#include "paging.h"
#include "pit.h"
#include "pmm.h"
#include "string.h"

#ifdef PROCESS_TEST
#include <setjmp.h>
extern uint32_t process_test_read_eflags(void);
extern void process_test_cli(void);
extern void process_test_sti(void);
extern void process_test_hlt(void);
extern uint32_t process_test_read_cr0(void);
extern void process_test_write_cr0(uint32_t value);
extern uint32_t process_test_read_cr4(void);
extern void process_test_write_cr4(uint32_t value);
extern uint32_t process_test_read_cr2(void);
extern bool process_test_read_user(uint32_t address, void* destination, uint32_t length);
extern bool process_test_write_user(uint32_t address, const void* source, uint32_t length);
extern void process_test_read_msr(uint32_t index, uint32_t* low, uint32_t* high);
extern void process_test_write_msr(uint32_t index, uint32_t low, uint32_t high);
extern void process_test_panic(void) __attribute__((noreturn));
#define cpu_cli process_test_cli
#define cpu_sti process_test_sti
#define cpu_hlt process_test_hlt
#else
#include "io.h"
#include "setjmp.h"
#endif

#define PROCESS_USER_STACK_PAGES  4U
#define PROCESS_KERNEL_STACK_SIZE (16U * 1024U)
#define PROCESS_USER_STACK_SIZE   (PROCESS_USER_STACK_PAGES * PAGING_PAGE_SIZE)
#define PROCESS_CONSOLE_WRITE_CHUNK_BYTES 256U

static const uint8_t process_return_trampoline[] = {
    0x89U, 0xC3U,                         /* mov ebx, eax */
    0xB8U, PROCESS_SYSCALL_EXIT, 0, 0, 0, /* mov eax, EXIT */
    0xCDU, 0x80U,                         /* int 0x80 */
    0x0FU, 0x0BU                          /* ud2 if the exit syscall ever returns */
};
static const uint8_t process_pe32_exit_process_stub[] = {
    0x8BU, 0x5CU, 0x24U, 0x04U,            /* mov ebx, [esp + 4] */
    0xB8U, PROCESS_SYSCALL_EXIT, 0, 0, 0, /* mov eax, EXIT */
    0xCDU, 0x80U,                          /* int 0x80 */
    0x0FU, 0x0BU                           /* ud2 if the exit syscall ever returns */
};
static const uint8_t process_pe32_get_std_handle_stub[] = {
    0x53U,                                  /* push ebx */
    0x8BU, 0x5CU, 0x24U, 0x08U,             /* mov ebx, [esp + 8] */
    0xB8U, PROCESS_SYSCALL_GET_STD_HANDLE, 0, 0, 0,
    0xCDU, 0x80U,                           /* int 0x80 */
    0x5BU,                                  /* pop ebx */
    0xC2U, 0x04U, 0x00U                    /* ret 4 */
};
static const uint8_t process_pe32_write_file_stub[] = {
    0x53U, 0x56U, 0x57U,                   /* preserve EBX, ESI, EDI */
    0x8BU, 0x5CU, 0x24U, 0x10U,            /* mov ebx, [esp + 16] : handle */
    0x8BU, 0x4CU, 0x24U, 0x14U,            /* mov ecx, [esp + 20] : buffer */
    0x8BU, 0x54U, 0x24U, 0x18U,            /* mov edx, [esp + 24] : byte count */
    0x8BU, 0x74U, 0x24U, 0x1CU,            /* mov esi, [esp + 28] : bytes written */
    0x8BU, 0x7CU, 0x24U, 0x20U,            /* mov edi, [esp + 32] : OVERLAPPED */
    0xB8U, PROCESS_SYSCALL_WRITE_FILE, 0, 0, 0,
    0xCDU, 0x80U,                           /* int 0x80 */
    0x5FU, 0x5EU, 0x5BU,                   /* restore EDI, ESI, EBX */
    0xC2U, 0x14U, 0x00U                    /* ret 20 */
};
static uint8_t process_user_stack_top_page[PAGING_PAGE_SIZE];

extern void arch_enter_user_mode(uint32_t entry_point, uint32_t user_stack);

typedef struct process_context {
    jmp_buf                     recovery;
    volatile bool               running;
    volatile uint32_t           elapsed_ticks;
    volatile process_stop_reason_t reason;
    volatile process_start_error_t start_error;
    volatile int32_t            exit_code;
    volatile uint32_t           fault_vector;
    volatile uint32_t           fault_error;
    volatile uint32_t           fault_address;
    process_console_write_fn    console_write;
    void*                       console_write_context;
} process_context_t;

static process_context_t        active_process;
static process_context_t* volatile current_process;
static volatile bool            terminate_requested;
static process_result_t         last_process_result;

typedef struct user_entry_msrs {
    bool     sysenter_supported;
    uint32_t sysenter_cs_low;
    uint32_t sysenter_cs_high;
    uint32_t sysenter_esp_low;
    uint32_t sysenter_esp_high;
    uint32_t sysenter_eip_low;
    uint32_t sysenter_eip_high;
    bool     syscall_supported;
    uint32_t efer_low;
    uint32_t efer_high;
} user_entry_msrs_t;

#define IA32_SYSENTER_CS  0x174U
#define IA32_SYSENTER_ESP 0x175U
#define IA32_SYSENTER_EIP 0x176U
#define IA32_EFER         0xC0000080U
#define EFER_SCE          (1U << 0)
#define CR0_EM              (1U << 2)
#define CR4_TSD             (1U << 2)
#define CR4_PCE             (1U << 8)
#define CR4_OSFXSR          (1U << 9)
#define CR4_OSXMMEXCPT      (1U << 10)
#define CR4_OSXSAVE         (1U << 18)
#define CR4_USER_RESTRICTED (CR4_PCE | CR4_OSFXSR | CR4_OSXMMEXCPT | CR4_OSXSAVE)
#define CPU_FEATURE_SEP     (1U << 11)
#define CPU_EXT_FEATURE_SYSCALL (1U << 11)

extern void arch_sysenter_user_violation(void);

static void read_msr(uint32_t index, uint32_t* low, uint32_t* high) {
#ifdef PROCESS_TEST
    process_test_read_msr(index, low, high);
#else
    __asm__ volatile ("rdmsr" : "=a"(*low), "=d"(*high) : "c"(index));
#endif
}

static void write_msr(uint32_t index, uint32_t low, uint32_t high) {
#ifdef PROCESS_TEST
    process_test_write_msr(index, low, high);
#else
    __asm__ volatile ("wrmsr" : : "c"(index), "a"(low), "d"(high));
#endif
}

static uint32_t read_eflags(void) {
#ifdef PROCESS_TEST
    return process_test_read_eflags();
#else
#if defined(__x86_64__)
    uint64_t value;
    __asm__ volatile ("pushfq; popq %0" : "=r"(value));
    return (uint32_t)value;
#else
    uint32_t value;
    __asm__ volatile ("pushfl; popl %0" : "=r"(value));
    return value;
#endif
#endif
}

static uint32_t read_cr0(void) {
#ifdef PROCESS_TEST
    return process_test_read_cr0();
#else
#if defined(__x86_64__)
    uint64_t value;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(value));
    return (uint32_t)value;
#else
    uint32_t value;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(value));
    return value;
#endif
#endif
}

static void write_cr0(uint32_t value) {
#ifdef PROCESS_TEST
    process_test_write_cr0(value);
#else
#if defined(__x86_64__)
    uint64_t wide_value = value;
    __asm__ volatile ("mov %0, %%cr0" : : "r"(wide_value) : "memory");
#else
    __asm__ volatile ("mov %0, %%cr0" : : "r"(value) : "memory");
#endif
#endif
}

static uint32_t read_cr4(void) {
#ifdef PROCESS_TEST
    return process_test_read_cr4();
#else
#if defined(__x86_64__)
    uint64_t value;
    __asm__ volatile ("mov %%cr4, %0" : "=r"(value));
    return (uint32_t)value;
#else
    uint32_t value;
    __asm__ volatile ("mov %%cr4, %0" : "=r"(value));
    return value;
#endif
#endif
}

static void write_cr4(uint32_t value) {
#ifdef PROCESS_TEST
    process_test_write_cr4(value);
#else
#if defined(__x86_64__)
    uint64_t wide_value = value;
    __asm__ volatile ("mov %0, %%cr4" : : "r"(wide_value) : "memory");
#else
    __asm__ volatile ("mov %0, %%cr4" : : "r"(value) : "memory");
#endif
#endif
}

static void save_user_entry_msrs(user_entry_msrs_t* saved) {
    memset(saved, 0, sizeof(*saved));
    const cpu_info_t* cpu = cpu_get_info();
    if (!cpu) return;

    if (cpu->features_edx & CPU_FEATURE_SEP) {
        saved->sysenter_supported = true;
        read_msr(IA32_SYSENTER_CS, &saved->sysenter_cs_low, &saved->sysenter_cs_high);
        read_msr(IA32_SYSENTER_ESP, &saved->sysenter_esp_low, &saved->sysenter_esp_high);
        read_msr(IA32_SYSENTER_EIP, &saved->sysenter_eip_low, &saved->sysenter_eip_high);
    }

    /* Keep inherited SYSCALL enabled only while no user code is running. */
    if (cpu->features_ext_edx & CPU_EXT_FEATURE_SYSCALL) {
        saved->syscall_supported = true;
        read_msr(IA32_EFER, &saved->efer_low, &saved->efer_high);
    }
}

static void configure_user_entry_msrs(uint32_t kernel_stack_top,
                                      const user_entry_msrs_t* saved) {
    if (saved->sysenter_supported) {
        write_msr(IA32_SYSENTER_CS, GDT_KERNEL_CODE_SELECTOR, 0);
        write_msr(IA32_SYSENTER_ESP, kernel_stack_top, 0);
        write_msr(IA32_SYSENTER_EIP,
                  (uint32_t)(uintptr_t)arch_sysenter_user_violation, 0);
    }
    if (saved->syscall_supported) {
        write_msr(IA32_EFER, saved->efer_low & ~EFER_SCE, saved->efer_high);
    }
}

static void restore_user_entry_msrs(const user_entry_msrs_t* saved) {
    if (saved->sysenter_supported) {
        write_msr(IA32_SYSENTER_CS, saved->sysenter_cs_low, saved->sysenter_cs_high);
        write_msr(IA32_SYSENTER_ESP, saved->sysenter_esp_low, saved->sysenter_esp_high);
        write_msr(IA32_SYSENTER_EIP, saved->sysenter_eip_low, saved->sysenter_eip_high);
    }
    if (saved->syscall_supported) {
        write_msr(IA32_EFER, saved->efer_low, saved->efer_high);
    }
}

static void restore_interrupt_state(uint32_t eflags) {
    if (eflags & (1U << 9)) cpu_sti();
    else                     cpu_cli();
}

static bool fail_start(process_result_t* result, process_start_error_t error) {
    process_result_t failure;
    memset(&failure, 0, sizeof(failure));
    failure.reason = PROCESS_STOP_START_ERROR;
    failure.start_error = error;
    *result = failure;
    last_process_result = failure;
    return false;
}

static void prepare_user_return_page(void) {
    const uint32_t return_address = PAGING_USER_LIMIT - PAGING_PAGE_SIZE;
    const uint32_t stack_offset = PAGING_PAGE_SIZE - 16U;
    memset(process_user_stack_top_page, 0, sizeof(process_user_stack_top_page));
    memcpy(process_user_stack_top_page, process_return_trampoline,
           sizeof(process_return_trampoline));
    memcpy(process_user_stack_top_page + PROCESS_PE32_EXIT_PROCESS_STUB_OFFSET,
           process_pe32_exit_process_stub, sizeof(process_pe32_exit_process_stub));
    memcpy(process_user_stack_top_page + PROCESS_PE32_GET_STD_HANDLE_STUB_OFFSET,
           process_pe32_get_std_handle_stub, sizeof(process_pe32_get_std_handle_stub));
    memcpy(process_user_stack_top_page + PROCESS_PE32_WRITE_FILE_STUB_OFFSET,
           process_pe32_write_file_stub, sizeof(process_pe32_write_file_stub));
    process_user_stack_top_page[stack_offset] = (uint8_t)return_address;
    process_user_stack_top_page[stack_offset + 1U] = (uint8_t)(return_address >> 8);
    process_user_stack_top_page[stack_offset + 2U] = (uint8_t)(return_address >> 16);
    process_user_stack_top_page[stack_offset + 3U] = (uint8_t)(return_address >> 24);
}

static bool ascii_case_equal(const char* left, const char* right) {
    if (!left || !right) return false;
    while (*left && *right) {
        char a = *left++;
        char b = *right++;
        if (a >= 'A' && a <= 'Z') a = (char)(a + ('a' - 'A'));
        if (b >= 'A' && b <= 'Z') b = (char)(b + ('a' - 'A'));
        if (a != b) return false;
    }
    return *left == '\0' && *right == '\0';
}

typedef struct process_pe32_resolver_context {
    bool console_output_available;
} process_pe32_resolver_context_t;

static bool resolve_pe32_import(const char* dll_name, const char* symbol_name,
                                uint16_t ordinal, uint64_t* address_out,
                                void* context) {
    const process_pe32_resolver_context_t* resolver =
        (const process_pe32_resolver_context_t*)context;
    uint32_t stub_offset;

    if (!address_out || ordinal != 0 || !symbol_name ||
        !ascii_case_equal(dll_name, "kernel32.dll")) {
        return false;
    }
    if (strcmp(symbol_name, "ExitProcess") == 0) {
        stub_offset = PROCESS_PE32_EXIT_PROCESS_STUB_OFFSET;
    } else if (resolver && resolver->console_output_available &&
               strcmp(symbol_name, "GetStdHandle") == 0) {
        stub_offset = PROCESS_PE32_GET_STD_HANDLE_STUB_OFFSET;
    } else if (resolver && resolver->console_output_available &&
               strcmp(symbol_name, "WriteFile") == 0) {
        stub_offset = PROCESS_PE32_WRITE_FILE_STUB_OFFSET;
    } else {
        return false;
    }
    *address_out = (uint64_t)PAGING_USER_LIMIT - PAGING_PAGE_SIZE + stub_offset;
    return true;
}

static void halt_on_invalid_user_trap(void) {
#ifdef PROCESS_TEST
    process_test_panic();
#else
    cpu_cli();
    for (;;) cpu_hlt();
#endif
}

static uint32_t read_cr2(void) {
#ifdef PROCESS_TEST
    return process_test_read_cr2();
#else
#if defined(__x86_64__)
    uint64_t address;
    __asm__ volatile ("mov %%cr2, %0" : "=r"(address));
    return (uint32_t)address;
#else
    uint32_t address;
    __asm__ volatile ("mov %%cr2, %0" : "=r"(address));
    return address;
#endif
#endif
}

bool process_is_running(void) {
    return current_process && current_process->running;
}

bool process_request_terminate(void) {
    if (!process_is_running()) return false;
    terminate_requested = true;
    return true;
}

void process_get_last_result(process_result_t* result) {
    if (result) *result = last_process_result;
}

static bool process_user_range_valid(uint32_t address, uint32_t length,
                                     bool require_write) {
    if (length == 0) return true;
    uint64_t end = (uint64_t)address + length;
    if (address < PAGING_USER_BASE || end > PAGING_USER_LIMIT || end <= address) {
        return false;
    }

    paging_space_t* space = paging_current_space();
    if (!space) return false;
    uint32_t page = address & ~(PAGING_PAGE_SIZE - 1U);
    uint32_t last_page = (uint32_t)(end - 1U) & ~(PAGING_PAGE_SIZE - 1U);
    for (;;) {
        bool writable = false;
        if (!paging_space_query_user_page(space, page, &writable) ||
            (require_write && !writable)) {
            return false;
        }
        if (page == last_page) break;
        page += PAGING_PAGE_SIZE;
    }
    return true;
}

static bool process_copy_from_user(uint32_t address, void* destination, uint32_t length) {
    if (length == 0) return true;
    if (!destination || !process_user_range_valid(address, length, false)) return false;
#ifdef PROCESS_TEST
    return process_test_read_user(address, destination, length);
#else
    memcpy(destination, (const void*)(uintptr_t)address, length);
    return true;
#endif
}

static bool process_copy_to_user(uint32_t address, const void* source, uint32_t length) {
    if (length == 0) return true;
    if (!source || !process_user_range_valid(address, length, true)) return false;
#ifdef PROCESS_TEST
    return process_test_write_user(address, source, length);
#else
    memcpy((void*)(uintptr_t)address, source, length);
    return true;
#endif
}

static bool process_write_file(uint32_t handle, uint32_t buffer_address,
                               uint32_t byte_count, uint32_t written_address,
                               uint32_t overlapped_address) {
    uint8_t chunk[PROCESS_CONSOLE_WRITE_CHUNK_BYTES];
    uint32_t bytes_written = 0;
    bool success = false;

    if (!written_address ||
        !process_user_range_valid(written_address, sizeof(bytes_written), true)) {
        return false;
    }
    if (!process_copy_to_user(written_address, &bytes_written, sizeof(bytes_written))) {
        return false;
    }
    if (!current_process->console_write ||
        (handle != PROCESS_CONSOLE_STDOUT_HANDLE && handle != PROCESS_CONSOLE_STDERR_HANDLE) ||
        overlapped_address != 0 || byte_count > PROCESS_CONSOLE_WRITE_MAX_BYTES ||
        !process_user_range_valid(buffer_address, byte_count, false)) {
        return false;
    }

    success = true;
    while (bytes_written < byte_count) {
        uint32_t amount = byte_count - bytes_written;
        if (amount > PROCESS_CONSOLE_WRITE_CHUNK_BYTES)
            amount = PROCESS_CONSOLE_WRITE_CHUNK_BYTES;
        if (!process_copy_from_user(buffer_address + bytes_written, chunk, amount) ||
            !current_process->console_write(handle, chunk, amount,
                                            current_process->console_write_context)) {
            success = false;
            break;
        }
        bytes_written += amount;
    }
    (void)process_copy_to_user(written_address, &bytes_written, sizeof(bytes_written));
    return success;
}

static int32_t process_sys_write(uint32_t handle, uint32_t buffer_address,
                                 uint32_t byte_count) {
    uint8_t chunk[PROCESS_CONSOLE_WRITE_CHUNK_BYTES];
    uint32_t bytes_written = 0;

    if (!current_process->console_write) return -(int32_t)PROCESS_SYSCALL_ENOSYS;
    if (handle != PROCESS_CONSOLE_STDOUT_HANDLE &&
        handle != PROCESS_CONSOLE_STDERR_HANDLE) return -(int32_t)PROCESS_ERR_EBADF;
    if (byte_count > PROCESS_CONSOLE_WRITE_MAX_BYTES) return -(int32_t)PROCESS_ERR_EINVAL;
    if (byte_count == 0) return 0;
    if (!process_user_range_valid(buffer_address, byte_count, false))
        return -(int32_t)PROCESS_ERR_EFAULT;

    while (bytes_written < byte_count) {
        uint32_t amount = byte_count - bytes_written;
        if (amount > PROCESS_CONSOLE_WRITE_CHUNK_BYTES)
            amount = PROCESS_CONSOLE_WRITE_CHUNK_BYTES;
        if (!process_copy_from_user(buffer_address + bytes_written, chunk, amount)) {
            return bytes_written ? (int32_t)bytes_written : -(int32_t)PROCESS_ERR_EFAULT;
        }
        if (!current_process->console_write(handle, chunk, amount,
                                             current_process->console_write_context)) {
            return bytes_written ? (int32_t)bytes_written : -(int32_t)PROCESS_ERR_EIO;
        }
        bytes_written += amount;
    }
    return (int32_t)bytes_written;
}

void process_handle_user_trap(registers_t* regs) {
    if (!regs || !process_is_running()) halt_on_invalid_user_trap();

    if (regs->int_no == 128U) {
        if (regs->eax == PROCESS_SYSCALL_EXIT) {
            current_process->exit_code = (int32_t)regs->ebx;
            current_process->reason = PROCESS_STOP_EXITED;
            current_process->running = false;
            longjmp(current_process->recovery, 1);
        }
        if (regs->eax == PROCESS_SYSCALL_GET_STD_HANDLE) {
            if (!current_process->console_write) {
                regs->eax = (uint32_t)(0U - PROCESS_SYSCALL_ENOSYS);
            } else if ((uint32_t)regs->ebx == PROCESS_CONSOLE_STDOUT_REQUEST) {
                regs->eax = PROCESS_CONSOLE_STDOUT_HANDLE;
            } else if ((uint32_t)regs->ebx == PROCESS_CONSOLE_STDERR_REQUEST) {
                regs->eax = PROCESS_CONSOLE_STDERR_HANDLE;
            } else {
                regs->eax = 0;
            }
            return;
        }
        if (regs->eax == PROCESS_SYSCALL_WRITE_FILE) {
            if (!current_process->console_write) {
                regs->eax = (uint32_t)(0U - PROCESS_SYSCALL_ENOSYS);
            } else {
                regs->eax = process_write_file((uint32_t)regs->ebx,
                    (uint32_t)regs->ecx, (uint32_t)regs->edx,
                    (uint32_t)regs->esi, (uint32_t)regs->edi) ? 1U : 0U;
            }
            return;
        }
        if (regs->eax == PROCESS_SYSCALL_WRITE) {
            regs->eax = (uint32_t)process_sys_write((uint32_t)regs->ebx,
                                                     (uint32_t)regs->ecx,
                                                     (uint32_t)regs->edx);
            return;
        }

        regs->eax = (uint32_t)(0U - PROCESS_SYSCALL_ENOSYS);
        return;
    }

    current_process->fault_vector = regs->int_no;
    current_process->fault_error = regs->err_code;
    current_process->fault_address = (regs->int_no == 14U) ? read_cr2() : 0;
    current_process->reason = PROCESS_STOP_FAULTED;
    current_process->running = false;
    longjmp(current_process->recovery, 1);
}

void process_handle_unsupported_sysenter(void) {
    if (!process_is_running()) halt_on_invalid_user_trap();

    current_process->fault_vector = PROCESS_FAULT_SYSENTER;
    current_process->fault_error = 0;
    current_process->fault_address = 0;
    current_process->reason = PROCESS_STOP_FAULTED;
    current_process->running = false;
    longjmp(current_process->recovery, 1);
}

void process_on_timer_tick(void) {
    if (!process_is_running()) return;

    if (terminate_requested) {
        current_process->reason = PROCESS_STOP_CANCELLED;
        current_process->running = false;
        longjmp(current_process->recovery, 1);
    }

    if (current_process->elapsed_ticks < PROCESS_EXECUTION_MAX_TICKS) {
        current_process->elapsed_ticks++;
    }
    if (current_process->elapsed_ticks >= PROCESS_EXECUTION_MAX_TICKS) {
        current_process->reason = PROCESS_STOP_TIMED_OUT;
        current_process->running = false;
        longjmp(current_process->recovery, 1);
    }
}

static bool process_run_native_internal(const void* image, uint32_t image_size,
                                        uint32_t entry_offset,
                                        process_console_write_fn console_write,
                                        void* console_write_context,
                                        process_result_t* result) {
    if (!result) return false;

    if (!image || image_size == 0 || image_size > PROCESS_NATIVE_IMAGE_MAX ||
        entry_offset >= image_size) {
        return fail_start(result, PROCESS_START_ERROR_INVALID_ARGUMENT);
    }
    if (!paging_is_active() || !paging_kernel_space()) {
        return fail_start(result, PROCESS_START_ERROR_PAGING_UNAVAILABLE);
    }
    if (!cpu_is_detected() || !idt_is_initialized() || gdt_get_kernel_stack() == 0) {
        return fail_start(result, PROCESS_START_ERROR_ARCH_UNAVAILABLE);
    }
    if (!pit_is_initialized()) {
        return fail_start(result, PROCESS_START_ERROR_TIMER_UNAVAILABLE);
    }

    uint32_t previous_eflags = read_eflags();
    if ((previous_eflags & (1U << 9)) == 0) {
        return fail_start(result, PROCESS_START_ERROR_INTERRUPTS_DISABLED);
    }

    /* The allocator and paging structures are not IRQ-safe; prepare them atomically. */
    cpu_cli();
    if (process_is_running()) {
        restore_interrupt_state(previous_eflags);
        return fail_start(result, PROCESS_START_ERROR_BUSY);
    }

    paging_space_t* space = paging_space_create();
    if (!space) {
        restore_interrupt_state(previous_eflags);
        return fail_start(result, PROCESS_START_ERROR_NO_MEMORY);
    }

    void* kernel_stack = kmalloc_aligned(PROCESS_KERNEL_STACK_SIZE, PAGING_PAGE_SIZE);
    if (!kernel_stack) {
        paging_space_destroy(space);
        restore_interrupt_state(previous_eflags);
        return fail_start(result, PROCESS_START_ERROR_NO_MEMORY);
    }

    const uint8_t* source = (const uint8_t*)image;
    uint32_t offset = 0;
    while (offset < image_size) {
        uint32_t remaining = image_size - offset;
        uint32_t amount = (remaining < PAGING_PAGE_SIZE) ? remaining : PAGING_PAGE_SIZE;
        uint32_t address = PAGING_USER_BASE + offset;
        if (!paging_space_map_user_page(space, address, source + offset, amount,
                                        PAGING_USER_PAGE_WRITE)) {
            paging_space_destroy(space);
            kfree_aligned(kernel_stack);
            restore_interrupt_state(previous_eflags);
            return fail_start(result, PROCESS_START_ERROR_NO_MEMORY);
        }
        offset += amount;
    }

    const uint32_t stack_base = PAGING_USER_LIMIT - PROCESS_USER_STACK_SIZE;
    prepare_user_return_page();
    for (uint32_t i = 0; i < PROCESS_USER_STACK_PAGES; ++i) {
        uint32_t address = stack_base + i * PAGING_PAGE_SIZE;
        const bool top_page = i + 1U == PROCESS_USER_STACK_PAGES;
        const void* initial_data = top_page ? process_user_stack_top_page : NULL;
        const uint32_t initial_size = top_page ? PAGING_PAGE_SIZE : 0U;
        if (!paging_space_map_user_page(space, address, initial_data, initial_size,
                                        PAGING_USER_PAGE_WRITE)) {
            paging_space_destroy(space);
            kfree_aligned(kernel_stack);
            restore_interrupt_state(previous_eflags);
            return fail_start(result, PROCESS_START_ERROR_NO_MEMORY);
        }
    }

    paging_space_t* previous_space = paging_current_space();
    if (!previous_space) previous_space = paging_kernel_space();
    uint32_t previous_kernel_stack = gdt_get_kernel_stack();
    uint32_t previous_cr0 = read_cr0();
    uint32_t previous_cr4 = read_cr4();

    user_entry_msrs_t saved_entry_msrs;
    save_user_entry_msrs(&saved_entry_msrs);
    memset(&active_process, 0, sizeof(active_process));
    active_process.reason = PROCESS_STOP_NOT_STARTED;
    active_process.console_write = console_write;
    active_process.console_write_context = console_write_context;
    terminate_requested = false;

    int resume_value = setjmp(active_process.recovery);
    if (resume_value == 0) {
        current_process = &active_process;
        active_process.running = true;
        uint32_t kernel_stack_top =
            (uint32_t)(uintptr_t)((uint8_t*)kernel_stack + PROCESS_KERNEL_STACK_SIZE);
        gdt_set_kernel_stack(kernel_stack_top);

        if (!paging_space_switch(space)) {
            active_process.running = false;
            current_process = NULL;
            active_process.reason = PROCESS_STOP_START_ERROR;
            active_process.start_error = PROCESS_START_ERROR_ADDRESS_SPACE;
        } else {
            configure_user_entry_msrs(kernel_stack_top, &saved_entry_msrs);
            write_cr4((previous_cr4 | CR4_TSD) & ~CR4_USER_RESTRICTED);
            write_cr0(previous_cr0 | CR0_EM); /* CPL3 may not corrupt the kernel's FP state. */

            uint32_t entry_point = PAGING_USER_BASE + entry_offset;
            uint32_t user_stack = PAGING_USER_LIMIT - 16U;
            arch_enter_user_mode(entry_point, user_stack);

            /* The assembly entry is not expected to return. Treat it as a failed run if it does. */
            active_process.running = false;
            current_process = NULL;
            active_process.reason = PROCESS_STOP_FAULTED;
            active_process.fault_vector = UINT32_MAX;
        }
    }

    /* User mode ran with FP/SSE and privileged counters restricted; restore kernel state. */
    write_cr0(previous_cr0);
    write_cr4(previous_cr4);
    restore_user_entry_msrs(&saved_entry_msrs);

    active_process.running = false;
    current_process = NULL;
    active_process.console_write = NULL;
    active_process.console_write_context = NULL;
    if (!paging_space_switch(previous_space)) {
        (void)paging_space_switch(paging_kernel_space());
    }
    gdt_set_kernel_stack(previous_kernel_stack);

    process_result_t final_result;
    memset(&final_result, 0, sizeof(final_result));
    final_result.reason = active_process.reason;
    final_result.start_error = active_process.start_error;
    final_result.exit_code = active_process.exit_code;
    final_result.fault_vector = active_process.fault_vector;
    final_result.fault_error = active_process.fault_error;
    final_result.fault_address = active_process.fault_address;
    final_result.elapsed_ticks = active_process.elapsed_ticks;

    bool started = active_process.reason == PROCESS_STOP_EXITED ||
        active_process.reason == PROCESS_STOP_FAULTED ||
        active_process.reason == PROCESS_STOP_TIMED_OUT ||
        active_process.reason == PROCESS_STOP_CANCELLED;
    paging_space_destroy(space);
    kfree_aligned(kernel_stack);

    *result = final_result;
    last_process_result = final_result;
    terminate_requested = false;
    restore_interrupt_state(previous_eflags);
    return started;
}

bool process_run_native(const void* image, uint32_t image_size, uint32_t entry_offset,
                        process_result_t* result) {
    return process_run_native_internal(image, image_size, entry_offset, NULL, NULL, result);
}

bool process_run_native_with_output(const void* image, uint32_t image_size,
                                    uint32_t entry_offset,
                                    process_console_write_fn output,
                                    void* output_context,
                                    process_result_t* result) {
    return process_run_native_internal(image, image_size, entry_offset, output,
                                       output_context, result);
}

bool process_run_pe32_console_with_output(const void* file, uint32_t file_size,
                                          process_console_write_fn output,
                                          void* output_context,
                                          process_result_t* result) {
    if (!result) return false;
    if (!file || file_size == 0) return fail_start(result, PROCESS_START_ERROR_INVALID_ARGUMENT);
    if (file_size > PE_MAX_IMAGE_BYTES)
        return fail_start(result, PROCESS_START_ERROR_UNSUPPORTED_IMAGE);

    pe_image_info_t info;
    process_pe32_resolver_context_t resolver_context;
    resolver_context.console_output_available = output != NULL;
    pe_status_t status = pe_validate_console_image((const uint8_t*)file,
                                                    (size_t)file_size, &info);
    if (status != PE_STATUS_OK || info.machine != PE_MACHINE_I386 || info.bits != 32U ||
        info.subsystem != PE_SUBSYSTEM_WINDOWS_CUI || info.has_bound_imports ||
        info.has_delay_imports || info.image_size == 0 ||
        info.image_size > PROCESS_NATIVE_IMAGE_MAX) {
        return fail_start(result, PROCESS_START_ERROR_UNSUPPORTED_IMAGE);
    }

    uint8_t* loaded_image = (uint8_t*)kmalloc(info.image_size);
    if (!loaded_image) return fail_start(result, PROCESS_START_ERROR_NO_MEMORY);

    status = pe_load_console_image_with_imports((const uint8_t*)file,
                                                (size_t)file_size, PAGING_USER_BASE,
                                                loaded_image, info.image_size,
                                                resolve_pe32_import, &resolver_context, &info);
    if (status != PE_STATUS_OK) {
        kfree(loaded_image);
        return fail_start(result, PROCESS_START_ERROR_UNSUPPORTED_IMAGE);
    }

    const bool started = process_run_native_internal(loaded_image, info.image_size,
        info.entry_rva, output, output_context, result);
    kfree(loaded_image);
    return started;
}

bool process_run_pe32_console(const void* file, uint32_t file_size,
                              process_result_t* result) {
    return process_run_pe32_console_with_output(file, file_size, NULL, NULL, result);
}
