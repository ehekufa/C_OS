#ifndef COS_APK_H
#define COS_APK_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define APK_MAX_ARCHIVE_BYTES                 (64U * 1024U * 1024U)
#define APK_MAX_ENTRY_COUNT                   4096U
#define APK_MAX_ENTRY_NAME_BYTES              1024U
#define APK_MAX_ENTRY_UNCOMPRESSED_BYTES      (8U * 1024U * 1024U)
#define APK_MAX_TOTAL_UNCOMPRESSED_BYTES       (256U * 1024U * 1024U)
#define APK_MAX_MANIFEST_BYTES                (1U * 1024U * 1024U)
#define APK_MAX_MANIFEST_STRINGS              65535U
#define APK_MAX_XML_DEPTH                     64U
#define APK_MAX_MANIFEST_PERMISSIONS          64U
#define APK_PACKAGE_NAME_BYTES                128U
#define APK_ACTIVITY_NAME_BYTES               256U

typedef enum apk_status {
    APK_STATUS_OK = 0,
    APK_STATUS_INVALID_ARGUMENT,
    APK_STATUS_TOO_SMALL,
    APK_STATUS_TOO_LARGE,
    APK_STATUS_BAD_ARCHIVE,
    APK_STATUS_BAD_CENTRAL_DIRECTORY,
    APK_STATUS_BAD_LOCAL_HEADER,
    APK_STATUS_UNSUPPORTED_FEATURE,
    APK_STATUS_UNSUPPORTED_COMPRESSION,
    APK_STATUS_UNSAFE_ENTRY_NAME,
    APK_STATUS_ENTRY_NOT_FOUND,
    APK_STATUS_DUPLICATE_ENTRY,
    APK_STATUS_BUFFER_TOO_SMALL,
    APK_STATUS_BAD_DEFLATE,
    APK_STATUS_BAD_CRC,
    APK_STATUS_MISSING_MANIFEST,
    APK_STATUS_BAD_MANIFEST,
    APK_STATUS_UNSUPPORTED_MANIFEST,
    APK_STATUS_TOO_MANY_PERMISSIONS
} apk_status_t;

typedef struct apk_archive {
    const uint8_t* bytes;
    size_t size;
    uint32_t central_directory_offset;
    uint32_t central_directory_size;
    uint16_t entry_count;
} apk_archive_t;

typedef struct apk_entry {
    uint16_t index;
    uint16_t flags;
    uint16_t method;
    uint16_t name_size;
    const uint8_t* name;
    uint32_t crc32;
    uint32_t compressed_size;
    uint32_t uncompressed_size;
    uint32_t local_header_offset;
    uint32_t data_offset;
} apk_entry_t;

typedef struct apk_text_view {
    const char* data;
    uint32_t size;
} apk_text_view_t;

typedef struct apk_manifest_info {
    char package_name[APK_PACKAGE_NAME_BYTES];
    char launcher_activity[APK_ACTIVITY_NAME_BYTES];
    apk_text_view_t permissions[APK_MAX_MANIFEST_PERMISSIONS];
    uint16_t permission_count;
} apk_manifest_info_t;

/*
 * Open and fully bounds-check a single-disk, non-ZIP64 APK ZIP archive.
 * Methods 0 (stored) and 8 (raw DEFLATE) are supported. The returned view
 * references the caller's bytes, which must remain alive and unchanged.
 */
apk_status_t apk_open(const uint8_t* bytes, size_t size, apk_archive_t* archive);

/* Entries are indexed in central-directory order. Names are archive-backed. */
apk_status_t apk_entry_at(const apk_archive_t* archive, uint16_t index,
                          apk_entry_t* entry);
apk_status_t apk_find_entry(const apk_archive_t* archive, const char* name,
                            size_t name_size, apk_entry_t* entry);

/*
 * Extract one entry into caller memory. Output and archive storage must not
 * overlap. CRC-32 and the declared uncompressed length are checked before any
 * bytes are published to output. DEFLATE uses a temporary buffer whose growth
 * is capped from the declared entry size and the per-entry limit.
 */
apk_status_t apk_extract_entry(const apk_archive_t* archive, const apk_entry_t* entry,
                               uint8_t* output, size_t output_capacity,
                               size_t* output_size);

/*
 * Parse Android's UTF-8 binary XML manifest subset. Permission views point into
 * xml and stay valid only while xml remains alive. UTF-16 string pools and
 * unsupported XML chunks are rejected; an absent launcher activity is allowed.
 */
apk_status_t apk_parse_binary_manifest(const uint8_t* xml, size_t xml_size,
                                       apk_manifest_info_t* info);

/* Find, extract, and parse AndroidManifest.xml into caller-provided scratch. */
apk_status_t apk_read_manifest(const apk_archive_t* archive, uint8_t* scratch,
                               size_t scratch_capacity, apk_manifest_info_t* info);

#ifdef __cplusplus
}
#endif

#endif /* COS_APK_H */
