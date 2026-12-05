#include "cxe_format.h"
#include "mbedtls/sha256.h"
#include "string.h"

static int cxe_sha256(const uint8_t* data, size_t size, uint8_t digest[32]) {
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    int rc = mbedtls_sha256_starts_ret(&ctx, 0);
    if (rc == 0) rc = mbedtls_sha256_update_ret(&ctx, data, size);
    if (rc == 0) rc = mbedtls_sha256_finish_ret(&ctx, digest);
    mbedtls_sha256_free(&ctx);
    return rc;
}

static cxe_status_t cxe_check_digest(const uint8_t* data, size_t size,
                                     const uint8_t expected[32], cxe_status_t mismatch) {
    uint8_t actual[32];
    if (cxe_sha256(data, size, actual) != 0) return CXE_STATUS_HASH_ERROR;
    return memcmp(actual, expected, sizeof(actual)) == 0 ? CXE_STATUS_OK : mismatch;
}

cxe_status_t cxe_open(const void* bytes, size_t size, cxe_package_view_t* out_view) {
    if (!out_view) return CXE_STATUS_INVALID_ARGUMENT;
    memset(out_view, 0, sizeof(*out_view));
    if (!bytes) return CXE_STATUS_INVALID_ARGUMENT;
    if (size < CXE_HEADER_BYTES) return CXE_STATUS_TOO_SMALL;

    const uint8_t* raw = (const uint8_t*)bytes;
    const cxe_disk_header_t* header = (const cxe_disk_header_t*)raw;
    if (header->magic[0] != CXE_MAGIC_0 || header->magic[1] != CXE_MAGIC_1 ||
        header->magic[2] != CXE_MAGIC_2 || header->magic[3] != CXE_MAGIC_3) {
        return CXE_STATUS_BAD_MAGIC;
    }
    if (header->version != CXE_FORMAT_VERSION_V1 &&
        header->version != CXE_FORMAT_VERSION_V2) {
        return CXE_STATUS_UNSUPPORTED_VERSION;
    }
    if ((header->version == CXE_FORMAT_VERSION_V1 && header->flags != CXE_FLAGS_V1) ||
        (header->version == CXE_FORMAT_VERSION_V2 && header->flags != CXE_FLAGS_V2)) {
        return CXE_STATUS_UNSUPPORTED_FLAGS;
    }
    if (header->manifest_size == 0 || header->manifest_size > CXE_MANIFEST_MAX_BYTES) {
        return CXE_STATUS_BAD_LENGTH;
    }

    const size_t bytes_after_header = size - CXE_HEADER_BYTES;
    if ((size_t)header->manifest_size > bytes_after_header) return CXE_STATUS_BAD_LENGTH;
    const size_t payload_size = bytes_after_header - (size_t)header->manifest_size;
    if (header->payload_size != (uint64_t)payload_size) return CXE_STATUS_BAD_LENGTH;

    const uint8_t* manifest = raw + CXE_HEADER_BYTES;
    const uint8_t* payload = manifest + header->manifest_size;
    cxe_status_t digest_status = cxe_check_digest(
        manifest, header->manifest_size, header->manifest_sha256, CXE_STATUS_BAD_MANIFEST_HASH);
    if (digest_status != CXE_STATUS_OK) return digest_status;
    digest_status = cxe_check_digest(
        payload, payload_size, header->payload_sha256, CXE_STATUS_BAD_PAYLOAD_HASH);
    if (digest_status != CXE_STATUS_OK) return digest_status;

    out_view->version = header->version;
    out_view->manifest = manifest;
    out_view->manifest_size = header->manifest_size;
    out_view->payload = payload;
    out_view->payload_size = payload_size;
    return CXE_STATUS_OK;
}
