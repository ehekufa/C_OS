#ifndef COS_CXE_FORMAT_H
#define COS_CXE_FORMAT_H

#include "types.h"

/* CXE v1/v2 share this fixed little-endian disk header. */
#define CXE_MAGIC_0 'C'
#define CXE_MAGIC_1 'X'
#define CXE_MAGIC_2 'E'
#define CXE_MAGIC_3 '\0'
#define CXE_FORMAT_VERSION_V1 1U
#define CXE_FORMAT_VERSION_V2 2U
#define CXE_FORMAT_VERSION_CURRENT CXE_FORMAT_VERSION_V2
#define CXE_HEADER_BYTES 84U
#define CXE_FLAGS_V1 0U
#define CXE_FLAGS_V2 0U
#define CXE_MANIFEST_MAX_BYTES (64U * 1024U)

/*
 * Wire layout (little-endian i386):
 * magic[4], version:u16, flags:u16, manifest_size:u32, payload_size:u64,
 * manifest_sha256[32], payload_sha256[32]. The JSON manifest and then payload
 * immediately follow this fixed header.
 */
typedef struct cxe_disk_header {
    uint8_t  magic[4];
    uint16_t version;
    uint16_t flags;
    uint32_t manifest_size;
    uint64_t payload_size;
    uint8_t  manifest_sha256[32];
    uint8_t  payload_sha256[32];
} PACKED cxe_disk_header_t;

typedef enum cxe_status {
    CXE_STATUS_OK = 0,
    CXE_STATUS_INVALID_ARGUMENT,
    CXE_STATUS_TOO_SMALL,
    CXE_STATUS_BAD_MAGIC,
    CXE_STATUS_UNSUPPORTED_VERSION,
    CXE_STATUS_UNSUPPORTED_FLAGS,
    CXE_STATUS_BAD_LENGTH,
    CXE_STATUS_BAD_MANIFEST_HASH,
    CXE_STATUS_BAD_PAYLOAD_HASH,
    CXE_STATUS_HASH_ERROR,
    CXE_STATUS_BAD_MANIFEST,
    CXE_STATUS_UNSUPPORTED_TARGET
} cxe_status_t;

typedef enum cxe_execution_target {
    CXE_TARGET_UNKNOWN = 0,
    CXE_TARGET_NATIVE_I386,
    CXE_TARGET_ANDROID,
    CXE_TARGET_WINDOWS
} cxe_execution_target_t;

#define CXE_NATIVE_I386_RUNTIME "c_os-cpl3"
#define CXE_NATIVE_I386_STATE "sandboxed"

typedef struct cxe_package_view {
    uint16_t version;
    const uint8_t* manifest;
    uint32_t manifest_size;
    const uint8_t* payload;
    size_t payload_size;
    uint8_t payload_sha256[32];
} cxe_package_view_t;

#ifdef __cplusplus
extern "C" {
#endif

/* Validate a complete in-memory v1/v2 package and expose its manifest/payload. */
cxe_status_t cxe_open(const void* bytes, size_t size, cxe_package_view_t* out_view);
/* Validate the JSON schema and route a verified package to its declared target. */
cxe_status_t cxe_manifest_target(const cxe_package_view_t* view,
                                 cxe_execution_target_t* out_target);

#ifdef __cplusplus
}
#endif

#if defined(__cplusplus)
static_assert(sizeof(cxe_disk_header_t) == CXE_HEADER_BYTES, "CXE wire header size mismatch");
#else
_Static_assert(sizeof(cxe_disk_header_t) == CXE_HEADER_BYTES, "CXE wire header size mismatch");
#endif

#endif /* COS_CXE_FORMAT_H */
