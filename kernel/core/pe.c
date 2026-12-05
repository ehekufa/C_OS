#include "pe.h"
#include "string.h"

#define PE_DOS_HEADER_BYTES         64U
#define PE_SIGNATURE_BYTES           4U
#define PE_COFF_HEADER_BYTES       20U
#define PE_PE32_OPTIONAL_MIN_BYTES  96U
#define PE_PE64_OPTIONAL_MIN_BYTES 112U
#define PE_SECTION_HEADER_BYTES    40U
#define PE_DIRECTORY_BYTES           8U
#define PE_DIRECTORY_COUNT_MAX      16U
#define PE_SECTION_EXECUTE          0x20000000U
#define PE_CHARACTERISTIC_EXECUTABLE 0x0002U
#define PE_CHARACTERISTIC_32BIT      0x0100U
#define PE_CHARACTERISTIC_DLL        0x2000U
#define PE_SUBSYSTEM_OFFSET          68U
#define PE_PE32_DIRECTORY_COUNT_OFFSET  92U
#define PE_PE32_DIRECTORY_START_OFFSET  96U
#define PE_PE64_DIRECTORY_COUNT_OFFSET 108U
#define PE_PE64_DIRECTORY_START_OFFSET 112U
#define PE_SECURITY_DIRECTORY_INDEX      4U

static uint16_t read_le16(const uint8_t* bytes) {
    return (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
}

static uint32_t read_le32(const uint8_t* bytes) {
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
        ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static uint64_t read_le64(const uint8_t* bytes) {
    return (uint64_t)read_le32(bytes) | ((uint64_t)read_le32(bytes + 4U) << 32);
}

static bool range_is_valid(size_t total_size, uint64_t offset, uint64_t length) {
    return offset <= (uint64_t)total_size && length <= (uint64_t)total_size - offset;
}

static bool is_power_of_two(uint32_t value) {
    return value != 0 && (value & (value - 1U)) == 0;
}

static uint64_t align_up(uint64_t value, uint32_t alignment) {
    return (value + alignment - 1U) & ~((uint64_t)alignment - 1U);
}

static bool ranges_overlap(uint64_t a_start, uint64_t a_end,
                           uint64_t b_start, uint64_t b_end) {
    return a_start < b_end && b_start < a_end;
}

static bool buffers_overlap(const void* left, size_t left_size,
                            const void* right, size_t right_size);

pe_status_t pe_validate_console_image(const uint8_t* image, size_t image_size,
                                      pe_image_info_t* info) {
    uint32_t section_virtual_start[PE_MAX_SECTIONS];
    uint32_t section_virtual_end[PE_MAX_SECTIONS];
    uint64_t section_raw_start[PE_MAX_SECTIONS];
    uint64_t section_raw_end[PE_MAX_SECTIONS];
    uint32_t section_count;
    uint32_t entry_rva;
    uint32_t size_of_image;
    uint32_t size_of_headers;
    uint32_t section_alignment;
    uint32_t file_alignment;
    uint32_t directory_count;
    uint32_t relocations_rva = 0;
    uint32_t relocations_size = 0;
    uint32_t directory_count_offset;
    uint32_t directory_start_offset;
    uint32_t optional_min_size;
    uint64_t image_base;
    uint64_t pe_offset;
    uint64_t coff_offset;
    uint64_t optional_offset;
    uint64_t section_table_offset;
    uint64_t section_table_end;
    uint16_t machine;
    uint16_t optional_size;
    uint16_t characteristics;
    uint16_t subsystem;
    uint8_t image_bits;
    uint16_t optional_magic;
    bool entry_is_executable = false;
    bool has_imports = false;

    if (!image || !info || image_size < PE_DOS_HEADER_BYTES ||
        buffers_overlap(image, image_size, info, sizeof(*info))) {
        return PE_STATUS_INVALID_ARGUMENT;
    }
    memset(info, 0, sizeof(*info));
    if (image[0] != 'M' || image[1] != 'Z') return PE_STATUS_BAD_DOS_HEADER;

    pe_offset = read_le32(image + 0x3CU);
    if (pe_offset < PE_DOS_HEADER_BYTES ||
        !range_is_valid(image_size, pe_offset, PE_SIGNATURE_BYTES + PE_COFF_HEADER_BYTES)) {
        return PE_STATUS_BAD_DOS_HEADER;
    }
    if (image[pe_offset] != 'P' || image[pe_offset + 1U] != 'E' ||
        image[pe_offset + 2U] != 0 || image[pe_offset + 3U] != 0) {
        return PE_STATUS_BAD_PE_SIGNATURE;
    }

    coff_offset = pe_offset + PE_SIGNATURE_BYTES;
    machine = read_le16(image + coff_offset);
    section_count = read_le16(image + coff_offset + 2U);
    optional_size = read_le16(image + coff_offset + 16U);
    characteristics = read_le16(image + coff_offset + 18U);
    if (machine == PE_MACHINE_I386) {
        image_bits = 32U;
        optional_min_size = PE_PE32_OPTIONAL_MIN_BYTES;
        directory_count_offset = PE_PE32_DIRECTORY_COUNT_OFFSET;
        directory_start_offset = PE_PE32_DIRECTORY_START_OFFSET;
    } else if (machine == PE_MACHINE_AMD64) {
        image_bits = 64U;
        optional_min_size = PE_PE64_OPTIONAL_MIN_BYTES;
        directory_count_offset = PE_PE64_DIRECTORY_COUNT_OFFSET;
        directory_start_offset = PE_PE64_DIRECTORY_START_OFFSET;
    } else {
        return PE_STATUS_UNSUPPORTED_MACHINE;
    }

    if (section_count == 0 || section_count > PE_MAX_SECTIONS) {
        return PE_STATUS_BAD_SECTION_TABLE;
    }
    if ((characteristics & PE_CHARACTERISTIC_EXECUTABLE) == 0 ||
        (characteristics & PE_CHARACTERISTIC_DLL) != 0 ||
        ((characteristics & PE_CHARACTERISTIC_32BIT) != 0) != (image_bits == 32U)) {
        return PE_STATUS_UNSUPPORTED_IMAGE_TYPE;
    }

    optional_offset = coff_offset + PE_COFF_HEADER_BYTES;
    if (optional_size < optional_min_size ||
        !range_is_valid(image_size, optional_offset, optional_size)) {
        return PE_STATUS_BAD_OPTIONAL_HEADER;
    }
    optional_magic = read_le16(image + optional_offset);
    if ((image_bits == 32U && optional_magic != 0x010BU) ||
        (image_bits == 64U && optional_magic != 0x020BU)) {
        return PE_STATUS_BAD_OPTIONAL_HEADER;
    }

    entry_rva = read_le32(image + optional_offset + 16U);
    image_base = image_bits == 32U
        ? read_le32(image + optional_offset + 28U)
        : read_le64(image + optional_offset + 24U);
    section_alignment = read_le32(image + optional_offset + 32U);
    file_alignment = read_le32(image + optional_offset + 36U);
    size_of_image = read_le32(image + optional_offset + 56U);
    size_of_headers = read_le32(image + optional_offset + 60U);
    subsystem = read_le16(image + optional_offset + PE_SUBSYSTEM_OFFSET);
    directory_count = read_le32(image + optional_offset + directory_count_offset);

    if (subsystem != PE_SUBSYSTEM_WINDOWS_CUI) return PE_STATUS_UNSUPPORTED_SUBSYSTEM;
    if (!is_power_of_two(section_alignment) || !is_power_of_two(file_alignment)) {
        return PE_STATUS_BAD_OPTIONAL_HEADER;
    }
    if (section_alignment < 0x1000U) {
        if (file_alignment != section_alignment) return PE_STATUS_BAD_OPTIONAL_HEADER;
    } else if (file_alignment < 512U || file_alignment > 65536U) {
        return PE_STATUS_BAD_OPTIONAL_HEADER;
    }
    if (optional_size < directory_start_offset ||
        directory_count > PE_DIRECTORY_COUNT_MAX ||
        directory_count > (optional_size - directory_start_offset) / PE_DIRECTORY_BYTES) {
        return PE_STATUS_BAD_OPTIONAL_HEADER;
    }
    if (image_base == 0 || (image_base & 0xFFFFU) != 0 ||
        size_of_image == 0 || size_of_image > PE_MAX_IMAGE_BYTES ||
        size_of_image % section_alignment != 0 || size_of_headers == 0 ||
        size_of_headers > size_of_image || size_of_headers > image_size ||
        size_of_headers % file_alignment != 0 ||
        image_base > UINT64_MAX - size_of_image ||
        (image_bits == 32U && image_base + size_of_image > 0x100000000ULL)) {
        return PE_STATUS_BAD_OPTIONAL_HEADER;
    }

    section_table_offset = optional_offset + optional_size;
    section_table_end = section_table_offset +
        (uint64_t)section_count * PE_SECTION_HEADER_BYTES;
    if (section_table_end < section_table_offset ||
        !range_is_valid(image_size, section_table_offset,
                        (uint64_t)section_count * PE_SECTION_HEADER_BYTES) ||
        section_table_end > size_of_headers) {
        return PE_STATUS_BAD_SECTION_TABLE;
    }

    for (uint32_t i = 0; i < directory_count; ++i) {
        uint64_t directory_offset = optional_offset + directory_start_offset +
            (uint64_t)i * PE_DIRECTORY_BYTES;
        uint32_t address = read_le32(image + directory_offset);
        uint32_t directory_size = read_le32(image + directory_offset + 4U);
        if (i == 1U || i == 11U || i == 12U || i == 13U) {
            has_imports = has_imports || address != 0 || directory_size != 0;
        }
        if (i == 5U) {
            relocations_rva = address;
            relocations_size = directory_size;
        }
        if (address == 0 && directory_size == 0) continue;
        if (address == 0 || directory_size == 0) return PE_STATUS_BAD_DIRECTORY;
        if (i == PE_SECURITY_DIRECTORY_INDEX) {
            if (!range_is_valid(image_size, address, directory_size)) {
                return PE_STATUS_BAD_DIRECTORY; /* The certificate table uses file offsets. */
            }
        } else if ((uint64_t)address + directory_size > size_of_image) {
            return PE_STATUS_BAD_DIRECTORY;
        }
    }

    for (uint32_t i = 0; i < section_count; ++i) {
        uint64_t section_offset = section_table_offset +
            (uint64_t)i * PE_SECTION_HEADER_BYTES;
        uint32_t virtual_size = read_le32(image + section_offset + 8U);
        uint32_t virtual_address = read_le32(image + section_offset + 12U);
        uint32_t raw_size = read_le32(image + section_offset + 16U);
        uint32_t raw_offset = read_le32(image + section_offset + 20U);
        uint32_t section_flags = read_le32(image + section_offset + 36U);
        uint32_t mapped_size = virtual_size > raw_size ? virtual_size : raw_size;
        uint64_t virtual_end;
        uint64_t aligned_virtual_end;

        if (mapped_size == 0 || virtual_address < size_of_headers ||
            virtual_address % section_alignment != 0) {
            return PE_STATUS_BAD_SECTION;
        }
        virtual_end = (uint64_t)virtual_address + mapped_size;
        aligned_virtual_end = align_up(virtual_end, section_alignment);
        if (virtual_end > size_of_image || aligned_virtual_end > size_of_image) {
            return PE_STATUS_BAD_SECTION;
        }

        if (raw_size != 0) {
            uint64_t raw_end = (uint64_t)raw_offset + raw_size;
            if (raw_offset < size_of_headers || raw_offset % file_alignment != 0 ||
                raw_size % file_alignment != 0 ||
                !range_is_valid(image_size, raw_offset, raw_size)) {
                return PE_STATUS_BAD_SECTION;
            }
            section_raw_start[i] = raw_offset;
            section_raw_end[i] = raw_end;
        } else {
            section_raw_start[i] = 0;
            section_raw_end[i] = 0;
        }
        section_virtual_start[i] = virtual_address;
        section_virtual_end[i] = (uint32_t)aligned_virtual_end;

        if ((section_flags & PE_SECTION_EXECUTE) != 0 && raw_size != 0 &&
            entry_rva >= virtual_address &&
            (uint64_t)entry_rva < (uint64_t)virtual_address + raw_size) {
            entry_is_executable = true;
        }
    }

    for (uint32_t i = 0; i < section_count; ++i) {
        for (uint32_t j = i + 1U; j < section_count; ++j) {
            if (ranges_overlap(section_virtual_start[i], section_virtual_end[i],
                               section_virtual_start[j], section_virtual_end[j])) {
                return PE_STATUS_BAD_SECTION;
            }
            if (section_raw_end[i] > section_raw_start[i] &&
                section_raw_end[j] > section_raw_start[j] &&
                ranges_overlap(section_raw_start[i], section_raw_end[i],
                               section_raw_start[j], section_raw_end[j])) {
                return PE_STATUS_BAD_SECTION;
            }
        }
    }

    if (entry_rva == 0 || entry_rva >= size_of_image || !entry_is_executable) {
        return PE_STATUS_BAD_ENTRY_POINT;
    }

    info->image_base = image_base;
    info->image_size = size_of_image;
    info->entry_rva = entry_rva;
    info->machine = machine;
    info->section_count = (uint16_t)section_count;
    info->subsystem = subsystem;
    info->bits = image_bits;
    info->headers_size = size_of_headers;
    info->relocations_rva = relocations_rva;
    info->relocations_size = relocations_size;
    info->has_imports = has_imports;
    return PE_STATUS_OK;
}

static bool buffers_overlap(const void* left, size_t left_size,
                            const void* right, size_t right_size) {
    uintptr_t left_start = (uintptr_t)left;
    uintptr_t right_start = (uintptr_t)right;
    if (left_size > UINTPTR_MAX - left_start || right_size > UINTPTR_MAX - right_start) {
        return true;
    }
    uintptr_t left_end = left_start + left_size;
    uintptr_t right_end = right_start + right_size;
    return left_start < right_end && right_start < left_end;
}

static pe_status_t process_relocations(uint8_t* image, const pe_image_info_t* info,
                                      uint64_t load_base, bool apply,
                                      bool* has_relocations) {
    uint32_t offset = 0;
    uint32_t total_entries = 0;
    uint32_t previous_page = 0;
    bool have_previous_page = false;

    if (has_relocations) *has_relocations = false;
    if (info->relocations_size == 0) return PE_STATUS_OK;

    while (offset < info->relocations_size) {
        uint32_t remaining = info->relocations_size - offset;
        if (remaining < 8U) return PE_STATUS_BAD_RELOCATION;

        const uint8_t* block = image + info->relocations_rva + offset;
        uint32_t page_rva = read_le32(block);
        uint32_t block_size = read_le32(block + 4U);
        if (block_size < 8U || block_size > remaining || ((block_size - 8U) & 1U) != 0 ||
            (page_rva & 0xFFFU) != 0 || page_rva >= info->image_size ||
            (have_previous_page && page_rva <= previous_page)) {
            return PE_STATUS_BAD_RELOCATION;
        }
        previous_page = page_rva;
        have_previous_page = true;

        uint32_t previous_target_offset = 0;
        bool have_previous_target = false;
        uint32_t entry_count = (block_size - 8U) / 2U;
        if (entry_count > PE_MAX_RELOCATION_ENTRIES - total_entries) {
            return PE_STATUS_BAD_RELOCATION;
        }
        total_entries += entry_count;
        for (uint32_t i = 0; i < entry_count; ++i) {
            uint16_t item = read_le16(block + 8U + i * 2U);
            uint16_t type = item >> 12;
            uint32_t within_page = item & 0x0FFFU;
            uint32_t width;
            uint64_t target;
            uint64_t target_end;

            if (type == 0U) continue; /* IMAGE_REL_BASED_ABSOLUTE padding. */
            if ((info->bits == 32U && type != 3U) || (info->bits == 64U && type != 10U)) {
                return PE_STATUS_UNSUPPORTED_RELOCATION;
            }
            if (has_relocations) *has_relocations = true;
            width = info->bits == 32U ? 4U : 8U;
            if (within_page + width > 0x1000U ||
                (have_previous_target && within_page < previous_target_offset + width)) {
                return PE_STATUS_BAD_RELOCATION;
            }
            previous_target_offset = within_page;
            have_previous_target = true;

            target = (uint64_t)page_rva + within_page;
            target_end = target + width;
            if (target_end > info->image_size ||
                ranges_overlap(target, target_end, info->relocations_rva,
                               (uint64_t)info->relocations_rva + info->relocations_size)) {
                return PE_STATUS_BAD_RELOCATION;
            }

            if (info->bits == 64U && load_base != info->image_base) {
                uint64_t value = read_le64(image + target);
                if (load_base > info->image_base) {
                    uint64_t delta = load_base - info->image_base;
                    if (value > UINT64_MAX - delta) return PE_STATUS_BAD_RELOCATION;
                } else {
                    uint64_t delta = info->image_base - load_base;
                    if (value < delta) return PE_STATUS_BAD_RELOCATION;
                }
            }

            if (apply) {
                if (info->bits == 32U) {
                    uint32_t value = read_le32(image + target);
                    uint32_t delta = (uint32_t)load_base - (uint32_t)info->image_base;
                    uint32_t relocated = value + delta;
                    image[target] = (uint8_t)relocated;
                    image[target + 1U] = (uint8_t)(relocated >> 8);
                    image[target + 2U] = (uint8_t)(relocated >> 16);
                    image[target + 3U] = (uint8_t)(relocated >> 24);
                } else if (load_base > info->image_base) {
                    uint64_t value = read_le64(image + target);
                    uint64_t relocated = value + (load_base - info->image_base);
                    for (uint32_t byte = 0; byte < 8U; ++byte) {
                        image[target + byte] = (uint8_t)(relocated >> (byte * 8U));
                    }
                } else if (load_base < info->image_base) {
                    uint64_t value = read_le64(image + target);
                    uint64_t relocated = value - (info->image_base - load_base);
                    for (uint32_t byte = 0; byte < 8U; ++byte) {
                        image[target + byte] = (uint8_t)(relocated >> (byte * 8U));
                    }
                }
            }
        }
        offset += block_size;
    }
    return PE_STATUS_OK;
}

pe_status_t pe_load_static_console_image(const uint8_t* file, size_t file_size,
                                         uint64_t load_base, uint8_t* image_buffer,
                                         size_t image_capacity, pe_image_info_t* info) {
    pe_image_info_t parsed;
    pe_status_t status;
    uint64_t pe_offset;
    uint64_t coff_offset;
    uint64_t optional_offset;
    uint64_t section_table_offset;
    uint16_t optional_size;
    bool has_relocations = false;

    if (!file || !image_buffer || !info ||
        buffers_overlap(file, file_size, image_buffer, image_capacity) ||
        buffers_overlap(file, file_size, info, sizeof(*info)) ||
        buffers_overlap(image_buffer, image_capacity, info, sizeof(*info))) {
        return PE_STATUS_INVALID_ARGUMENT;
    }
    memset(info, 0, sizeof(*info));

    status = pe_validate_console_image(file, file_size, &parsed);
    if (status != PE_STATUS_OK) return status;
    if (parsed.has_imports) return PE_STATUS_UNSUPPORTED_IMPORTS;
    if (image_capacity < parsed.image_size) return PE_STATUS_BUFFER_TOO_SMALL;
    if (load_base == 0 || (load_base & 0xFFFFU) != 0 ||
        load_base > UINT64_MAX - parsed.image_size ||
        (parsed.bits == 32U && load_base + parsed.image_size > 0x100000000ULL)) {
        return PE_STATUS_INVALID_ARGUMENT;
    }
    if (load_base != parsed.image_base && parsed.relocations_size == 0) {
        return PE_STATUS_RELOCATIONS_REQUIRED;
    }

    pe_offset = read_le32(file + 0x3CU);
    coff_offset = pe_offset + PE_SIGNATURE_BYTES;
    optional_offset = coff_offset + PE_COFF_HEADER_BYTES;
    optional_size = read_le16(file + coff_offset + 16U);
    section_table_offset = optional_offset + optional_size;

    memset(image_buffer, 0, parsed.image_size);
    memcpy(image_buffer, file, parsed.headers_size);
    for (uint32_t i = 0; i < parsed.section_count; ++i) {
        uint64_t section_offset = section_table_offset + (uint64_t)i * PE_SECTION_HEADER_BYTES;
        uint32_t virtual_address = read_le32(file + section_offset + 12U);
        uint32_t raw_size = read_le32(file + section_offset + 16U);
        uint32_t raw_offset = read_le32(file + section_offset + 20U);
        if (raw_size != 0) memcpy(image_buffer + virtual_address, file + raw_offset, raw_size);
    }

    status = process_relocations(image_buffer, &parsed, load_base, false, &has_relocations);
    if (status != PE_STATUS_OK) goto load_failed;
    if (load_base != parsed.image_base) {
        if (!has_relocations) {
            status = PE_STATUS_RELOCATIONS_REQUIRED;
            goto load_failed;
        }
        status = process_relocations(image_buffer, &parsed, load_base, true, NULL);
        if (status != PE_STATUS_OK) goto load_failed;
    }

    parsed.load_base = load_base;
    *info = parsed;
    return PE_STATUS_OK;

load_failed:
    memset(image_buffer, 0, parsed.image_size);
    return status;
}
