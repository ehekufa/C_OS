#include "process.h"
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

void process_handle_user_trap(registers_t* regs) {
    if (!regs || !process_is_running()) halt_on_invalid_user_trap();

    if (regs->int_no == 128U) {
        if (regs->eax == PROCESS_SYSCALL_EXIT) {
            current_process->exit_code = (int32_t)regs->ebx;
            current_process->reason = PROCESS_STOP_EXITED;
            current_process->running = false;
            longjmp(current_process->recovery, 1);
        }

        /* No user pointers are accepted by the initial syscall ABI. */
        regs->eax = (uint32_t)(0 - PROCESS_SYSCALL_ENOSYS);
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

bool process_run_native(const void* image, uint32_t image_size, uint32_t entry_offset,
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
    for (uint32_t i = 0; i < PROCESS_USER_STACK_PAGES; ++i) {
        uint32_t address = stack_base + i * PAGING_PAGE_SIZE;
        if (!paging_space_map_user_page(space, address, NULL, 0, PAGING_USER_PAGE_WRITE)) {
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
