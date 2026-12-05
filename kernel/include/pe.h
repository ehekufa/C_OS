#ifndef COS_PE_H
#define COS_PE_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PE_MACHINE_I386              0x014CU
#define PE_MACHINE_AMD64             0x8664U
#define PE_SUBSYSTEM_WINDOWS_CUI      3U
#define PE_MAX_SECTIONS               96U
#define PE_MAX_RELOCATION_ENTRIES     1000000U
#define PE_MAX_IMAGE_BYTES            (64U * 1024U * 1024U)

typedef enum pe_status {
    PE_STATUS_OK = 0,
    PE_STATUS_INVALID_ARGUMENT,
    PE_STATUS_BAD_DOS_HEADER,
    PE_STATUS_BAD_PE_SIGNATURE,
    PE_STATUS_UNSUPPORTED_MACHINE,
    PE_STATUS_UNSUPPORTED_IMAGE_TYPE,
    PE_STATUS_UNSUPPORTED_SUBSYSTEM,
    PE_STATUS_BAD_OPTIONAL_HEADER,
    PE_STATUS_BAD_SECTION_TABLE,
    PE_STATUS_BAD_SECTION,
    PE_STATUS_BAD_DIRECTORY,
    PE_STATUS_BAD_ENTRY_POINT,
    PE_STATUS_BUFFER_TOO_SMALL,
    PE_STATUS_UNSUPPORTED_IMPORTS,
    PE_STATUS_RELOCATIONS_REQUIRED,
    PE_STATUS_UNSUPPORTED_RELOCATION,
    PE_STATUS_BAD_RELOCATION
} pe_status_t;

typedef struct pe_image_info {
    uint64_t image_base; /* Preferred base from the PE optional header. */
    uint64_t load_base;  /* Set by pe_load_static_console_image; zero for validation only. */
    uint32_t image_size;
    uint32_t entry_rva;
    uint16_t machine;
    uint16_t section_count;
    uint16_t subsystem;
    uint8_t  bits;
    uint32_t headers_size;
    uint32_t relocations_rva;
    uint32_t relocations_size;
    bool     has_imports;
} pe_image_info_t;

/*
 * Validate a bounded Windows console PE image: i386 PE32 or AMD64 PE32+.
 * This checks structure only; it does not map sections, relocate, resolve
 * imports, or make the image executable. In particular, PE32+ validation does
 * not enable 64-bit execution on this 32-bit kernel.
 */
pe_status_t pe_validate_console_image(const uint8_t* image, size_t image_size,
                                      pe_image_info_t* info);

/* Materialize a static PE image and apply HIGHLOW (PE32) or DIR64 (PE32+) relocations.
 * Import-bearing images are rejected. Relocation blocks/targets must be ordered,
 * nonoverlapping, and within PE_MAX_RELOCATION_ENTRIES. Input/output/info buffers
 * must not overlap. This does not enter the image or provide a Windows API environment.
 */
pe_status_t pe_load_static_console_image(const uint8_t* file, size_t file_size,
                                         uint64_t load_base, uint8_t* image_buffer,
                                         size_t image_capacity, pe_image_info_t* info);

#ifdef __cplusplus
}
#endif

#endif /* COS_PE_H */
