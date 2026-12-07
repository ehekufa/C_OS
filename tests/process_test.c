/*
 * Hosted control-flow test for process_run_native. This exercises the kernel-side
 * setup/cleanup and trap policy with mocked architecture/paging hooks; it does
 * NOT execute CPL3 or validate real page tables, IDT gates, TSS stack switches,
 * SYSENTER, or privileged-register behavior.
 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu.h"
#include "gdt.h"
#include "paging.h"
#include "pit.h"
#include "pmm.h"
#include "process.h"

#define TEST_EFLAGS_IF       (1U << 9)
#define TEST_CR0_EM          (1U << 2)
#define TEST_CR4_TSD         (1U << 2)
#define TEST_CR4_PCE         (1U << 8)
#define TEST_CR4_OSFXSR      (1U << 9)
#define TEST_CR4_OSXMMEXCPT  (1U << 10)
#define TEST_CR4_OSXSAVE     (1U << 18)
#define TEST_CR4_RESTRICTED  (TEST_CR4_PCE | TEST_CR4_OSFXSR | \
                              TEST_CR4_OSXMMEXCPT | TEST_CR4_OSXSAVE)
#define TEST_SYSENTER_CS     0x174U
#define TEST_SYSENTER_ESP    0x175U
#define TEST_SYSENTER_EIP    0x176U
#define TEST_EFER            0xC0000080U
#define TEST_EFER_SCE        (1U << 0)
#define TEST_KERNEL_STACK    (16U * 1024U)
#define TEST_MAX_MAPS        300U

typedef enum user_action {
    USER_EXIT,
    USER_UNKNOWN_SYSCALL_THEN_EXIT,
    USER_PAGE_FAULT,
    USER_INVALID_OPCODE,
    USER_SYSENTER,
    USER_TIMEOUT,
    USER_CANCEL,
    USER_RETURNED
} user_action_t;

typedef struct map_record {
    uint32_t address;
    uint32_t initial_size;
    uint32_t flags;
} map_record_t;

typedef struct fake_msr {
    uint32_t index;
    uint32_t low;
    uint32_t high;
} fake_msr_t;

static cpu_info_t       fake_cpu;
static bool             fake_cpu_ready;
static bool             fake_paging_ready;
static bool             fake_idt_ready;
static bool             fake_pit_ready;
static uint32_t         fake_eflags;
static uint32_t         fake_cr0;
static uint32_t         fake_cr4;
static uint32_t         fake_cr2;
static uint32_t         fake_cr2_read_calls;
static uint32_t         fake_kernel_stack_top;
static paging_space_t*  fake_current_space;
static int              fake_kernel_space_storage;
static int              fake_user_space_storage;
static bool             fake_create_space_failure;
static bool             fake_stack_alloc_failure;
static bool             fake_switch_user_failure;
static uint32_t         fake_fail_map_call;
static uint32_t         fake_map_calls;
static uint32_t         fake_space_create_calls;
static uint32_t         fake_space_destroy_calls;
static uint32_t         fake_stack_alloc_calls;
static uint32_t         fake_stack_free_calls;
static uint32_t         fake_cli_calls;
static uint32_t         fake_sti_calls;
static map_record_t     fake_maps[TEST_MAX_MAPS];
static uint8_t          fake_copied_image[PROCESS_NATIVE_IMAGE_MAX];
static fake_msr_t       fake_msrs[4];
static uint32_t         fake_msr_count;
static user_action_t    fake_user_action;
static uint32_t         fake_expected_entry;
static bool             fake_expect_fast_syscalls;
static uint32_t         fake_seen_entry;
static uint32_t         fake_seen_user_stack;
static uint8_t          fake_kernel_stack[TEST_KERNEL_STACK] __attribute__((aligned(4096)));
static uint8_t          sample_image[5001];

static paging_space_t* kernel_space(void) {
    return (paging_space_t*)&fake_kernel_space_storage;
}

static paging_space_t* user_space(void) {
    return (paging_space_t*)&fake_user_space_storage;
}

static fake_msr_t* find_msr(uint32_t index) {
    for (uint32_t i = 0; i < fake_msr_count; ++i) {
        if (fake_msrs[i].index == index) return &fake_msrs[i];
    }
    assert(!"unexpected MSR index");
    return NULL;
}

static void expect_start_error(process_result_t* result, process_start_error_t error) {
    assert(result->reason == PROCESS_STOP_START_ERROR);
    assert(result->start_error == error);
    assert(result->exit_code == 0);
    assert(result->fault_vector == 0);
    assert(result->fault_error == 0);
    assert(result->fault_address == 0);
    assert(result->elapsed_ticks == 0);
}

static void reset_fakes(void) {
    memset(&fake_cpu, 0, sizeof(fake_cpu));
    fake_cpu.features_edx = (1U << 11);      /* SEP / SYSENTER */
    fake_cpu.features_ext_edx = (1U << 11);  /* SYSCALL */
    fake_cpu_ready = true;
    fake_paging_ready = true;
    fake_idt_ready = true;
    fake_pit_ready = true;
    fake_eflags = 0x202U;
    fake_cr0 = 0x80010001U; /* PG, WP, PE; EM initially clear. */
    fake_cr4 = TEST_CR4_RESTRICTED | 0x01U;
    fake_cr2 = 0xDEADC0DEU;
    fake_cr2_read_calls = 0;
    fake_kernel_stack_top = 0x13572468U;
    fake_current_space = kernel_space();
    fake_create_space_failure = false;
    fake_stack_alloc_failure = false;
    fake_switch_user_failure = false;
    fake_fail_map_call = 0;
    fake_map_calls = 0;
    fake_space_create_calls = 0;
    fake_space_destroy_calls = 0;
    fake_stack_alloc_calls = 0;
    fake_stack_free_calls = 0;
    fake_cli_calls = 0;
    fake_sti_calls = 0;
    memset(fake_maps, 0, sizeof(fake_maps));
    memset(fake_copied_image, 0, sizeof(fake_copied_image));
    fake_msr_count = 4;
    fake_msrs[0] = (fake_msr_t){ TEST_SYSENTER_CS,  0x55U, 0 };
    fake_msrs[1] = (fake_msr_t){ TEST_SYSENTER_ESP, 0x11223344U, 0 };
    fake_msrs[2] = (fake_msr_t){ TEST_SYSENTER_EIP, 0x55667788U, 0 };
    fake_msrs[3] = (fake_msr_t){ TEST_EFER, 0x201U, 0 };
    fake_user_action = USER_EXIT;
    fake_expected_entry = 0;
    fake_expect_fast_syscalls = true;
    fake_seen_entry = 0;
    fake_seen_user_stack = 0;
    for (uint32_t i = 0; i < sizeof(sample_image); ++i) {
        sample_image[i] = (uint8_t)(i * 37U + 11U);
    }
}

bool cpu_is_detected(void) {
    return fake_cpu_ready;
}

const cpu_info_t* cpu_get_info(void) {
    return &fake_cpu;
}

bool idt_is_initialized(void) {
    return fake_idt_ready;
}

bool pit_is_initialized(void) {
    return fake_pit_ready;
}

bool paging_is_active(void) {
    return fake_paging_ready;
}

paging_space_t* paging_kernel_space(void) {
    return fake_paging_ready ? kernel_space() : NULL;
}

paging_space_t* paging_current_space(void) {
    return fake_current_space;
}

paging_space_t* paging_space_create(void) {
    fake_space_create_calls++;
    return fake_create_space_failure ? NULL : user_space();
}

bool paging_space_switch(paging_space_t* space) {
    if (!space) return false;
    if (space == user_space() && fake_switch_user_failure) return false;
    fake_current_space = space;
    return true;
}

bool paging_space_map_user_page(paging_space_t* space, uint32_t address,
                                const void* initial_data, uint32_t initial_size,
                                uint32_t flags) {
    assert(space == user_space());
    assert(fake_map_calls < TEST_MAX_MAPS);
    fake_map_calls++;
    if (fake_fail_map_call == fake_map_calls) return false;

    map_record_t* record = &fake_maps[fake_map_calls - 1U];
    record->address = address;
    record->initial_size = initial_size;
    record->flags = flags;
    if (initial_size != 0) {
        assert(initial_data != NULL);
        assert(address >= PAGING_USER_BASE);
        uint32_t offset = address - PAGING_USER_BASE;
        assert(offset <= PROCESS_NATIVE_IMAGE_MAX);
        assert(initial_size <= PROCESS_NATIVE_IMAGE_MAX - offset);
        memcpy(fake_copied_image + offset, initial_data, initial_size);
    } else {
        assert(initial_data == NULL);
    }
    return true;
}

void paging_space_destroy(paging_space_t* space) {
    assert(space == user_space());
    assert(fake_current_space != user_space());
    fake_space_destroy_calls++;
}

void* kmalloc_aligned(size_t size, size_t alignment) {
    fake_stack_alloc_calls++;
    assert(size == TEST_KERNEL_STACK);
    assert(alignment == PAGING_PAGE_SIZE);
    return fake_stack_alloc_failure ? NULL : fake_kernel_stack;
}

void kfree_aligned(void* ptr) {
    assert(ptr == fake_kernel_stack);
    fake_stack_free_calls++;
}

uint32_t gdt_get_kernel_stack(void) {
    return fake_kernel_stack_top;
}

void gdt_set_kernel_stack(uint32_t stack_top) {
    fake_kernel_stack_top = stack_top;
}

void process_test_cli(void) {
    fake_cli_calls++;
    fake_eflags &= ~TEST_EFLAGS_IF;
}

void process_test_sti(void) {
    fake_sti_calls++;
    fake_eflags |= TEST_EFLAGS_IF;
}

void process_test_hlt(void) {
    abort();
}

uint32_t process_test_read_eflags(void) {
    return fake_eflags;
}

uint32_t process_test_read_cr0(void) {
    return fake_cr0;
}

void process_test_write_cr0(uint32_t value) {
    fake_cr0 = value;
}

uint32_t process_test_read_cr4(void) {
    return fake_cr4;
}

void process_test_write_cr4(uint32_t value) {
    fake_cr4 = value;
}

uint32_t process_test_read_cr2(void) {
    fake_cr2_read_calls++;
    return fake_cr2;
}

void process_test_read_msr(uint32_t index, uint32_t* low, uint32_t* high) {
    fake_msr_t* msr = find_msr(index);
    *low = msr->low;
    *high = msr->high;
}

void process_test_write_msr(uint32_t index, uint32_t low, uint32_t high) {
    fake_msr_t* msr = find_msr(index);
    msr->low = low;
    msr->high = high;
}

void process_test_panic(void) {
    abort();
}

void arch_sysenter_user_violation(void) {
    /* Address-only stub; the hosted test never executes this assembly entry. */
}

static void user_trap(registers_t* regs) {
    fake_eflags &= ~TEST_EFLAGS_IF; /* Model the interrupt gate clearing IF. */
    process_handle_user_trap(regs);
    fake_eflags |= TEST_EFLAGS_IF;  /* Model IRET for a returning syscall. */
}

static void assert_user_restrictions(void) {
    assert((fake_cr0 & TEST_CR0_EM) != 0);
    assert((fake_cr4 & TEST_CR4_TSD) != 0);
    assert((fake_cr4 & TEST_CR4_RESTRICTED) == 0);
    assert(fake_current_space == user_space());
    assert(process_is_running());
    assert((fake_eflags & TEST_EFLAGS_IF) != 0);
    if (fake_expect_fast_syscalls) {
        assert(find_msr(TEST_SYSENTER_CS)->low == GDT_KERNEL_CODE_SELECTOR);
        assert(find_msr(TEST_SYSENTER_ESP)->low == fake_kernel_stack_top);
        assert(find_msr(TEST_SYSENTER_EIP)->low ==
               (uint32_t)(uintptr_t)&arch_sysenter_user_violation);
        assert((find_msr(TEST_EFER)->low & TEST_EFER_SCE) == 0);
    }
}

void arch_enter_user_mode(uint32_t entry_point, uint32_t user_stack) {
    fake_seen_entry = entry_point;
    fake_seen_user_stack = user_stack;
    fake_eflags = 0x202U; /* Model the prepared CPL3 EFLAGS loaded by IRET. */
    assert_user_restrictions();

    switch (fake_user_action) {
        case USER_EXIT: {
            registers_t regs = {0};
            regs.cs = GDT_USER_CODE_SELECTOR;
            regs.int_no = 128U;
            regs.eax = PROCESS_SYSCALL_EXIT;
            regs.ebx = 42U;
            user_trap(&regs);
            break;
        }
        case USER_UNKNOWN_SYSCALL_THEN_EXIT: {
            registers_t regs = {0};
            regs.cs = GDT_USER_CODE_SELECTOR;
            regs.int_no = 128U;
            regs.eax = 99U;
            user_trap(&regs);
            assert(regs.eax == (uint32_t)(0U - PROCESS_SYSCALL_ENOSYS));
            regs.eax = PROCESS_SYSCALL_EXIT;
            regs.ebx = (uint32_t)-7;
            user_trap(&regs);
            break;
        }
        case USER_PAGE_FAULT: {
            registers_t regs = {0};
            regs.cs = GDT_USER_CODE_SELECTOR;
            regs.int_no = 14U;
            regs.err_code = 5U;
            user_trap(&regs);
            break;
        }
        case USER_INVALID_OPCODE: {
            registers_t regs = {0};
            regs.cs = GDT_USER_CODE_SELECTOR;
            regs.int_no = 6U;
            regs.err_code = 0;
            user_trap(&regs);
            break;
        }
        case USER_SYSENTER:
            fake_eflags &= ~TEST_EFLAGS_IF;
            process_handle_unsupported_sysenter();
            break;
        case USER_TIMEOUT:
            for (uint32_t i = 0; i < PROCESS_EXECUTION_MAX_TICKS; ++i) {
                fake_eflags &= ~TEST_EFLAGS_IF;
                process_on_timer_tick();
                fake_eflags |= TEST_EFLAGS_IF;
            }
            break;
        case USER_CANCEL:
            assert(process_request_terminate());
            fake_eflags &= ~TEST_EFLAGS_IF;
            process_on_timer_tick();
            fake_eflags |= TEST_EFLAGS_IF;
            break;
        case USER_RETURNED:
            /* Deliberately violate the arch-entry no-return contract. */
            fake_eflags &= ~TEST_EFLAGS_IF;
            return;
    }
}

static void assert_clean_return(uint32_t original_kernel_stack, uint32_t original_cr0,
                                uint32_t original_cr4) {
    assert(!process_is_running());
    assert(fake_current_space == kernel_space());
    assert(fake_kernel_stack_top == original_kernel_stack);
    assert(fake_cr0 == original_cr0);
    assert(fake_cr4 == original_cr4);
    assert(fake_eflags & TEST_EFLAGS_IF);
    assert(fake_sti_calls == 1U);
    assert(fake_space_destroy_calls == 1U);
    assert(fake_stack_free_calls == 1U);
}

static void test_successful_exit_and_mapping(void) {
    reset_fakes();
    process_result_t result;
    uint32_t original_stack = fake_kernel_stack_top;
    uint32_t original_cr0 = fake_cr0;
    uint32_t original_cr4 = fake_cr4;
    fake_user_action = USER_EXIT;
    fake_expected_entry = 123U;

    assert(process_run_native(sample_image, sizeof(sample_image), fake_expected_entry, &result));
    assert(result.reason == PROCESS_STOP_EXITED);
    assert(result.start_error == PROCESS_START_ERROR_NONE);
    assert(result.exit_code == 42);
    assert(result.elapsed_ticks == 0);
    assert(fake_seen_entry == PAGING_USER_BASE + fake_expected_entry);
    assert(fake_seen_user_stack == PAGING_USER_LIMIT - 16U);
    assert(fake_map_calls == 6U); /* Two image pages plus four stack pages. */
    assert(fake_maps[0].address == PAGING_USER_BASE);
    assert(fake_maps[0].initial_size == PAGING_PAGE_SIZE);
    assert(fake_maps[1].address == PAGING_USER_BASE + PAGING_PAGE_SIZE);
    assert(fake_maps[1].initial_size == sizeof(sample_image) - PAGING_PAGE_SIZE);
    assert(memcmp(fake_copied_image, sample_image, sizeof(sample_image)) == 0);
    for (uint32_t i = 2; i < 6; ++i) {
        assert(fake_maps[i].address == PAGING_USER_LIMIT - 4U * PAGING_PAGE_SIZE +
               (i - 2U) * PAGING_PAGE_SIZE);
        assert(fake_maps[i].initial_size == 0);
        assert(fake_maps[i].flags == PAGING_USER_PAGE_WRITE);
    }
    assert(find_msr(TEST_SYSENTER_CS)->low == 0x55U);
    assert(find_msr(TEST_SYSENTER_ESP)->low == 0x11223344U);
    assert(find_msr(TEST_SYSENTER_EIP)->low == 0x55667788U);
    assert(find_msr(TEST_EFER)->low == 0x201U);
    assert_clean_return(original_stack, original_cr0, original_cr4);
}

static void test_unknown_syscall_returns_enosys(void) {
    reset_fakes();
    process_result_t result;
    fake_user_action = USER_UNKNOWN_SYSCALL_THEN_EXIT;

    assert(process_run_native(sample_image, sizeof(sample_image), 0, &result));
    assert(result.reason == PROCESS_STOP_EXITED);
    assert(result.exit_code == -7);
    assert_clean_return(0x13572468U, 0x80010001U, TEST_CR4_RESTRICTED | 0x01U);
}

static void test_user_fault_capture(void) {
    reset_fakes();
    process_result_t result;
    fake_user_action = USER_PAGE_FAULT;

    assert(process_run_native(sample_image, 1, 0, &result));
    assert(result.reason == PROCESS_STOP_FAULTED);
    assert(result.fault_vector == 14U);
    assert(result.fault_error == 5U);
    assert(result.fault_address == 0xDEADC0DEU);
    assert(fake_cr2_read_calls == 1U); /* Capture CR2 once before a later fault can replace it. */
    assert_clean_return(0x13572468U, 0x80010001U, TEST_CR4_RESTRICTED | 0x01U);
}

static void test_other_fault_and_sysenter_violation(void) {
    reset_fakes();
    process_result_t result;
    fake_user_action = USER_INVALID_OPCODE;
    assert(process_run_native(sample_image, 1, 0, &result));
    assert(result.reason == PROCESS_STOP_FAULTED);
    assert(result.fault_vector == 6U);
    assert(result.fault_error == 0);
    assert(result.fault_address == 0);
    assert(fake_cr2_read_calls == 0U);
    assert_clean_return(0x13572468U, 0x80010001U, TEST_CR4_RESTRICTED | 0x01U);

    reset_fakes();
    fake_user_action = USER_SYSENTER;
    assert(process_run_native(sample_image, 1, 0, &result));
    assert(result.reason == PROCESS_STOP_FAULTED);
    assert(result.fault_vector == PROCESS_FAULT_SYSENTER);
    assert_clean_return(0x13572468U, 0x80010001U, TEST_CR4_RESTRICTED | 0x01U);
}

static void test_tick_budget_and_unexpected_return(void) {
    reset_fakes();
    process_result_t result;
    fake_user_action = USER_TIMEOUT;
    assert(process_run_native(sample_image, 1, 0, &result));
    assert(result.reason == PROCESS_STOP_TIMED_OUT);
    assert(result.elapsed_ticks == PROCESS_EXECUTION_MAX_TICKS);
    assert_clean_return(0x13572468U, 0x80010001U, TEST_CR4_RESTRICTED | 0x01U);

    reset_fakes();
    fake_user_action = USER_CANCEL;
    assert(process_run_native(sample_image, 1, 0, &result));
    assert(result.reason == PROCESS_STOP_CANCELLED);
    assert(result.elapsed_ticks == 0);
    process_result_t last;
    process_get_last_result(&last);
    assert(last.reason == PROCESS_STOP_CANCELLED);
    assert(!process_request_terminate());
    assert_clean_return(0x13572468U, 0x80010001U, TEST_CR4_RESTRICTED | 0x01U);

    reset_fakes();
    fake_user_action = USER_RETURNED;
    assert(process_run_native(sample_image, 1, 0, &result));
    assert(result.reason == PROCESS_STOP_FAULTED);
    assert(result.fault_vector == UINT32_MAX);
    assert_clean_return(0x13572468U, 0x80010001U, TEST_CR4_RESTRICTED | 0x01U);
}

static void test_setup_rejections(void) {
    reset_fakes();
    process_result_t result;
    assert(!process_run_native(NULL, 1, 0, &result));
    expect_start_error(&result, PROCESS_START_ERROR_INVALID_ARGUMENT);
    assert(fake_cli_calls == 0);

    assert(!process_run_native(sample_image, 0, 0, &result));
    expect_start_error(&result, PROCESS_START_ERROR_INVALID_ARGUMENT);
    assert(!process_run_native(sample_image, 1, 1, &result));
    expect_start_error(&result, PROCESS_START_ERROR_INVALID_ARGUMENT);
    assert(!process_run_native(sample_image, PROCESS_NATIVE_IMAGE_MAX + 1U, 0, &result));
    expect_start_error(&result, PROCESS_START_ERROR_INVALID_ARGUMENT);

    fake_paging_ready = false;
    assert(!process_run_native(sample_image, 1, 0, &result));
    expect_start_error(&result, PROCESS_START_ERROR_PAGING_UNAVAILABLE);
    fake_paging_ready = true;

    fake_cpu_ready = false;
    assert(!process_run_native(sample_image, 1, 0, &result));
    expect_start_error(&result, PROCESS_START_ERROR_ARCH_UNAVAILABLE);
    fake_cpu_ready = true;

    fake_idt_ready = false;
    assert(!process_run_native(sample_image, 1, 0, &result));
    expect_start_error(&result, PROCESS_START_ERROR_ARCH_UNAVAILABLE);
    fake_idt_ready = true;

    fake_kernel_stack_top = 0;
    assert(!process_run_native(sample_image, 1, 0, &result));
    expect_start_error(&result, PROCESS_START_ERROR_ARCH_UNAVAILABLE);
    fake_kernel_stack_top = 0x13572468U;

    fake_pit_ready = false;
    assert(!process_run_native(sample_image, 1, 0, &result));
    expect_start_error(&result, PROCESS_START_ERROR_TIMER_UNAVAILABLE);
    fake_pit_ready = true;

    fake_eflags &= ~TEST_EFLAGS_IF;
    assert(!process_run_native(sample_image, 1, 0, &result));
    expect_start_error(&result, PROCESS_START_ERROR_INTERRUPTS_DISABLED);
    assert(fake_cli_calls == 0);
}

static void test_setup_failure_cleanup(void) {
    process_result_t result;

    reset_fakes();
    fake_create_space_failure = true;
    assert(!process_run_native(sample_image, 1, 0, &result));
    expect_start_error(&result, PROCESS_START_ERROR_NO_MEMORY);
    assert(fake_space_destroy_calls == 0);
    assert(fake_stack_free_calls == 0);
    assert(fake_eflags & TEST_EFLAGS_IF);

    reset_fakes();
    fake_stack_alloc_failure = true;
    assert(!process_run_native(sample_image, 1, 0, &result));
    expect_start_error(&result, PROCESS_START_ERROR_NO_MEMORY);
    assert(fake_space_destroy_calls == 1);
    assert(fake_stack_free_calls == 0);
    assert(fake_current_space == kernel_space());
    assert(fake_eflags & TEST_EFLAGS_IF);

    reset_fakes();
    fake_fail_map_call = 1;
    assert(!process_run_native(sample_image, sizeof(sample_image), 0, &result));
    expect_start_error(&result, PROCESS_START_ERROR_NO_MEMORY);
    assert(fake_space_destroy_calls == 1);
    assert(fake_stack_free_calls == 1);
    assert(fake_current_space == kernel_space());
    assert(fake_eflags & TEST_EFLAGS_IF);

    reset_fakes();
    fake_fail_map_call = 3; /* Fail while mapping the user stack after two image pages. */
    assert(!process_run_native(sample_image, sizeof(sample_image), 0, &result));
    expect_start_error(&result, PROCESS_START_ERROR_NO_MEMORY);
    assert(fake_space_destroy_calls == 1);
    assert(fake_stack_free_calls == 1);
    assert(fake_current_space == kernel_space());
    assert(fake_eflags & TEST_EFLAGS_IF);

    reset_fakes();
    fake_switch_user_failure = true;
    assert(!process_run_native(sample_image, 1, 0, &result));
    expect_start_error(&result, PROCESS_START_ERROR_ADDRESS_SPACE);
    assert(fake_space_destroy_calls == 1);
    assert(fake_stack_free_calls == 1);
    assert(fake_current_space == kernel_space());
    assert(fake_kernel_stack_top == 0x13572468U);
    assert(fake_cr0 == 0x80010001U);
    assert(fake_cr4 == (TEST_CR4_RESTRICTED | 0x01U));
    assert(fake_eflags & TEST_EFLAGS_IF);
}

static void test_without_fast_syscall_instructions(void) {
    reset_fakes();
    process_result_t result;
    fake_cpu.features_edx = 0;
    fake_cpu.features_ext_edx = 0;
    fake_expect_fast_syscalls = false;
    fake_user_action = USER_EXIT;

    assert(process_run_native(sample_image, 1, 0, &result));
    assert(result.reason == PROCESS_STOP_EXITED);
    assert(result.exit_code == 42);
    assert_clean_return(0x13572468U, 0x80010001U, TEST_CR4_RESTRICTED | 0x01U);
}

int main(void) {
    test_successful_exit_and_mapping();
    test_unknown_syscall_returns_enosys();
    test_user_fault_capture();
    test_other_fault_and_sysenter_violation();
    test_tick_budget_and_unexpected_return();
    test_setup_rejections();
    test_setup_failure_cleanup();
    test_without_fast_syscall_instructions();
    puts("process control-flow tests passed (architecture mocked)");
    return 0;
}
