#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "pe.h"

#define TEST_FILE_SIZE        0x600U
#define TEST_PE_OFFSET        0x80U
#define TEST_COFF_OFFSET      (TEST_PE_OFFSET + 4U)
#define TEST_OPTIONAL_OFFSET  (TEST_COFF_OFFSET + 20U)
#define TEST_PE32_OPTIONAL_SIZE 0xE0U
#define TEST_PE64_OPTIONAL_SIZE 0xF0U
#define TEST_PE32_SECTION_OFFSET (TEST_OPTIONAL_OFFSET + TEST_PE32_OPTIONAL_SIZE)
#define TEST_PE64_SECTION_OFFSET (TEST_OPTIONAL_OFFSET + TEST_PE64_OPTIONAL_SIZE)
#define TEST_RAW_OFFSET       0x200U

static uint8_t image[TEST_FILE_SIZE];

static void put16(uint8_t* bytes, size_t offset, uint16_t value) {
    bytes[offset] = (uint8_t)value;
    bytes[offset + 1U] = (uint8_t)(value >> 8);
}

static void put32(uint8_t* bytes, size_t offset, uint32_t value) {
    bytes[offset] = (uint8_t)value;
    bytes[offset + 1U] = (uint8_t)(value >> 8);
    bytes[offset + 2U] = (uint8_t)(value >> 16);
    bytes[offset + 3U] = (uint8_t)(value >> 24);
}

static void put64(uint8_t* bytes, size_t offset, uint64_t value) {
    put32(bytes, offset, (uint32_t)value);
    put32(bytes, offset + 4U, (uint32_t)(value >> 32));
}

static uint32_t get32(const uint8_t* bytes, size_t offset) {
    return (uint32_t)bytes[offset] | ((uint32_t)bytes[offset + 1U] << 8) |
        ((uint32_t)bytes[offset + 2U] << 16) | ((uint32_t)bytes[offset + 3U] << 24);
}

static uint64_t get64(const uint8_t* bytes, size_t offset) {
    return (uint64_t)bytes[offset] | ((uint64_t)bytes[offset + 1U] << 8) |
        ((uint64_t)bytes[offset + 2U] << 16) | ((uint64_t)bytes[offset + 3U] << 24) |
        ((uint64_t)bytes[offset + 4U] << 32) | ((uint64_t)bytes[offset + 5U] << 40) |
        ((uint64_t)bytes[offset + 6U] << 48) | ((uint64_t)bytes[offset + 7U] << 56);
}

static void make_dos_and_pe_headers(uint16_t machine, uint16_t optional_size,
                                    uint16_t characteristics) {
    memset(image, 0, sizeof(image));
    image[0] = 'M';
    image[1] = 'Z';
    put32(image, 0x3CU, TEST_PE_OFFSET);
    image[TEST_PE_OFFSET] = 'P';
    image[TEST_PE_OFFSET + 1U] = 'E';
    put16(image, TEST_COFF_OFFSET, machine);
    put16(image, TEST_COFF_OFFSET + 2U, 1U);
    put16(image, TEST_COFF_OFFSET + 16U, optional_size);
    put16(image, TEST_COFF_OFFSET + 18U, characteristics);
}

static void make_valid_pe32(void) {
    make_dos_and_pe_headers(PE_MACHINE_I386, TEST_PE32_OPTIONAL_SIZE, 0x0102U);
    put16(image, TEST_OPTIONAL_OFFSET, 0x010BU); /* PE32 optional header */
    put32(image, TEST_OPTIONAL_OFFSET + 16U, 0x1000U); /* entry RVA */
    put32(image, TEST_OPTIONAL_OFFSET + 28U, 0x00400000U); /* image base */
    put32(image, TEST_OPTIONAL_OFFSET + 32U, 0x1000U); /* section alignment */
    put32(image, TEST_OPTIONAL_OFFSET + 36U, 0x200U); /* file alignment */
    put32(image, TEST_OPTIONAL_OFFSET + 56U, 0x2000U); /* image size */
    put32(image, TEST_OPTIONAL_OFFSET + 60U, 0x200U); /* headers size */
    put16(image, TEST_OPTIONAL_OFFSET + 68U, PE_SUBSYSTEM_WINDOWS_CUI);
    put32(image, TEST_OPTIONAL_OFFSET + 92U, 16U); /* standard PE32 data directories */

    memcpy(image + TEST_PE32_SECTION_OFFSET, ".text", 5U);
    put32(image, TEST_PE32_SECTION_OFFSET + 8U, 0x180U); /* virtual size */
    put32(image, TEST_PE32_SECTION_OFFSET + 12U, 0x1000U); /* virtual address */
    put32(image, TEST_PE32_SECTION_OFFSET + 16U, 0x200U); /* raw size */
    put32(image, TEST_PE32_SECTION_OFFSET + 20U, TEST_RAW_OFFSET);
    put32(image, TEST_PE32_SECTION_OFFSET + 36U, 0x60000020U); /* code, read, execute */
    image[TEST_RAW_OFFSET] = 0xC3; /* ret */
}

static void make_valid_pe64(void) {
    make_dos_and_pe_headers(PE_MACHINE_AMD64, TEST_PE64_OPTIONAL_SIZE, 0x0022U);
    put16(image, TEST_OPTIONAL_OFFSET, 0x020BU); /* PE32+ optional header */
    put32(image, TEST_OPTIONAL_OFFSET + 16U, 0x1000U); /* entry RVA */
    put64(image, TEST_OPTIONAL_OFFSET + 24U, 0x0000000140000000ULL); /* image base */
    put32(image, TEST_OPTIONAL_OFFSET + 32U, 0x1000U); /* section alignment */
    put32(image, TEST_OPTIONAL_OFFSET + 36U, 0x200U); /* file alignment */
    put32(image, TEST_OPTIONAL_OFFSET + 56U, 0x2000U); /* image size */
    put32(image, TEST_OPTIONAL_OFFSET + 60U, 0x200U); /* headers size */
    put16(image, TEST_OPTIONAL_OFFSET + 68U, PE_SUBSYSTEM_WINDOWS_CUI);
    put32(image, TEST_OPTIONAL_OFFSET + 108U, 16U); /* standard PE32+ data directories */

    memcpy(image + TEST_PE64_SECTION_OFFSET, ".text", 5U);
    put32(image, TEST_PE64_SECTION_OFFSET + 8U, 0x180U);
    put32(image, TEST_PE64_SECTION_OFFSET + 12U, 0x1000U);
    put32(image, TEST_PE64_SECTION_OFFSET + 16U, 0x200U);
    put32(image, TEST_PE64_SECTION_OFFSET + 20U, TEST_RAW_OFFSET);
    put32(image, TEST_PE64_SECTION_OFFSET + 36U, 0x60000020U);
    image[TEST_RAW_OFFSET] = 0xC3;
}

static void make_relocatable_pe32(void) {
    const size_t relocation_section = TEST_PE32_SECTION_OFFSET + 40U;
    const size_t relocation_data_directory = TEST_OPTIONAL_OFFSET + 96U + 5U * 8U;
    make_valid_pe32();
    put16(image, TEST_COFF_OFFSET + 2U, 2U);
    put32(image, TEST_OPTIONAL_OFFSET + 56U, 0x3000U);
    put32(image, relocation_data_directory, 0x2000U);
    put32(image, relocation_data_directory + 4U, 12U);

    put32(image, TEST_RAW_OFFSET + 0x10U, 0x00401234U);
    memcpy(image + relocation_section, ".reloc", 6U);
    put32(image, relocation_section + 8U, 12U);
    put32(image, relocation_section + 12U, 0x2000U);
    put32(image, relocation_section + 16U, 0x200U);
    put32(image, relocation_section + 20U, 0x400U);
    put32(image, relocation_section + 36U, 0x42000040U);

    put32(image, 0x400U, 0x1000U);
    put32(image, 0x404U, 12U);
    put16(image, 0x408U, 0x3010U); /* HIGHLOW at RVA 0x1010 */
    put16(image, 0x40AU, 0U);
}

static void make_relocatable_pe64(void) {
    const size_t relocation_section = TEST_PE64_SECTION_OFFSET + 40U;
    const size_t relocation_data_directory = TEST_OPTIONAL_OFFSET + 112U + 5U * 8U;
    make_valid_pe64();
    put16(image, TEST_COFF_OFFSET + 2U, 2U);
    put32(image, TEST_OPTIONAL_OFFSET + 56U, 0x3000U);
    put32(image, relocation_data_directory, 0x2000U);
    put32(image, relocation_data_directory + 4U, 12U);

    put64(image, TEST_RAW_OFFSET + 0x10U, 0x0000000140001234ULL);
    memcpy(image + relocation_section, ".reloc", 6U);
    put32(image, relocation_section + 8U, 12U);
    put32(image, relocation_section + 12U, 0x2000U);
    put32(image, relocation_section + 16U, 0x200U);
    put32(image, relocation_section + 20U, 0x400U);
    put32(image, relocation_section + 36U, 0x42000040U);

    put32(image, 0x400U, 0x1000U); /* Page RVA */
    put32(image, 0x404U, 12U); /* Block size */
    put16(image, 0x408U, 0xA010U); /* DIR64 at RVA 0x1010 */
    put16(image, 0x40AU, 0U); /* ABSOLUTE padding */
}

static void expect_status(pe_status_t expected) {
    static unsigned case_number;
    pe_image_info_t info;
    pe_status_t actual = pe_validate_console_image(image, sizeof(image), &info);
    case_number++;
    if (actual != expected) {
        fprintf(stderr, "PE negative test %u: expected status %u, got %u\n",
                case_number, (unsigned)expected, (unsigned)actual);
        assert(actual == expected);
    }
}

static void test_pe32(void) {
    pe_image_info_t info;
    make_valid_pe32();
    assert(pe_validate_console_image(image, sizeof(image), &info) == PE_STATUS_OK);
    assert(info.image_base == 0x00400000U);
    assert(info.image_size == 0x2000U);
    assert(info.entry_rva == 0x1000U);
    assert(info.machine == PE_MACHINE_I386);
    assert(info.section_count == 1U);
    assert(info.subsystem == PE_SUBSYSTEM_WINDOWS_CUI);
    assert(info.bits == 32U);

    assert(pe_validate_console_image(NULL, sizeof(image), &info) == PE_STATUS_INVALID_ARGUMENT);
    assert(pe_validate_console_image(image, 63U, &info) == PE_STATUS_INVALID_ARGUMENT);

    make_valid_pe32();
    image[0] = 'N';
    expect_status(PE_STATUS_BAD_DOS_HEADER);

    make_valid_pe32();
    put32(image, 0x3CU, 0xFFFFFFF0U);
    expect_status(PE_STATUS_BAD_DOS_HEADER);

    make_valid_pe32();
    image[TEST_PE_OFFSET] = 'X';
    expect_status(PE_STATUS_BAD_PE_SIGNATURE);

    make_valid_pe32();
    put16(image, TEST_COFF_OFFSET, 0x01C0U); /* ARM32 is not this x86 runtime. */
    expect_status(PE_STATUS_UNSUPPORTED_MACHINE);

    make_valid_pe32();
    put16(image, TEST_COFF_OFFSET + 18U, 0x2102U); /* DLL images are not launch targets. */
    expect_status(PE_STATUS_UNSUPPORTED_IMAGE_TYPE);

    make_valid_pe32();
    put16(image, TEST_OPTIONAL_OFFSET, 0x020BU); /* PE32+ */
    expect_status(PE_STATUS_BAD_OPTIONAL_HEADER);

    make_valid_pe32();
    put16(image, TEST_COFF_OFFSET + 16U, 95U);
    expect_status(PE_STATUS_BAD_OPTIONAL_HEADER);

    make_valid_pe32();
    put16(image, TEST_COFF_OFFSET + 2U, PE_MAX_SECTIONS + 1U);
    expect_status(PE_STATUS_BAD_SECTION_TABLE);

    make_valid_pe32();
    put16(image, TEST_OPTIONAL_OFFSET + 68U, 2U); /* GUI is outside this first subset. */
    expect_status(PE_STATUS_UNSUPPORTED_SUBSYSTEM);

    make_valid_pe32();
    put32(image, TEST_OPTIONAL_OFFSET + 96U, 0x1FFFF000U);
    put32(image, TEST_OPTIONAL_OFFSET + 100U, 0x200U);
    expect_status(PE_STATUS_BAD_DIRECTORY);

    make_valid_pe32();
    put32(image, TEST_PE32_SECTION_OFFSET + 16U, 0x600U); /* Raw data extends past the file. */
    expect_status(PE_STATUS_BAD_SECTION);

    make_valid_pe32();
    put32(image, TEST_OPTIONAL_OFFSET + 60U, 0x800U); /* Headers exceed the input file. */
    expect_status(PE_STATUS_BAD_OPTIONAL_HEADER);

    make_valid_pe32();
    put32(image, TEST_OPTIONAL_OFFSET + 56U, 0x1000U); /* Aligned section exceeds image. */
    expect_status(PE_STATUS_BAD_SECTION);

    make_valid_pe32();
    put32(image, TEST_OPTIONAL_OFFSET + 16U, 0x1FFFU); /* Not backed by executable data. */
    expect_status(PE_STATUS_BAD_ENTRY_POINT);

    make_valid_pe32();
    put16(image, TEST_COFF_OFFSET + 2U, 2U);
    memcpy(image + TEST_PE32_SECTION_OFFSET + 40U, image + TEST_PE32_SECTION_OFFSET, 40U);
    expect_status(PE_STATUS_BAD_SECTION); /* Reject overlapping mapped sections. */
}

static void test_pe32_plus(void) {
    pe_image_info_t info;
    make_valid_pe64();
    assert(pe_validate_console_image(image, sizeof(image), &info) == PE_STATUS_OK);
    assert(info.image_base == 0x0000000140000000ULL);
    assert(info.image_size == 0x2000U);
    assert(info.entry_rva == 0x1000U);
    assert(info.machine == PE_MACHINE_AMD64);
    assert(info.section_count == 1U);
    assert(info.subsystem == PE_SUBSYSTEM_WINDOWS_CUI);
    assert(info.bits == 64U);
    assert(info.load_base == 0U); /* Validation does not claim to have mapped an image. */

    make_valid_pe64();
    put16(image, TEST_COFF_OFFSET, PE_MACHINE_I386); /* Machine/magic mismatch. */
    put16(image, TEST_COFF_OFFSET + 18U, 0x0102U);
    expect_status(PE_STATUS_BAD_OPTIONAL_HEADER);

    make_valid_pe64();
    put16(image, TEST_OPTIONAL_OFFSET, 0x010BU); /* AMD64 with PE32 optional header. */
    expect_status(PE_STATUS_BAD_OPTIONAL_HEADER);

    make_valid_pe64();
    put16(image, TEST_COFF_OFFSET + 18U, 0x0122U); /* AMD64 must not claim 32-bit code. */
    expect_status(PE_STATUS_UNSUPPORTED_IMAGE_TYPE);

    make_valid_pe64();
    put64(image, TEST_OPTIONAL_OFFSET + 24U, 0xFFFFFFFFFFFF0000ULL);
    put32(image, TEST_OPTIONAL_OFFSET + 56U, 0x20000U);
    expect_status(PE_STATUS_BAD_OPTIONAL_HEADER); /* Image base plus image size overflows. */

    make_valid_pe64();
    put32(image, TEST_OPTIONAL_OFFSET + 108U, 17U);
    expect_status(PE_STATUS_BAD_OPTIONAL_HEADER);
}

static void test_pe_static_loader(void) {
    static uint8_t loaded_image[0x3000U];
    static uint8_t large_loaded_image[0x20000U];
    pe_image_info_t info;

    make_relocatable_pe32();
    assert(pe_validate_console_image(image, sizeof(image), &info) == PE_STATUS_OK);
    assert(info.bits == 32U && info.relocations_rva == 0x2000U);
    assert(pe_load_static_console_image(image, sizeof(image), 0x00400000U,
                                        loaded_image, sizeof(loaded_image), &info) == PE_STATUS_OK);
    assert(get32(loaded_image, 0x1010U) == 0x00401234U);
    assert(info.image_base == 0x00400000U && info.load_base == 0x00400000U);

    assert(pe_load_static_console_image(image, sizeof(image), 0x00500000U,
                                        loaded_image, sizeof(loaded_image), &info) == PE_STATUS_OK);
    assert(get32(loaded_image, 0x1010U) == 0x00501234U);
    assert(pe_load_static_console_image(image, sizeof(image), 0x003F0000U,
                                        loaded_image, sizeof(loaded_image), &info) == PE_STATUS_OK);
    assert(get32(loaded_image, 0x1010U) == 0x003F1234U);

    put32(image, TEST_OPTIONAL_OFFSET + 56U, 0x20000U);
    memset(large_loaded_image, 0xA5, sizeof(large_loaded_image));
    assert(pe_load_static_console_image(image, sizeof(image), 0xFFFF0000U,
                                        large_loaded_image, sizeof(large_loaded_image), &info) ==
           PE_STATUS_INVALID_ARGUMENT);
    assert(large_loaded_image[0] == 0xA5U && info.image_size == 0U);

    make_valid_pe64();
    assert(pe_load_static_console_image(image, sizeof(image), 0x0000000140000000ULL,
                                        loaded_image, 0x2000U, &info) == PE_STATUS_OK);
    assert(info.bits == 64U && info.image_base == 0x0000000140000000ULL);
    assert(info.load_base == 0x0000000140000000ULL);
    assert(loaded_image[0] == 'M' && loaded_image[0x1000] == 0xC3U);
    assert(loaded_image[0x800] == 0U); /* Unmapped gaps are zero-filled. */

    memset(loaded_image, 0xA5, sizeof(loaded_image));
    assert(pe_load_static_console_image(image, sizeof(image), 0U,
                                        loaded_image, sizeof(loaded_image), &info) ==
           PE_STATUS_INVALID_ARGUMENT);
    assert(loaded_image[0] == 0xA5U);
    assert(pe_load_static_console_image(image, sizeof(image), 0x0000000140000001ULL,
                                        loaded_image, sizeof(loaded_image), &info) ==
           PE_STATUS_INVALID_ARGUMENT);
    assert(loaded_image[0] == 0xA5U);

    make_valid_pe64();
    memset(loaded_image, 0xA5, sizeof(loaded_image));
    assert(pe_load_static_console_image(image, sizeof(image), 0x0000000180000000ULL,
                                        loaded_image, 0x3000U, &info) ==
           PE_STATUS_RELOCATIONS_REQUIRED);
    assert(loaded_image[0] == 0xA5U); /* Preflight failure leaves the destination untouched. */

    make_relocatable_pe64();
    put16(image, 0x408U, 0U);
    put16(image, 0x40AU, 0U); /* An ABSOLUTE-only table has no usable fixups. */
    assert(pe_load_static_console_image(image, sizeof(image), 0x0000000180000000ULL,
                                        loaded_image, sizeof(loaded_image), &info) ==
           PE_STATUS_RELOCATIONS_REQUIRED);
    assert(loaded_image[0] == 0U);

    make_relocatable_pe64();
    assert(pe_validate_console_image(image, sizeof(image), &info) == PE_STATUS_OK);
    assert(info.relocations_rva == 0x2000U && info.relocations_size == 12U);
    assert(pe_load_static_console_image(image, sizeof(image), 0x0000000140000000ULL,
                                        loaded_image, sizeof(loaded_image), &info) == PE_STATUS_OK);
    assert(get64(loaded_image, 0x1010U) == 0x0000000140001234ULL);

    assert(pe_load_static_console_image(image, sizeof(image), 0x0000000180000000ULL,
                                        loaded_image, sizeof(loaded_image), &info) == PE_STATUS_OK);
    assert(info.image_base == 0x0000000140000000ULL);
    assert(info.load_base == 0x0000000180000000ULL);
    assert(get64(loaded_image, 0x1010U) == 0x0000000180001234ULL);

    assert(pe_load_static_console_image(image, sizeof(image), 0x0000000130000000ULL,
                                        loaded_image, sizeof(loaded_image), &info) == PE_STATUS_OK);
    assert(get64(loaded_image, 0x1010U) == 0x0000000130001234ULL);

    make_relocatable_pe64();
    put16(image, 0x408U, 0x3010U); /* HIGHLOW is not valid in an AMD64 image. */
    assert(pe_load_static_console_image(image, sizeof(image), 0x0000000180000000ULL,
                                        loaded_image, sizeof(loaded_image), &info) ==
           PE_STATUS_UNSUPPORTED_RELOCATION);
    assert(loaded_image[0] == 0U); /* Failed loads are discarded. */

    make_relocatable_pe64();
    put32(image, 0x400U, 0x3000U); /* Relocation page begins at the end of the image. */
    assert(pe_load_static_console_image(image, sizeof(image), 0x0000000180000000ULL,
                                        loaded_image, sizeof(loaded_image), &info) ==
           PE_STATUS_BAD_RELOCATION);

    make_relocatable_pe64();
    put32(image, 0x404U, 4U); /* Relocation block is shorter than its fixed header. */
    assert(pe_load_static_console_image(image, sizeof(image), 0x0000000180000000ULL,
                                        loaded_image, sizeof(loaded_image), &info) ==
           PE_STATUS_BAD_RELOCATION);

    make_relocatable_pe64();
    put16(image, 0x408U, 0xAFFFU); /* DIR64 target straddles the 4 KiB relocation page. */
    assert(pe_load_static_console_image(image, sizeof(image), 0x0000000180000000ULL,
                                        loaded_image, sizeof(loaded_image), &info) ==
           PE_STATUS_BAD_RELOCATION);

    make_relocatable_pe64();
    put32(image, 0x400U, 0x2000U);
    put16(image, 0x408U, 0xA000U); /* Relocation target aliases the relocation table. */
    assert(pe_load_static_console_image(image, sizeof(image), 0x0000000180000000ULL,
                                        loaded_image, sizeof(loaded_image), &info) ==
           PE_STATUS_BAD_RELOCATION);

    make_relocatable_pe64();
    put64(image, TEST_RAW_OFFSET + 0x10U, UINT64_MAX - 0x10U);
    assert(pe_load_static_console_image(image, sizeof(image), 0x0000000180000000ULL,
                                        loaded_image, sizeof(loaded_image), &info) ==
           PE_STATUS_BAD_RELOCATION); /* Positive DIR64 adjustment would wrap. */
    assert(loaded_image[0] == 0U);

    make_relocatable_pe64();
    put64(image, TEST_RAW_OFFSET + 0x10U, 1U);
    assert(pe_load_static_console_image(image, sizeof(image), 0x0000000130000000ULL,
                                        loaded_image, sizeof(loaded_image), &info) ==
           PE_STATUS_BAD_RELOCATION); /* Negative DIR64 adjustment would underflow. */

    make_valid_pe64();
    const uint8_t import_directories[] = {1U, 11U, 12U, 13U};
    for (size_t i = 0; i < sizeof(import_directories); ++i) {
        size_t directory_offset = TEST_OPTIONAL_OFFSET + 112U +
            (size_t)import_directories[i] * 8U;
        make_valid_pe64();
        put32(image, directory_offset, 0x1000U);
        put32(image, directory_offset + 4U, 8U);
        assert(pe_load_static_console_image(image, sizeof(image), 0x0000000140000000ULL,
                                            loaded_image, sizeof(loaded_image), &info) ==
               PE_STATUS_UNSUPPORTED_IMPORTS);
    }

    make_valid_pe64();
    put32(image, TEST_OPTIONAL_OFFSET + 60U, 0x800U); /* Would read past the file if copied. */
    memset(loaded_image, 0xA5, sizeof(loaded_image));
    assert(pe_load_static_console_image(image, sizeof(image), 0x0000000140000000ULL,
                                        loaded_image, sizeof(loaded_image), &info) ==
           PE_STATUS_BAD_OPTIONAL_HEADER);
    assert(loaded_image[0] == 0xA5U);

    make_valid_pe64();
    assert(pe_load_static_console_image(image, sizeof(image), 0x0000000140000000ULL,
                                        loaded_image, 0x1FFFU, &info) ==
           PE_STATUS_BUFFER_TOO_SMALL);

    make_valid_pe64();
    uint8_t alias_buffer[0x3000U];
    memset(alias_buffer, 0, sizeof(alias_buffer));
    memcpy(alias_buffer, image, sizeof(image));
    assert(pe_load_static_console_image(alias_buffer, sizeof(image), 0x0000000140000000ULL,
                                        alias_buffer, sizeof(alias_buffer), &info) ==
           PE_STATUS_INVALID_ARGUMENT);
}

int main(void) {
    test_pe32();
    test_pe32_plus();
    test_pe_static_loader();
    puts("PE32/PE32+ validation and static image-load tests passed (no runtime execution)");
    return 0;
}
