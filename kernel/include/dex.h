#ifndef COS_DEX_H
#define COS_DEX_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DEX_MAX_FILE_BYTES             (8U * 1024U * 1024U)
#define DEX_MAX_STRING_IDS             262144U
#define DEX_MAX_TYPE_IDS               65536U
#define DEX_MAX_PROTO_IDS              65536U
#define DEX_MAX_FIELD_IDS              262144U
#define DEX_MAX_METHOD_IDS             262144U
#define DEX_MAX_CLASS_DEFS             65536U
#define DEX_MAX_MAP_ITEMS              64U
#define DEX_HEADER_SIZE                0x70U
#define DEX_NO_INDEX                   0xFFFFFFFFU

typedef enum dex_status {
    DEX_STATUS_OK = 0,
    DEX_STATUS_INVALID_ARGUMENT,
    DEX_STATUS_TOO_SMALL,
    DEX_STATUS_TOO_LARGE,
    DEX_STATUS_BAD_MAGIC,
    DEX_STATUS_UNSUPPORTED_VERSION,
    DEX_STATUS_BAD_HEADER,
    DEX_STATUS_UNSUPPORTED_FEATURE,
    DEX_STATUS_BAD_MAP,
    DEX_STATUS_BAD_SECTION,
    DEX_STATUS_BAD_CHECKSUM,
    DEX_STATUS_BAD_SIGNATURE,
    DEX_STATUS_BAD_STRING,
    DEX_STATUS_BAD_INDEX,
    DEX_STATUS_BAD_DESCRIPTOR
} dex_status_t;

typedef struct dex_file {
    const uint8_t* bytes;
    size_t size;
    uint32_t version; /* Numeric DEX version, e.g. 35 for dex\n035\0. */
    uint32_t map_off;
    uint32_t data_off;
    uint32_t data_size;
    uint32_t string_ids_size;
    uint32_t string_ids_off;
    uint32_t type_ids_size;
    uint32_t type_ids_off;
    uint32_t proto_ids_size;
    uint32_t proto_ids_off;
    uint32_t field_ids_size;
    uint32_t field_ids_off;
    uint32_t method_ids_size;
    uint32_t method_ids_off;
    uint32_t class_defs_size;
    uint32_t class_defs_off;
    uint32_t string_data_off;
    uint32_t string_data_end;
} dex_file_t;

typedef struct dex_string_view {
    const char* data;
    uint32_t byte_size;
    uint32_t utf16_size;
} dex_string_view_t;

typedef struct dex_class_info {
    uint32_t class_index;
    uint32_t access_flags;
    uint32_t superclass_index; /* DEX_NO_INDEX means no superclass. */
    uint32_t source_file_index; /* DEX_NO_INDEX means no source-file metadata. */
    dex_string_view_t descriptor;
} dex_class_info_t;

typedef struct dex_method_info {
    uint32_t method_index;
    uint16_t class_index;
    uint16_t proto_index;
    uint32_t name_index;
    dex_string_view_t class_descriptor;
    dex_string_view_t name;
} dex_method_info_t;

/*
 * To inspect an APK's classes.dex, locate/extract that ZIP entry with the APK
 * API into caller-owned scratch, then pass the exact extracted bytes here.
 * Validate a bounded standard little-endian DEX 035-039 file and publish a
 * read-only view. This checks its header, Adler-32/SHA-1 integrity fields, map,
 * fixed ID tables, cross-table indices, and string-data offsets. MUTF-8 strings
 * are decoded and validated when requested. The DEX integrity digests detect
 * accidental changes; they are not signatures or evidence of a trusted
 * publisher. Keep the returned view and input bytes read-only; bytes must remain
 * alive and unchanged. Code items, class-data, annotation, call-site/method-handle
 * payloads, and bytecode are not decoded.
 */
dex_status_t dex_open(const uint8_t* bytes, size_t size, dex_file_t* file);

/* Returned string data uses DEX modified UTF-8 (MUTF-8), not standard UTF-8. */
dex_status_t dex_string_at(const dex_file_t* file, uint32_t string_index,
                           dex_string_view_t* string_view);
/* Resolve a type_id and validate descriptor syntax. Callers enforce context
 * rules such as void being valid only as a return type. */
dex_status_t dex_type_descriptor_at(const dex_file_t* file, uint32_t type_index,
                                    dex_string_view_t* descriptor);
/* Read class_def and method_id metadata; views point into the DEX bytes. */
dex_status_t dex_class_at(const dex_file_t* file, uint32_t class_index,
                          dex_class_info_t* class_info);
dex_status_t dex_method_at(const dex_file_t* file, uint32_t method_index,
                           dex_method_info_t* method_info);

#ifdef __cplusplus
}
#endif

#endif /* COS_DEX_H */
