/*
 * Hosted control-flow tests for process_run_native, PE32, and CXE launch integration.
 * These exercise setup/cleanup, import resolution and trap policy with mocked
 * architecture/paging hooks; they do NOT execute CPL3 instructions or validate
 * real page tables, IDT gates, TSS stack switches, SYSENTER, or privileged-register behavior.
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
#include "pe.h"
#include "process.h"
#include "cxe_format.h"
#include "mbedtls/sha256.h"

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
#define TEST_USER_STACK_PAGES 4U
#define TEST_USER_STACK_BASE  (PAGING_USER_LIMIT - TEST_USER_STACK_PAGES * PAGING_PAGE_SIZE)
#define TEST_PE_FILE_SIZE    0x400U
#define TEST_PE_IMPORT_FILE_SIZE 0x600U
#define TEST_PE_OFFSET       0x80U
#define TEST_PE_OPTIONAL     0x98U
#define TEST_PE_SECTION      0x178U
#define TEST_PE_RAW          0x200U
#define TEST_PE_IDATA_SECTION (TEST_PE_SECTION + 40U)
#define TEST_PE_IDATA_RAW    0x400U
#define TEST_PE_CONSOLE_MESSAGE_RVA 0x20A0U
#define TEST_PE_CONSOLE_WRITTEN_RVA 0x20B0U

typedef enum user_action {
    USER_EXIT,
    USER_UNKNOWN_SYSCALL_THEN_EXIT,
    USER_PAGE_FAULT,
    USER_INVALID_OPCODE,
    USER_SYSENTER,
    USER_TIMEOUT,
    USER_CANCEL,
    USER_RETURNED,
    USER_PE32_CONSOLE_WRITE,
    USER_NATIVE_CONSOLE_WRITE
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
static uint32_t         fake_heap_alloc_calls;
static uint32_t         fake_heap_free_calls;
static map_record_t     fake_maps[TEST_MAX_MAPS];
static uint8_t          fake_copied_image[PROCESS_NATIVE_IMAGE_MAX];
static uint8_t          fake_copied_stack[TEST_USER_STACK_PAGES * PAGING_PAGE_SIZE];
static uint8_t          sample_pe32[TEST_PE_FILE_SIZE];
static uint8_t          sample_pe32_exitprocess[TEST_PE_IMPORT_FILE_SIZE];
static uint8_t          sample_pe32_console[TEST_PE_IMPORT_FILE_SIZE];
static uint8_t          fake_console_output[1024];
static uint32_t         fake_console_output_length;
static uint32_t         fake_console_output_handle;
static uint32_t         fake_console_output_calls;
static fake_msr_t       fake_msrs[4];
static uint32_t         fake_msr_count;
static user_action_t    fake_user_action;
static uint32_t         fake_expected_entry;
static bool             fake_expect_fast_syscalls;
static uint32_t         fake_seen_entry;
static uint32_t         fake_seen_user_stack;
static uint8_t          fake_kernel_stack[TEST_KERNEL_STACK] __attribute__((aligned(4096)));
static uint8_t          sample_image[5001];
static uint8_t          sample_cxe[CXE_HEADER_BYTES + 512U + sizeof(sample_image)];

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

static void put_pe16(uint8_t* bytes, uint32_t offset, uint16_t value) {
    bytes[offset] = (uint8_t)value;
    bytes[offset + 1U] = (uint8_t)(value >> 8);
}

static void put_pe32(uint8_t* bytes, uint32_t offset, uint32_t value) {
    bytes[offset] = (uint8_t)value;
    bytes[offset + 1U] = (uint8_t)(value >> 8);
    bytes[offset + 2U] = (uint8_t)(value >> 16);
    bytes[offset + 3U] = (uint8_t)(value >> 24);
}

static bool test_cxe_sha256(const uint8_t* bytes, size_t length,
                            uint8_t digest[32]) {
    mbedtls_sha256_context context;
    mbedtls_sha256_init(&context);
    int rc = mbedtls_sha256_starts_ret(&context, 0);
    if (rc == 0) rc = mbedtls_sha256_update_ret(&context, bytes, length);
    if (rc == 0) rc = mbedtls_sha256_finish_ret(&context, digest);
    mbedtls_sha256_free(&context);
    return rc == 0;
}

static size_t make_native_cxe(const uint8_t* payload, uint32_t payload_size) {
    static const char digits[] = "0123456789abcdef";
    char payload_hash_hex[65];
    char manifest[512];
    uint8_t payload_hash[32];
    uint8_t manifest_hash[32];
    if (!payload || payload_size == 0 || payload_size > sizeof(sample_image) ||
        !test_cxe_sha256(payload, payload_size, payload_hash)) return 0;

    for (uint32_t i = 0; i < 32U; ++i) {
        payload_hash_hex[i * 2U] = digits[payload_hash[i] >> 4];
        payload_hash_hex[i * 2U + 1U] = digits[payload_hash[i] & 0x0FU];
    }
    payload_hash_hex[64] = '\0';

    int manifest_length = snprintf(manifest, sizeof(manifest),
        "{\"format\":\"cxe\",\"version\":2,"
        "\"application\":{\"name\":\"process test\","
        "\"source_file\":\"process.bin\",\"source_extension\":\".bin\","
        "\"source_platform\":\"native-i386\",\"payload_size\":%u,"
        "\"payload_sha256\":\"%s\"},"
        "\"execution\":{\"target\":\"native-i386\","
        "\"runtime\":\"c_os-cpl3\",\"architecture\":\"i386\","
        "\"state\":\"sandboxed\"}}",
        payload_size, payload_hash_hex);
    if (manifest_length <= 0 || (size_t)manifest_length >= sizeof(manifest) ||
        !test_cxe_sha256((const uint8_t*)manifest, (size_t)manifest_length,
                         manifest_hash)) return 0;

    size_t total_size = CXE_HEADER_BYTES + (size_t)manifest_length + payload_size;
    if (total_size > sizeof(sample_cxe)) return 0;
    memset(sample_cxe, 0, total_size);
    cxe_disk_header_t* header = (cxe_disk_header_t*)sample_cxe;
    header->magic[0] = CXE_MAGIC_0;
    header->magic[1] = CXE_MAGIC_1;
    header->magic[2] = CXE_MAGIC_2;
    header->magic[3] = CXE_MAGIC_3;
    header->version = CXE_FORMAT_VERSION_V2;
    header->flags = CXE_FLAGS_V2;
    header->manifest_size = (uint32_t)manifest_length;
    header->payload_size = payload_size;
    memcpy(header->manifest_sha256, manifest_hash, sizeof(manifest_hash));
    memcpy(header->payload_sha256, payload_hash, sizeof(payload_hash));
    uint8_t* manifest_bytes = sample_cxe + CXE_HEADER_BYTES;
    memcpy(manifest_bytes, manifest, (size_t)manifest_length);
    memcpy(manifest_bytes + manifest_length, payload, payload_size);
    return total_size;
}

static void make_pe32_return_fixture(void) {
    memset(sample_pe32, 0, sizeof(sample_pe32));
    sample_pe32[0] = 'M';
    sample_pe32[1] = 'Z';
    put_pe32(sample_pe32, 0x3CU, TEST_PE_OFFSET);
    sample_pe32[TEST_PE_OFFSET] = 'P';
    sample_pe32[TEST_PE_OFFSET + 1U] = 'E';
    put_pe16(sample_pe32, TEST_PE_OFFSET + 4U, PE_MACHINE_I386);
    put_pe16(sample_pe32, TEST_PE_OFFSET + 6U, 1U);
    put_pe16(sample_pe32, TEST_PE_OFFSET + 20U, 0xE0U);
    put_pe16(sample_pe32, TEST_PE_OFFSET + 22U, 0x0102U);

    put_pe16(sample_pe32, TEST_PE_OPTIONAL, 0x010BU);
    put_pe32(sample_pe32, TEST_PE_OPTIONAL + 16U, 0x1000U);
    put_pe32(sample_pe32, TEST_PE_OPTIONAL + 28U, PAGING_USER_BASE);
    put_pe32(sample_pe32, TEST_PE_OPTIONAL + 32U, 0x1000U);
    put_pe32(sample_pe32, TEST_PE_OPTIONAL + 36U, 0x200U);
    put_pe32(sample_pe32, TEST_PE_OPTIONAL + 56U, 0x2000U);
    put_pe32(sample_pe32, TEST_PE_OPTIONAL + 60U, 0x200U);
    put_pe16(sample_pe32, TEST_PE_OPTIONAL + 68U, PE_SUBSYSTEM_WINDOWS_CUI);
    put_pe32(sample_pe32, TEST_PE_OPTIONAL + 92U, 16U);

    memcpy(sample_pe32 + TEST_PE_SECTION, ".text", 5U);
    put_pe32(sample_pe32, TEST_PE_SECTION + 8U, 0x200U);
    put_pe32(sample_pe32, TEST_PE_SECTION + 12U, 0x1000U);
    put_pe32(sample_pe32, TEST_PE_SECTION + 16U, 0x200U);
    put_pe32(sample_pe32, TEST_PE_SECTION + 20U, TEST_PE_RAW);
    put_pe32(sample_pe32, TEST_PE_SECTION + 36U, 0x60000020U);
    sample_pe32[TEST_PE_RAW] = 0xB8U; /* mov eax, 7; ret */
    sample_pe32[TEST_PE_RAW + 1U] = 7U;
    sample_pe32[TEST_PE_RAW + 5U] = 0xC3U;
}

static void make_pe32_exitprocess_fixture(void) {
    memset(sample_pe32_exitprocess, 0, sizeof(sample_pe32_exitprocess));
    sample_pe32_exitprocess[0] = 'M';
    sample_pe32_exitprocess[1] = 'Z';
    put_pe32(sample_pe32_exitprocess, 0x3CU, TEST_PE_OFFSET);
    sample_pe32_exitprocess[TEST_PE_OFFSET] = 'P';
    sample_pe32_exitprocess[TEST_PE_OFFSET + 1U] = 'E';
    put_pe16(sample_pe32_exitprocess, TEST_PE_OFFSET + 4U, PE_MACHINE_I386);
    put_pe16(sample_pe32_exitprocess, TEST_PE_OFFSET + 6U, 2U);
    put_pe16(sample_pe32_exitprocess, TEST_PE_OFFSET + 20U, 0xE0U);
    put_pe16(sample_pe32_exitprocess, TEST_PE_OFFSET + 22U, 0x0102U);

    put_pe16(sample_pe32_exitprocess, TEST_PE_OPTIONAL, 0x010BU);
    put_pe32(sample_pe32_exitprocess, TEST_PE_OPTIONAL + 16U, 0x1000U);
    put_pe32(sample_pe32_exitprocess, TEST_PE_OPTIONAL + 28U, PAGING_USER_BASE);
    put_pe32(sample_pe32_exitprocess, TEST_PE_OPTIONAL + 32U, 0x1000U);
    put_pe32(sample_pe32_exitprocess, TEST_PE_OPTIONAL + 36U, 0x200U);
    put_pe32(sample_pe32_exitprocess, TEST_PE_OPTIONAL + 56U, 0x3000U);
    put_pe32(sample_pe32_exitprocess, TEST_PE_OPTIONAL + 60U, 0x200U);
    put_pe16(sample_pe32_exitprocess, TEST_PE_OPTIONAL + 68U, PE_SUBSYSTEM_WINDOWS_CUI);
    put_pe32(sample_pe32_exitprocess, TEST_PE_OPTIONAL + 92U, 16U);
    put_pe32(sample_pe32_exitprocess, TEST_PE_OPTIONAL + 96U + 8U, 0x2000U);
    put_pe32(sample_pe32_exitprocess, TEST_PE_OPTIONAL + 96U + 12U, 40U);
    put_pe32(sample_pe32_exitprocess, TEST_PE_OPTIONAL + 96U + 12U * 8U, 0x2048U);
    put_pe32(sample_pe32_exitprocess, TEST_PE_OPTIONAL + 96U + 12U * 8U + 4U, 8U);

    memcpy(sample_pe32_exitprocess + TEST_PE_SECTION, ".text", 5U);
    put_pe32(sample_pe32_exitprocess, TEST_PE_SECTION + 8U, 0x200U);
    put_pe32(sample_pe32_exitprocess, TEST_PE_SECTION + 12U, 0x1000U);
    put_pe32(sample_pe32_exitprocess, TEST_PE_SECTION + 16U, 0x200U);
    put_pe32(sample_pe32_exitprocess, TEST_PE_SECTION + 20U, TEST_PE_RAW);
    put_pe32(sample_pe32_exitprocess, TEST_PE_SECTION + 36U, 0x60000020U);
    sample_pe32_exitprocess[TEST_PE_RAW] = 0x68U; /* push 7; call [0x40002048]; ud2 */
    sample_pe32_exitprocess[TEST_PE_RAW + 1U] = 7U;
    sample_pe32_exitprocess[TEST_PE_RAW + 5U] = 0xFFU;
    sample_pe32_exitprocess[TEST_PE_RAW + 6U] = 0x15U;
    put_pe32(sample_pe32_exitprocess, TEST_PE_RAW + 7U, PAGING_USER_BASE + 0x2048U);
    sample_pe32_exitprocess[TEST_PE_RAW + 11U] = 0x0FU;
    sample_pe32_exitprocess[TEST_PE_RAW + 12U] = 0x0BU;

    memcpy(sample_pe32_exitprocess + TEST_PE_IDATA_SECTION, ".idata", 6U);
    put_pe32(sample_pe32_exitprocess, TEST_PE_IDATA_SECTION + 8U, 0x200U);
    put_pe32(sample_pe32_exitprocess, TEST_PE_IDATA_SECTION + 12U, 0x2000U);
    put_pe32(sample_pe32_exitprocess, TEST_PE_IDATA_SECTION + 16U, 0x200U);
    put_pe32(sample_pe32_exitprocess, TEST_PE_IDATA_SECTION + 20U, TEST_PE_IDATA_RAW);
    put_pe32(sample_pe32_exitprocess, TEST_PE_IDATA_SECTION + 36U, 0xC0000040U);

    put_pe32(sample_pe32_exitprocess, TEST_PE_IDATA_RAW, 0x2040U); /* OriginalFirstThunk */
    put_pe32(sample_pe32_exitprocess, TEST_PE_IDATA_RAW + 12U, 0x2030U); /* DLL name */
    put_pe32(sample_pe32_exitprocess, TEST_PE_IDATA_RAW + 16U, 0x2048U); /* FirstThunk */
    memcpy(sample_pe32_exitprocess + TEST_PE_IDATA_RAW + 0x30U, "KERNEL32.dll", 13U);
    put_pe32(sample_pe32_exitprocess, TEST_PE_IDATA_RAW + 0x40U, 0x2050U);
    put_pe32(sample_pe32_exitprocess, TEST_PE_IDATA_RAW + 0x48U, 0x2050U);
    memcpy(sample_pe32_exitprocess + TEST_PE_IDATA_RAW + 0x52U,
           "ExitProcess", sizeof("ExitProcess"));
}

static void make_pe32_console_fixture(void) {
    memset(sample_pe32_console, 0, sizeof(sample_pe32_console));
    sample_pe32_console[0] = 'M';
    sample_pe32_console[1] = 'Z';
    put_pe32(sample_pe32_console, 0x3CU, TEST_PE_OFFSET);
    sample_pe32_console[TEST_PE_OFFSET] = 'P';
    sample_pe32_console[TEST_PE_OFFSET + 1U] = 'E';
    put_pe16(sample_pe32_console, TEST_PE_OFFSET + 4U, PE_MACHINE_I386);
    put_pe16(sample_pe32_console, TEST_PE_OFFSET + 6U, 2U);
    put_pe16(sample_pe32_console, TEST_PE_OFFSET + 20U, 0xE0U);
    put_pe16(sample_pe32_console, TEST_PE_OFFSET + 22U, 0x0102U);

    put_pe16(sample_pe32_console, TEST_PE_OPTIONAL, 0x010BU);
    put_pe32(sample_pe32_console, TEST_PE_OPTIONAL + 16U, 0x1000U);
    put_pe32(sample_pe32_console, TEST_PE_OPTIONAL + 28U, PAGING_USER_BASE);
    put_pe32(sample_pe32_console, TEST_PE_OPTIONAL + 32U, 0x1000U);
    put_pe32(sample_pe32_console, TEST_PE_OPTIONAL + 36U, 0x200U);
    put_pe32(sample_pe32_console, TEST_PE_OPTIONAL + 56U, 0x3000U);
    put_pe32(sample_pe32_console, TEST_PE_OPTIONAL + 60U, 0x200U);
    put_pe16(sample_pe32_console, TEST_PE_OPTIONAL + 68U, PE_SUBSYSTEM_WINDOWS_CUI);
    put_pe32(sample_pe32_console, TEST_PE_OPTIONAL + 92U, 16U);
    put_pe32(sample_pe32_console, TEST_PE_OPTIONAL + 96U + 8U, 0x2000U);
    put_pe32(sample_pe32_console, TEST_PE_OPTIONAL + 96U + 12U, 40U);
    put_pe32(sample_pe32_console, TEST_PE_OPTIONAL + 96U + 12U * 8U, 0x2060U);
    put_pe32(sample_pe32_console, TEST_PE_OPTIONAL + 96U + 12U * 8U + 4U, 16U);

    memcpy(sample_pe32_console + TEST_PE_SECTION, ".text", 5U);
    put_pe32(sample_pe32_console, TEST_PE_SECTION + 8U, 0x200U);
    put_pe32(sample_pe32_console, TEST_PE_SECTION + 12U, 0x1000U);
    put_pe32(sample_pe32_console, TEST_PE_SECTION + 16U, 0x200U);
    put_pe32(sample_pe32_console, TEST_PE_SECTION + 20U, TEST_PE_RAW);
    put_pe32(sample_pe32_console, TEST_PE_SECTION + 36U, 0x60000020U);
    uint32_t code = TEST_PE_RAW;
    sample_pe32_console[code] = 0x68U;
    put_pe32(sample_pe32_console, code + 1U, PROCESS_CONSOLE_STDOUT_REQUEST);
    sample_pe32_console[code + 5U] = 0xFFU;
    sample_pe32_console[code + 6U] = 0x15U;
    put_pe32(sample_pe32_console, code + 7U, PAGING_USER_BASE + 0x2060U);
    sample_pe32_console[code + 11U] = 0x6AU;
    sample_pe32_console[code + 12U] = 0U;
    sample_pe32_console[code + 13U] = 0x68U;
    put_pe32(sample_pe32_console, code + 14U,
             PAGING_USER_BASE + TEST_PE_CONSOLE_WRITTEN_RVA);
    sample_pe32_console[code + 18U] = 0x6AU;
    sample_pe32_console[code + 19U] = 12U;
    sample_pe32_console[code + 20U] = 0x68U;
    put_pe32(sample_pe32_console, code + 21U,
             PAGING_USER_BASE + TEST_PE_CONSOLE_MESSAGE_RVA);
    sample_pe32_console[code + 25U] = 0x50U;
    sample_pe32_console[code + 26U] = 0xFFU;
    sample_pe32_console[code + 27U] = 0x15U;
    put_pe32(sample_pe32_console, code + 28U, PAGING_USER_BASE + 0x2064U);
    sample_pe32_console[code + 32U] = 0x6AU;
    sample_pe32_console[code + 33U] = 7U;
    sample_pe32_console[code + 34U] = 0xFFU;
    sample_pe32_console[code + 35U] = 0x15U;
    put_pe32(sample_pe32_console, code + 36U, PAGING_USER_BASE + 0x2068U);
    sample_pe32_console[code + 40U] = 0x0FU;
    sample_pe32_console[code + 41U] = 0x0BU;

    memcpy(sample_pe32_console + TEST_PE_IDATA_SECTION, ".idata", 6U);
    put_pe32(sample_pe32_console, TEST_PE_IDATA_SECTION + 8U, 0x200U);
    put_pe32(sample_pe32_console, TEST_PE_IDATA_SECTION + 12U, 0x2000U);
    put_pe32(sample_pe32_console, TEST_PE_IDATA_SECTION + 16U, 0x200U);
    put_pe32(sample_pe32_console, TEST_PE_IDATA_SECTION + 20U, TEST_PE_IDATA_RAW);
    put_pe32(sample_pe32_console, TEST_PE_IDATA_SECTION + 36U, 0xC0000040U);

    put_pe32(sample_pe32_console, TEST_PE_IDATA_RAW, 0x2040U);
    put_pe32(sample_pe32_console, TEST_PE_IDATA_RAW + 12U, 0x2030U);
    put_pe32(sample_pe32_console, TEST_PE_IDATA_RAW + 16U, 0x2060U);
    memcpy(sample_pe32_console + TEST_PE_IDATA_RAW + 0x30U,
           "KERNEL32.dll", sizeof("KERNEL32.dll"));
    put_pe32(sample_pe32_console, TEST_PE_IDATA_RAW + 0x40U, 0x2070U);
    put_pe32(sample_pe32_console, TEST_PE_IDATA_RAW + 0x44U, 0x2080U);
    put_pe32(sample_pe32_console, TEST_PE_IDATA_RAW + 0x48U, 0x2090U);
    put_pe32(sample_pe32_console, TEST_PE_IDATA_RAW + 0x60U, 0x2070U);
    put_pe32(sample_pe32_console, TEST_PE_IDATA_RAW + 0x64U, 0x2080U);
    put_pe32(sample_pe32_console, TEST_PE_IDATA_RAW + 0x68U, 0x2090U);
    memcpy(sample_pe32_console + TEST_PE_IDATA_RAW + 0x72U,
           "GetStdHandle", sizeof("GetStdHandle"));
    memcpy(sample_pe32_console + TEST_PE_IDATA_RAW + 0x82U,
           "WriteFile", sizeof("WriteFile"));
    memcpy(sample_pe32_console + TEST_PE_IDATA_RAW + 0x92U,
           "ExitProcess", sizeof("ExitProcess"));
    memcpy(sample_pe32_console + TEST_PE_IDATA_RAW + 0xA0U,
           "Hello PE32!\n", sizeof("Hello PE32!\n"));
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
    fake_heap_alloc_calls = 0;
    fake_heap_free_calls = 0;
    memset(fake_maps, 0, sizeof(fake_maps));
    memset(fake_copied_image, 0, sizeof(fake_copied_image));
    memset(fake_copied_stack, 0, sizeof(fake_copied_stack));
    memset(fake_console_output, 0, sizeof(fake_console_output));
    fake_console_output_length = 0;
    fake_console_output_handle = 0;
    fake_console_output_calls = 0;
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
        if (address >= TEST_USER_STACK_BASE && address < PAGING_USER_LIMIT) {
            uint32_t offset = address - TEST_USER_STACK_BASE;
            assert(offset <= sizeof(fake_copied_stack));
            assert(initial_size <= sizeof(fake_copied_stack) - offset);
            memcpy(fake_copied_stack + offset, initial_data, initial_size);
        } else {
            assert(address >= PAGING_USER_BASE);
            uint32_t offset = address - PAGING_USER_BASE;
            assert(offset <= PROCESS_NATIVE_IMAGE_MAX);
            assert(initial_size <= PROCESS_NATIVE_IMAGE_MAX - offset);
            memcpy(fake_copied_image + offset, initial_data, initial_size);
        }
    } else {
        assert(initial_data == NULL);
    }
    return true;
}

bool paging_space_query_user_page(const paging_space_t* space, uint32_t address,
                                  bool* writable) {
    if (writable) *writable = false;
    if (space != user_space() || fake_current_space != user_space()) return false;
    uint32_t page_address = address & ~(PAGING_PAGE_SIZE - 1U);
    for (uint32_t i = 0; i < fake_map_calls; ++i) {
        if (fake_maps[i].address == page_address) {
            if (writable) *writable = (fake_maps[i].flags & PAGING_USER_PAGE_WRITE) != 0;
            return true;
        }
    }
    return false;
}

static bool fake_copy_user_memory(uint32_t address, void* buffer, uint32_t length,
                                  bool to_user) {
    uint64_t end = (uint64_t)address + length;
    uint8_t* backing = NULL;
    uint32_t offset = 0;
    if (!buffer || end > UINT32_MAX + 1ULL || end < address) return false;
    if (address >= PAGING_USER_BASE &&
        end <= (uint64_t)PAGING_USER_BASE + sizeof(fake_copied_image)) {
        backing = fake_copied_image;
        offset = address - PAGING_USER_BASE;
    } else if (address >= TEST_USER_STACK_BASE && end <= PAGING_USER_LIMIT) {
        backing = fake_copied_stack;
        offset = address - TEST_USER_STACK_BASE;
        if (end > (uint64_t)TEST_USER_STACK_BASE + sizeof(fake_copied_stack)) return false;
    } else {
        return false;
    }
    if (to_user) memcpy(backing + offset, buffer, length);
    else memcpy(buffer, backing + offset, length);
    return true;
}

bool process_test_read_user(uint32_t address, void* destination, uint32_t length) {
    return fake_copy_user_memory(address, destination, length, false);
}

bool process_test_write_user(uint32_t address, const void* source, uint32_t length) {
    return fake_copy_user_memory(address, (void*)source, length, true);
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

void* kmalloc(size_t size) {
    fake_heap_alloc_calls++;
    return malloc(size);
}

void kfree(void* ptr) {
    assert(ptr != NULL);
    fake_heap_free_calls++;
    free(ptr);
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
            regs.eax = PROCESS_SYSCALL_GET_STD_HANDLE;
            regs.ebx = PROCESS_CONSOLE_STDOUT_REQUEST;
            user_trap(&regs);
            assert(regs.eax == (uint32_t)(0U - PROCESS_SYSCALL_ENOSYS));
            regs.eax = PROCESS_SYSCALL_WRITE_FILE;
            user_trap(&regs);
            assert(regs.eax == (uint32_t)(0U - PROCESS_SYSCALL_ENOSYS));
            regs.eax = PROCESS_SYSCALL_WRITE;
            regs.ebx = PROCESS_CONSOLE_STDOUT_HANDLE;
            regs.ecx = PAGING_USER_BASE;
            regs.edx = 1U;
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
        case USER_PE32_CONSOLE_WRITE: {
            registers_t regs = {0};
            regs.cs = GDT_USER_CODE_SELECTOR;
            regs.int_no = 128U;
            regs.eax = PROCESS_SYSCALL_GET_STD_HANDLE;
            regs.ebx = (uint32_t)-10;
            user_trap(&regs);
            assert(regs.eax == 0U);
            regs.eax = PROCESS_SYSCALL_GET_STD_HANDLE;
            regs.ebx = PROCESS_CONSOLE_STDOUT_REQUEST;
            user_trap(&regs);
            assert(regs.eax == PROCESS_CONSOLE_STDOUT_HANDLE);

            regs.eax = PROCESS_SYSCALL_WRITE_FILE;
            regs.ebx = PROCESS_CONSOLE_STDOUT_HANDLE;
            regs.ecx = PAGING_USER_LIMIT;
            regs.edx = 12U;
            regs.esi = PAGING_USER_BASE + TEST_PE_CONSOLE_WRITTEN_RVA;
            regs.edi = 0;
            user_trap(&regs);
            assert(regs.eax == 0U && fake_console_output_calls == 0U);
            uint32_t bytes_written = UINT32_MAX;
            memcpy(&bytes_written, fake_copied_image + TEST_PE_CONSOLE_WRITTEN_RVA,
                   sizeof(bytes_written));
            assert(bytes_written == 0U);

            /* The first page is mapped, but the next page is an unmapped hole. */
            regs.eax = PROCESS_SYSCALL_WRITE_FILE;
            regs.ecx = PAGING_USER_BASE + 0x2FFCU;
            regs.edx = 8U;
            user_trap(&regs);
            assert(regs.eax == 0U && fake_console_output_calls == 0U);
            regs.eax = PROCESS_SYSCALL_WRITE_FILE;
            regs.ecx = PAGING_USER_BASE + TEST_PE_CONSOLE_MESSAGE_RVA;
            regs.edx = PROCESS_CONSOLE_WRITE_MAX_BYTES + 1U;
            user_trap(&regs);
            assert(regs.eax == 0U && fake_console_output_calls == 0U);

            uint32_t data_page_index = TEST_MAX_MAPS;
            for (uint32_t i = 0; i < fake_map_calls; ++i) {
                if (fake_maps[i].address == PAGING_USER_BASE + 0x2000U) {
                    data_page_index = i;
                    break;
                }
            }
            assert(data_page_index < fake_map_calls);
            uint32_t saved_data_page_flags = fake_maps[data_page_index].flags;
            fake_maps[data_page_index].flags &= ~PAGING_USER_PAGE_WRITE;
            bytes_written = 0xAABBCCDDU;
            memcpy(fake_copied_image + TEST_PE_CONSOLE_WRITTEN_RVA, &bytes_written,
                   sizeof(bytes_written));
            regs.eax = PROCESS_SYSCALL_WRITE_FILE;
            user_trap(&regs);
            assert(regs.eax == 0U && fake_console_output_calls == 0U);
            memcpy(&bytes_written, fake_copied_image + TEST_PE_CONSOLE_WRITTEN_RVA,
                   sizeof(bytes_written));
            assert(bytes_written == 0xAABBCCDDU);
            fake_maps[data_page_index].flags = saved_data_page_flags;

            regs.eax = PROCESS_SYSCALL_WRITE_FILE;
            regs.ebx = 0xDEADU;
            regs.edx = 12U;
            user_trap(&regs);
            assert(regs.eax == 0U && fake_console_output_calls == 0U);
            regs.eax = PROCESS_SYSCALL_WRITE_FILE;
            regs.ebx = PROCESS_CONSOLE_STDOUT_HANDLE;
            regs.edi = PAGING_USER_BASE + TEST_PE_CONSOLE_WRITTEN_RVA;
            user_trap(&regs);
            assert(regs.eax == 0U && fake_console_output_calls == 0U);
            regs.edi = 0;

            regs.eax = PROCESS_SYSCALL_WRITE_FILE;
            regs.edx = 12U;
            user_trap(&regs);
            assert(regs.eax == 1U);
            bytes_written = 0;
            memcpy(&bytes_written, fake_copied_image + TEST_PE_CONSOLE_WRITTEN_RVA,
                   sizeof(bytes_written));
            assert(bytes_written == 12U);

            regs.eax = PROCESS_SYSCALL_GET_STD_HANDLE;
            regs.ebx = PROCESS_CONSOLE_STDERR_REQUEST;
            user_trap(&regs);
            assert(regs.eax == PROCESS_CONSOLE_STDERR_HANDLE);
            regs.eax = PROCESS_SYSCALL_WRITE_FILE;
            regs.ebx = PROCESS_CONSOLE_STDERR_HANDLE;
            regs.edx = 12U;
            user_trap(&regs);
            assert(regs.eax == 1U);
            assert(fake_console_output_calls == 2U);
            assert(fake_console_output_handle == PROCESS_CONSOLE_STDERR_HANDLE);

            for (uint32_t i = 0; i < 600U; ++i)
                fake_copied_image[0x2100U + i] = (uint8_t)(i * 17U + 3U);
            regs.eax = PROCESS_SYSCALL_WRITE_FILE;
            regs.ebx = PROCESS_CONSOLE_STDOUT_HANDLE;
            regs.ecx = PAGING_USER_BASE + 0x2100U;
            regs.edx = 600U;
            regs.edi = 0;
            user_trap(&regs);
            assert(regs.eax == 1U);
            assert(fake_console_output_calls == 5U); /* 256 + 256 + 88 byte chunks. */
            assert(fake_console_output_handle == PROCESS_CONSOLE_STDOUT_HANDLE);
            bytes_written = 0;
            memcpy(&bytes_written, fake_copied_image + TEST_PE_CONSOLE_WRITTEN_RVA,
                   sizeof(bytes_written));
            assert(bytes_written == 600U);

            regs.eax = PROCESS_SYSCALL_EXIT;
            regs.ebx = 7U;
            user_trap(&regs);
            break;
        }
        case USER_NATIVE_CONSOLE_WRITE: {
            static const uint8_t message[] = "Native i386 output\n";
            registers_t regs = {0};
            regs.cs = GDT_USER_CODE_SELECTOR;
            regs.int_no = 128U;
            memcpy(fake_copied_image + 0x100U, message, sizeof(message) - 1U);

            regs.eax = PROCESS_SYSCALL_WRITE;
            regs.ebx = PROCESS_CONSOLE_STDOUT_HANDLE;
            regs.ecx = PAGING_USER_BASE + 0x100U;
            regs.edx = sizeof(message) - 1U;
            user_trap(&regs);
            assert(regs.eax == sizeof(message) - 1U);
            assert(fake_console_output_length == sizeof(message) - 1U);
            assert(fake_console_output_handle == PROCESS_CONSOLE_STDOUT_HANDLE);
            assert(memcmp(fake_console_output, message, sizeof(message) - 1U) == 0);

            for (uint32_t i = 0; i < 600U; ++i)
                fake_copied_image[0x1100U + i] = (uint8_t)(i * 13U + 5U);
            regs.eax = PROCESS_SYSCALL_WRITE;
            regs.ebx = PROCESS_CONSOLE_STDERR_HANDLE;
            regs.ecx = PAGING_USER_BASE + 0x1100U;
            regs.edx = 600U;
            user_trap(&regs);
            assert(regs.eax == 600U);
            assert(fake_console_output_calls == 4U); /* 19 bytes, then 256 + 256 + 88. */
            assert(fake_console_output_length == sizeof(message) - 1U + 600U);
            assert(fake_console_output_handle == PROCESS_CONSOLE_STDERR_HANDLE);
            for (uint32_t i = 0; i < 600U; ++i)
                assert(fake_console_output[sizeof(message) - 1U + i] ==
                       (uint8_t)(i * 13U + 5U));

            regs.eax = PROCESS_SYSCALL_WRITE;
            regs.ebx = 99U;
            regs.ecx = PAGING_USER_BASE;
            regs.edx = 1U;
            user_trap(&regs);
            assert(regs.eax == (uint32_t)(0U - PROCESS_ERR_EBADF));
            assert(fake_console_output_calls == 4U);

            regs.eax = PROCESS_SYSCALL_WRITE;
            regs.ebx = PROCESS_CONSOLE_STDOUT_HANDLE;
            regs.ecx = PAGING_USER_LIMIT;
            user_trap(&regs);
            assert(regs.eax == (uint32_t)(0U - PROCESS_ERR_EFAULT));
            regs.eax = PROCESS_SYSCALL_WRITE;
            regs.ecx = PAGING_USER_BASE + 0x1FFCU;
            regs.edx = 8U;
            user_trap(&regs);
            assert(regs.eax == (uint32_t)(0U - PROCESS_ERR_EFAULT));
            regs.eax = PROCESS_SYSCALL_WRITE;
            regs.ecx = PAGING_USER_BASE;
            regs.edx = PROCESS_CONSOLE_WRITE_MAX_BYTES + 1U;
            user_trap(&regs);
            assert(regs.eax == (uint32_t)(0U - PROCESS_ERR_EINVAL));
            regs.eax = PROCESS_SYSCALL_WRITE;
            regs.ecx = PAGING_USER_LIMIT;
            regs.edx = 0U;
            user_trap(&regs);
            assert(regs.eax == 0U);
            assert(fake_console_output_calls == 4U);

            regs.eax = PROCESS_SYSCALL_EXIT;
            regs.ebx = 13U;
            user_trap(&regs);
            break;
        }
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
    for (uint32_t i = 2; i < 5; ++i) {
        assert(fake_maps[i].address == TEST_USER_STACK_BASE +
               (i - 2U) * PAGING_PAGE_SIZE);
        assert(fake_maps[i].initial_size == 0);
        assert(fake_maps[i].flags == PAGING_USER_PAGE_WRITE);
    }
    assert(fake_maps[5].address == TEST_USER_STACK_BASE + 3U * PAGING_PAGE_SIZE);
    assert(fake_maps[5].initial_size == PAGING_PAGE_SIZE);
    assert(fake_maps[5].flags == PAGING_USER_PAGE_WRITE);
    static const uint8_t expected_return_stub[] = {
        0x89U, 0xC3U, 0xB8U, PROCESS_SYSCALL_EXIT, 0, 0, 0, 0xCDU, 0x80U, 0x0FU, 0x0BU
    };
    assert(memcmp(fake_copied_stack + 3U * PAGING_PAGE_SIZE,
                  expected_return_stub, sizeof(expected_return_stub)) == 0);
    static const uint8_t expected_exit_process_stub[] = {
        0x8BU, 0x5CU, 0x24U, 0x04U, 0xB8U, PROCESS_SYSCALL_EXIT,
        0, 0, 0, 0xCDU, 0x80U, 0x0FU, 0x0BU
    };
    assert(memcmp(fake_copied_stack + 3U * PAGING_PAGE_SIZE +
                  PROCESS_PE32_EXIT_PROCESS_STUB_OFFSET,
                  expected_exit_process_stub, sizeof(expected_exit_process_stub)) == 0);
    static const uint8_t expected_get_std_handle_stub[] = {
        0x53U, 0x8BU, 0x5CU, 0x24U, 0x08U, 0xB8U,
        PROCESS_SYSCALL_GET_STD_HANDLE, 0, 0, 0, 0xCDU, 0x80U,
        0x5BU, 0xC2U, 0x04U, 0x00U
    };
    assert(memcmp(fake_copied_stack + 3U * PAGING_PAGE_SIZE +
                  PROCESS_PE32_GET_STD_HANDLE_STUB_OFFSET,
                  expected_get_std_handle_stub, sizeof(expected_get_std_handle_stub)) == 0);
    static const uint8_t expected_write_file_stub[] = {
        0x53U, 0x56U, 0x57U,
        0x8BU, 0x5CU, 0x24U, 0x10U,
        0x8BU, 0x4CU, 0x24U, 0x14U,
        0x8BU, 0x54U, 0x24U, 0x18U,
        0x8BU, 0x74U, 0x24U, 0x1CU,
        0x8BU, 0x7CU, 0x24U, 0x20U,
        0xB8U, PROCESS_SYSCALL_WRITE_FILE, 0, 0, 0, 0xCDU, 0x80U,
        0x5FU, 0x5EU, 0x5BU, 0xC2U, 0x14U, 0x00U
    };
    assert(memcmp(fake_copied_stack + 3U * PAGING_PAGE_SIZE +
                  PROCESS_PE32_WRITE_FILE_STUB_OFFSET,
                  expected_write_file_stub, sizeof(expected_write_file_stub)) == 0);
    uint32_t return_address = 0;
    memcpy(&return_address, fake_copied_stack + 4U * PAGING_PAGE_SIZE - 16U,
           sizeof(return_address));
    assert(return_address == PAGING_USER_LIMIT - PAGING_PAGE_SIZE);
    assert(find_msr(TEST_SYSENTER_CS)->low == 0x55U);
    assert(find_msr(TEST_SYSENTER_ESP)->low == 0x11223344U);
    assert(find_msr(TEST_SYSENTER_EIP)->low == 0x55667788U);
    assert(find_msr(TEST_EFER)->low == 0x201U);
    assert_clean_return(original_stack, original_cr0, original_cr4);
}

static bool capture_console_output(uint32_t handle, const uint8_t* bytes,
                                   uint32_t length, void* context) {
    (void)context;
    if (!bytes || length > sizeof(fake_console_output) - fake_console_output_length ||
        (handle != PROCESS_CONSOLE_STDOUT_HANDLE &&
         handle != PROCESS_CONSOLE_STDERR_HANDLE)) {
        return false;
    }
    fake_console_output_handle = handle;
    fake_console_output_calls++;
    memcpy(fake_console_output + fake_console_output_length, bytes, length);
    fake_console_output_length += length;
    return true;
}

static void test_pe32_console_runner(void) {
    reset_fakes();
    make_pe32_return_fixture();
    process_result_t result;
    fake_expected_entry = 0x1000U;
    fake_user_action = USER_EXIT;

    assert(process_run_pe32_console(sample_pe32, sizeof(sample_pe32), &result));
    assert(result.reason == PROCESS_STOP_EXITED);
    assert(result.exit_code == 42U);
    assert(fake_seen_entry == PAGING_USER_BASE + 0x1000U);
    assert(fake_copied_image[0] == 'M' && fake_copied_image[1] == 'Z');
    assert(memcmp(fake_copied_image + 0x1000U,
                  sample_pe32 + TEST_PE_RAW, 6U) == 0);
    assert(fake_heap_alloc_calls == 1U && fake_heap_free_calls == 1U);
    assert_clean_return(0x13572468U, 0x80010001U, TEST_CR4_RESTRICTED | 0x01U);

    reset_fakes();
    make_pe32_exitprocess_fixture();
    fake_expected_entry = 0x1000U;
    fake_user_action = USER_EXIT;
    assert(process_run_pe32_console(sample_pe32_exitprocess,
                                    sizeof(sample_pe32_exitprocess), &result));
    assert(result.reason == PROCESS_STOP_EXITED);
    assert(fake_seen_entry == PAGING_USER_BASE + 0x1000U);
    uint32_t imported_exit_process = 0;
    memcpy(&imported_exit_process, fake_copied_image + 0x2048U,
           sizeof(imported_exit_process));
    assert(imported_exit_process == PAGING_USER_LIMIT - PAGING_PAGE_SIZE +
           PROCESS_PE32_EXIT_PROCESS_STUB_OFFSET);
    assert(fake_map_calls == 7U); /* Three PE image pages plus four stack pages. */
    assert(fake_heap_alloc_calls == 1U && fake_heap_free_calls == 1U);
    assert_clean_return(0x13572468U, 0x80010001U, TEST_CR4_RESTRICTED | 0x01U);

    reset_fakes();
    make_pe32_console_fixture();
    assert(!process_run_pe32_console(sample_pe32_console,
                                    sizeof(sample_pe32_console), &result));
    expect_start_error(&result, PROCESS_START_ERROR_UNSUPPORTED_IMAGE);
    assert(fake_map_calls == 0U);
    assert(fake_heap_alloc_calls == 1U && fake_heap_free_calls == 1U);

    reset_fakes();
    make_pe32_console_fixture();
    fake_expected_entry = 0x1000U;
    fake_user_action = USER_PE32_CONSOLE_WRITE;
    assert(process_run_pe32_console_with_output(sample_pe32_console,
        sizeof(sample_pe32_console), capture_console_output, NULL, &result));
    assert(result.reason == PROCESS_STOP_EXITED && result.exit_code == 7);
    assert(fake_seen_entry == PAGING_USER_BASE + 0x1000U);
    assert(fake_console_output_calls == 5U);
    assert(fake_console_output_handle == PROCESS_CONSOLE_STDOUT_HANDLE);
    assert(fake_console_output_length == 624U);
    assert(memcmp(fake_console_output, "Hello PE32!\nHello PE32!\n", 24U) == 0);
    for (uint32_t i = 0; i < 600U; ++i)
        assert(fake_console_output[24U + i] == (uint8_t)(i * 17U + 3U));
    uint32_t get_std_handle_iat = 0, write_file_iat = 0, exit_process_iat = 0;
    memcpy(&get_std_handle_iat, fake_copied_image + 0x2060U, sizeof(uint32_t));
    memcpy(&write_file_iat, fake_copied_image + 0x2064U, sizeof(uint32_t));
    memcpy(&exit_process_iat, fake_copied_image + 0x2068U, sizeof(uint32_t));
    uint32_t stub_base = PAGING_USER_LIMIT - PAGING_PAGE_SIZE;
    assert(get_std_handle_iat == stub_base + PROCESS_PE32_GET_STD_HANDLE_STUB_OFFSET);
    assert(write_file_iat == stub_base + PROCESS_PE32_WRITE_FILE_STUB_OFFSET);
    assert(exit_process_iat == stub_base + PROCESS_PE32_EXIT_PROCESS_STUB_OFFSET);
    assert(fake_map_calls == 7U);
    assert(fake_heap_alloc_calls == 1U && fake_heap_free_calls == 1U);
    assert_clean_return(0x13572468U, 0x80010001U, TEST_CR4_RESTRICTED | 0x01U);

    reset_fakes();
    make_pe32_exitprocess_fixture();
    memset(sample_pe32_exitprocess + TEST_PE_IDATA_RAW + 0x52U, 0, 16U);
    memcpy(sample_pe32_exitprocess + TEST_PE_IDATA_RAW + 0x52U,
           "WriteFile", sizeof("WriteFile"));
    assert(!process_run_pe32_console(sample_pe32_exitprocess,
                                     sizeof(sample_pe32_exitprocess), &result));
    expect_start_error(&result, PROCESS_START_ERROR_UNSUPPORTED_IMAGE);
    assert(fake_map_calls == 0U);
    assert(fake_heap_alloc_calls == 1U && fake_heap_free_calls == 1U);

    reset_fakes();
    make_pe32_return_fixture();
    put_pe32(sample_pe32, TEST_PE_OPTIONAL + 96U + 8U, 0x1000U);
    put_pe32(sample_pe32, TEST_PE_OPTIONAL + 96U + 12U, 8U);
    assert(!process_run_pe32_console(sample_pe32, sizeof(sample_pe32), &result));
    expect_start_error(&result, PROCESS_START_ERROR_UNSUPPORTED_IMAGE);
    assert(fake_map_calls == 0U);
    assert(fake_heap_alloc_calls == 1U && fake_heap_free_calls == 1U);

    reset_fakes();
    make_pe32_return_fixture();
    put_pe32(sample_pe32, TEST_PE_OPTIONAL + 56U, PROCESS_NATIVE_IMAGE_MAX + 0x1000U);
    assert(!process_run_pe32_console(sample_pe32, sizeof(sample_pe32), &result));
    expect_start_error(&result, PROCESS_START_ERROR_UNSUPPORTED_IMAGE);
    assert(fake_map_calls == 0U && fake_heap_alloc_calls == 0U);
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

static void test_native_cxe_run_pipeline(void) {
    reset_fakes();
    process_result_t result;
    fake_user_action = USER_NATIVE_CONSOLE_WRITE;

    size_t package_size = make_native_cxe(sample_image, sizeof(sample_image));
    assert(package_size > CXE_HEADER_BYTES);
    cxe_package_view_t package;
    assert(cxe_open(sample_cxe, package_size, &package) == CXE_STATUS_OK);
    cxe_execution_target_t target = CXE_TARGET_UNKNOWN;
    assert(cxe_manifest_target(&package, &target) == CXE_STATUS_OK);
    assert(target == CXE_TARGET_NATIVE_I386);
    assert(package.payload_size == sizeof(sample_image));
    assert(memcmp(package.payload, sample_image, sizeof(sample_image)) == 0);

    assert(process_run_native_with_output(package.payload,
        (uint32_t)package.payload_size, 0, capture_console_output, NULL, &result));
    assert(result.reason == PROCESS_STOP_EXITED && result.exit_code == 13);
    assert(fake_seen_entry == PAGING_USER_BASE);
    assert(memcmp(fake_copied_image, sample_image, 0x100U) == 0);
    assert(memcmp(fake_copied_image + 0x113U, sample_image + 0x113U,
                  0x1100U - 0x113U) == 0);
    assert(memcmp(fake_copied_image + 0x1358U, sample_image + 0x1358U,
                  sizeof(sample_image) - 0x1358U) == 0);
    assert(fake_console_output_length == 619U);
    assert(fake_console_output_calls == 4U);

    sample_cxe[package_size - 1U] ^= 1U;
    cxe_package_view_t rejected_package;
    assert(cxe_open(sample_cxe, package_size, &rejected_package) ==
           CXE_STATUS_BAD_PAYLOAD_HASH);
    assert_clean_return(0x13572468U, 0x80010001U, TEST_CR4_RESTRICTED | 0x01U);
}

static void test_native_console_write(void) {
    reset_fakes();
    process_result_t result;
    fake_user_action = USER_NATIVE_CONSOLE_WRITE;

    assert(process_run_native_with_output(sample_image, sizeof(sample_image), 0,
        capture_console_output, NULL, &result));
    assert(result.reason == PROCESS_STOP_EXITED);
    assert(result.exit_code == 13);
    assert(fake_console_output_length == 619U);
    assert(fake_console_output_calls == 4U);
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
    test_pe32_console_runner();
    test_unknown_syscall_returns_enosys();
    test_native_console_write();
    test_native_cxe_run_pipeline();
    test_user_fault_capture();
    test_other_fault_and_sysenter_violation();
    test_tick_budget_and_unexpected_return();
    test_setup_rejections();
    test_setup_failure_cleanup();
    test_without_fast_syscall_instructions();
    puts("process control-flow tests passed (architecture mocked)");
    return 0;
}
