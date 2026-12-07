#ifndef COS_PROCESS_H
#define COS_PROCESS_H

#include "idt.h"
#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PROCESS_SYSCALL_EXIT       1U
#define PROCESS_SYSCALL_ENOSYS     38U
#define PROCESS_NATIVE_IMAGE_MAX   (1024U * 1024U)
#define PROCESS_EXECUTION_MAX_TICKS 5000U
#define PROCESS_FAULT_SYSENTER     0x100U

typedef enum process_stop_reason {
    PROCESS_STOP_NOT_STARTED = 0,
    PROCESS_STOP_EXITED,
    PROCESS_STOP_FAULTED,
    PROCESS_STOP_TIMED_OUT,
    PROCESS_STOP_CANCELLED,
    PROCESS_STOP_START_ERROR
} process_stop_reason_t;

typedef enum process_start_error {
    PROCESS_START_ERROR_NONE = 0,
    PROCESS_START_ERROR_INVALID_ARGUMENT,
    PROCESS_START_ERROR_PAGING_UNAVAILABLE,
    PROCESS_START_ERROR_BUSY,
    PROCESS_START_ERROR_NO_MEMORY,
    PROCESS_START_ERROR_ADDRESS_SPACE,
    PROCESS_START_ERROR_ARCH_UNAVAILABLE,
    PROCESS_START_ERROR_TIMER_UNAVAILABLE,
    PROCESS_START_ERROR_INTERRUPTS_DISABLED
} process_start_error_t;

typedef struct process_result {
    process_stop_reason_t  reason;
    process_start_error_t  start_error;
    int32_t                exit_code;
    uint32_t               fault_vector;
    uint32_t               fault_error;
    uint32_t               fault_address;
    uint32_t               elapsed_ticks;
} process_result_t;

/*
 * Run a flat i386 image synchronously in CPL3. This is not a PE/EXE or DEX/APK
 * loader. The caller must have paging, GDT/TSS, IDT, PIT and IRQs initialized;
 * interrupts must currently be enabled. The image is copied into writable user
 * pages and must terminate via int 0x80 (EAX=PROCESS_SYSCALL_EXIT, EBX=code),
 * fault, cancellation request, or the PIT tick budget. Unknown calls return
 * -PROCESS_SYSCALL_ENOSYS. No syscall accepts user pointers. Returns false only if setup fails.
 */
bool process_run_native(const void* image, uint32_t image_size, uint32_t entry_offset,
                        process_result_t* result);
bool process_is_running(void);
/* Safe from an IRQ: requests cancellation; process_on_timer_tick performs the unwind. */
bool process_request_terminate(void);
/* Snapshot of the last completed run; PROCESS_STOP_NOT_STARTED before the first run. */
void process_get_last_result(process_result_t* result);

/* Called by the IDT dispatcher only for traps originating at CPL3. */
void process_handle_user_trap(registers_t* regs);
void process_handle_unsupported_sysenter(void);

/* Called after acknowledging each PIT IRQ. */
void process_on_timer_tick(void);

#ifdef __cplusplus
}
#endif

#endif /* COS_PROCESS_H */
