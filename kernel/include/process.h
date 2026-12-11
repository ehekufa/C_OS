#ifndef COS_PROCESS_H
#define COS_PROCESS_H

#include "idt.h"
#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PROCESS_SYSCALL_EXIT           1U
#define PROCESS_SYSCALL_GET_STD_HANDLE 2U
#define PROCESS_SYSCALL_WRITE_FILE     3U
#define PROCESS_SYSCALL_WRITE          4U /* C_OS stdout/stderr write(fd, buf, count) */
#define PROCESS_SYSCALL_ENOSYS         38U
#define PROCESS_ERR_EIO                 5U
#define PROCESS_ERR_EBADF               9U
#define PROCESS_ERR_EFAULT             14U
#define PROCESS_ERR_EINVAL             22U
#define PROCESS_NATIVE_IMAGE_MAX       (1024U * 1024U)
#define PROCESS_CONSOLE_STDOUT_HANDLE  1U
#define PROCESS_CONSOLE_STDERR_HANDLE  2U
#define PROCESS_CONSOLE_STDOUT_REQUEST ((uint32_t)-11)
#define PROCESS_CONSOLE_STDERR_REQUEST ((uint32_t)-12)
#define PROCESS_CONSOLE_WRITE_MAX_BYTES (64U * 1024U)
/* Offsets in the top user stack page for the limited PE32 import stubs. */
#define PROCESS_PE32_EXIT_PROCESS_STUB_OFFSET 32U
#define PROCESS_PE32_GET_STD_HANDLE_STUB_OFFSET 64U
#define PROCESS_PE32_WRITE_FILE_STUB_OFFSET 96U
#define PROCESS_EXECUTION_MAX_TICKS     5000U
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
    PROCESS_START_ERROR_INTERRUPTS_DISABLED,
    PROCESS_START_ERROR_UNSUPPORTED_IMAGE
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

/* Invoked synchronously; bytes points to a temporary kernel buffer valid only during the call.
 * Return true only when the complete chunk has been accepted. */
typedef bool (*process_console_write_fn)(uint32_t handle, const uint8_t* bytes,
                                         uint32_t length, void* context);

/*
 * Run a flat i386 image synchronously in CPL3. This is not a PE/EXE or DEX/APK
 * loader. The caller must have paging, GDT/TSS, IDT, PIT and IRQs initialized;
 * interrupts must currently be enabled. The image is copied into writable user
 * pages and may terminate via int 0x80 (EAX=PROCESS_SYSCALL_EXIT, EBX=code) or
 * return from its entrypoint (EAX becomes the exit code); faults, cancellation,
 * and the PIT tick budget also stop it. Unknown calls return -PROCESS_SYSCALL_ENOSYS.
 * With the output variant, syscall 4 uses EAX=4, EBX=fd (1 stdout, 2 stderr),
 * ECX=user buffer, EDX=byte count; user ranges and lengths are checked and output
 * is forwarded in bounded chunks. Without an output callback, syscall 4 returns
 * -ENOSYS. Returns false only if setup fails.
 */
bool process_run_native(const void* image, uint32_t image_size, uint32_t entry_offset,
                        process_result_t* result);
bool process_run_native_with_output(const void* image, uint32_t image_size,
                                    uint32_t entry_offset,
                                    process_console_write_fn output,
                                    void* output_context,
                                    process_result_t* result);
/*
 * Initial PE32 console subset: i386 images up to the 1 MiB process limit. Imports
 * may be absent, limited to KERNEL32.DLL!ExitProcess, or (when output is supplied)
 * limited to KERNEL32.DLL!GetStdHandle and WriteFile plus ExitProcess. WriteFile
 * accepts only the C_OS stdout/stderr pseudo-handles, synchronous writes with a
 * null OVERLAPPED pointer of at most PROCESS_CONSOLE_WRITE_MAX_BYTES, and a
 * writable bytes-written pointer.
 * GUI subsystem, PE32+, CRT and other Windows APIs are unsupported. A returning
 * entrypoint exits through a small C_OS return trampoline.
 */
bool process_run_pe32_console(const void* file, uint32_t file_size,
                              process_result_t* result);
bool process_run_pe32_console_with_output(const void* file, uint32_t file_size,
                                          process_console_write_fn output,
                                          void* output_context,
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
