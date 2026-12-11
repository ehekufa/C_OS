#include "cxe_format.h"
#include "mbedtls/sha256.h"
#include "string.h"

#define TEST_PACKAGE_CAPACITY 1024U

static const uint8_t k_payload[] = "CXE parser test payload";
static const char k_manifest_v1[] =
    "{\"application\":{\"name\":\"Test\",\"payload_sha256\":\"c17757bb604cabdd03872423be530499d1cfdf7e35454dce9eea4f62dc7cd1a8\","
    "\"payload_size\":23,\"source_extension\":\".apk\","
    "\"source_file\":\"test.apk\",\"source_platform\":\"android\"},"
    "\"format\":\"cxe\",\"version\":1}";
static const char k_manifest_v2[] =
    "{\"application\":{\"name\":\"Test\",\"payload_sha256\":\"c17757bb604cabdd03872423be530499d1cfdf7e35454dce9eea4f62dc7cd1a8\","
    "\"payload_size\":23,\"source_extension\":\".apk\","
    "\"source_file\":\"test.apk\",\"source_platform\":\"android\"},"
    "\"execution\":{\"architecture\":\"declared-by-payload\","
    "\"runtime\":\"android-apk\",\"state\":\"wrapped-only\","
    "\"target\":\"android\"},\"format\":\"cxe\",\"version\":2}";
static const char k_manifest_native_i386[] =
    "{\"application\":{\"name\":\"Native test\",\"payload_sha256\":\"c17757bb604cabdd03872423be530499d1cfdf7e35454dce9eea4f62dc7cd1a8\","
    "\"payload_size\":23,\"source_extension\":\".bin\","
    "\"source_file\":\"test.bin\",\"source_platform\":\"native-i386\"},"
    "\"execution\":{\"architecture\":\"i386\",\"runtime\":\"c_os-cpl3\","
    "\"state\":\"sandboxed\",\"target\":\"native-i386\"},"
    "\"format\":\"cxe\",\"version\":2}";
static const char k_manifest_native_bad_runtime[] =
    "{\"application\":{\"name\":\"Native test\",\"payload_sha256\":\"c17757bb604cabdd03872423be530499d1cfdf7e35454dce9eea4f62dc7cd1a8\","
    "\"payload_size\":23,\"source_extension\":\".bin\","
    "\"source_file\":\"test.bin\",\"source_platform\":\"native-i386\"},"
    "\"execution\":{\"architecture\":\"i386\",\"runtime\":\"linux-i386\","
    "\"state\":\"sandboxed\",\"target\":\"native-i386\"},"
    "\"format\":\"cxe\",\"version\":2}";
static const char k_manifest_unsupported_linux[] =
    "{\"application\":{\"name\":\"Linux\",\"payload_sha256\":\"c17757bb604cabdd03872423be530499d1cfdf7e35454dce9eea4f62dc7cd1a8\","
    "\"payload_size\":23,\"source_extension\":\".elf\","
    "\"source_file\":\"test.elf\",\"source_platform\":\"linux\"},"
    "\"execution\":{\"architecture\":\"i386\",\"runtime\":\"linux-i386\","
    "\"state\":\"wrapped-only\",\"target\":\"linux\"},"
    "\"format\":\"cxe\",\"version\":2}";
static const char k_manifest_native_wrapped_only[] =
    "{\"application\":{\"name\":\"Native test\",\"payload_sha256\":\"c17757bb604cabdd03872423be530499d1cfdf7e35454dce9eea4f62dc7cd1a8\","
    "\"payload_size\":23,\"source_extension\":\".bin\","
    "\"source_file\":\"test.bin\",\"source_platform\":\"native-i386\"},"
    "\"execution\":{\"architecture\":\"i386\",\"runtime\":\"c_os-cpl3\","
    "\"state\":\"wrapped-only\",\"target\":\"native-i386\"},"
    "\"format\":\"cxe\",\"version\":2}";
static const uint8_t k_manifest_invalid_utf8[] = {
    '{', '\"', 'f', 'o', 'r', 'm', 'a', 't', '\"', ':', '\"', 0xC0U, 0xAFU, '\"', '}'
};

static int test_sha256(const uint8_t* data, size_t size, uint8_t output[32]) {
    mbedtls_sha256_context context;
    mbedtls_sha256_init(&context);
    int rc = mbedtls_sha256_starts_ret(&context, 0);
    if (rc == 0) rc = mbedtls_sha256_update_ret(&context, data, size);
    if (rc == 0) rc = mbedtls_sha256_finish_ret(&context, output);
    mbedtls_sha256_free(&context);
    return rc;
}

static size_t make_test_package(uint8_t* out, uint16_t version,
                                const char* manifest, size_t manifest_size) {
    const size_t payload_size = sizeof(k_payload) - 1U;
    const size_t total_size = CXE_HEADER_BYTES + manifest_size + payload_size;
    if (total_size > TEST_PACKAGE_CAPACITY) return 0;

    memset(out, 0, total_size);
    cxe_disk_header_t* header = (cxe_disk_header_t*)out;
    header->magic[0] = CXE_MAGIC_0;
    header->magic[1] = CXE_MAGIC_1;
    header->magic[2] = CXE_MAGIC_2;
    header->magic[3] = CXE_MAGIC_3;
    header->version = version;
    header->flags = 0;
    header->manifest_size = (uint32_t)manifest_size;
    header->payload_size = payload_size;

    uint8_t* manifest_bytes = out + CXE_HEADER_BYTES;
    memcpy(manifest_bytes, manifest, manifest_size);
    uint8_t* payload_bytes = manifest_bytes + manifest_size;
    memcpy(payload_bytes, k_payload, payload_size);
    if (test_sha256(manifest_bytes, manifest_size, header->manifest_sha256) != 0 ||
        test_sha256(payload_bytes, payload_size, header->payload_sha256) != 0) {
        return 0;
    }
    return total_size;
}

int main(void) {
    uint8_t package[TEST_PACKAGE_CAPACITY];
    uint8_t damaged[TEST_PACKAGE_CAPACITY];
    cxe_package_view_t view;

    size_t size = make_test_package(package, CXE_FORMAT_VERSION_V1,
                                    k_manifest_v1, sizeof(k_manifest_v1) - 1U);
    if (!size || cxe_open(package, size, &view) != CXE_STATUS_OK) return 1;
    if (view.version != CXE_FORMAT_VERSION_V1 || view.payload_size != sizeof(k_payload) - 1U ||
        memcmp(view.payload, k_payload, view.payload_size) != 0) return 2;
    cxe_execution_target_t target = CXE_TARGET_UNKNOWN;
    if (cxe_manifest_target(&view, &target) != CXE_STATUS_OK ||
        target != CXE_TARGET_ANDROID) return 11;

    size = make_test_package(package, CXE_FORMAT_VERSION_V2,
                             k_manifest_v2, sizeof(k_manifest_v2) - 1U);
    if (!size || cxe_open(package, size, &view) != CXE_STATUS_OK) return 3;
    if (view.version != CXE_FORMAT_VERSION_V2 || view.manifest_size != sizeof(k_manifest_v2) - 1U ||
        memcmp(view.manifest, k_manifest_v2, view.manifest_size) != 0) return 4;
    target = CXE_TARGET_UNKNOWN;
    if (cxe_manifest_target(&view, &target) != CXE_STATUS_OK ||
        target != CXE_TARGET_ANDROID) return 12;

    size = make_test_package(package, CXE_FORMAT_VERSION_V2,
                             k_manifest_native_i386, sizeof(k_manifest_native_i386) - 1U);
    if (!size || cxe_open(package, size, &view) != CXE_STATUS_OK) return 13;
    target = CXE_TARGET_UNKNOWN;
    if (cxe_manifest_target(&view, &target) != CXE_STATUS_OK ||
        target != CXE_TARGET_NATIVE_I386) return 14;

    size = make_test_package(package, CXE_FORMAT_VERSION_V2,
                             k_manifest_native_bad_runtime,
                             sizeof(k_manifest_native_bad_runtime) - 1U);
    if (!size || cxe_open(package, size, &view) != CXE_STATUS_OK ||
        cxe_manifest_target(&view, &target) != CXE_STATUS_BAD_MANIFEST) return 15;

    size = make_test_package(package, CXE_FORMAT_VERSION_V2,
                             k_manifest_native_wrapped_only,
                             sizeof(k_manifest_native_wrapped_only) - 1U);
    if (!size || cxe_open(package, size, &view) != CXE_STATUS_OK ||
        cxe_manifest_target(&view, &target) != CXE_STATUS_BAD_MANIFEST) return 18;

    size = make_test_package(package, CXE_FORMAT_VERSION_V2,
                             k_manifest_unsupported_linux,
                             sizeof(k_manifest_unsupported_linux) - 1U);
    if (!size || cxe_open(package, size, &view) != CXE_STATUS_OK ||
        cxe_manifest_target(&view, &target) != CXE_STATUS_UNSUPPORTED_TARGET) return 16;

    static const char malformed_manifest[] = "{\\\"format\\\":\\\"cxe\\\",\\\"version\\\":2";
    size = make_test_package(package, CXE_FORMAT_VERSION_V2,
                             malformed_manifest, sizeof(malformed_manifest) - 1U);
    if (!size || cxe_open(package, size, &view) != CXE_STATUS_OK ||
        cxe_manifest_target(&view, &target) != CXE_STATUS_BAD_MANIFEST) return 17;

    size = make_test_package(package, CXE_FORMAT_VERSION_V2,
                             (const char*)k_manifest_invalid_utf8,
                             sizeof(k_manifest_invalid_utf8));
    if (!size || cxe_open(package, size, &view) != CXE_STATUS_OK ||
        cxe_manifest_target(&view, &target) != CXE_STATUS_BAD_MANIFEST) return 19;

    memcpy(damaged, package, size);
    damaged[size - 1U] ^= 0x01U;
    if (cxe_open(damaged, size, &view) != CXE_STATUS_BAD_PAYLOAD_HASH) return 5;

    memcpy(damaged, package, size);
    ((cxe_disk_header_t*)damaged)->version = 99U;
    if (cxe_open(damaged, size, &view) != CXE_STATUS_UNSUPPORTED_VERSION) return 6;

    memcpy(damaged, package, size);
    damaged[CXE_HEADER_BYTES] ^= 0x01U;
    if (cxe_open(damaged, size, &view) != CXE_STATUS_BAD_MANIFEST_HASH) return 7;

    memcpy(damaged, package, size);
    ((cxe_disk_header_t*)damaged)->flags = 1U;
    if (cxe_open(damaged, size, &view) != CXE_STATUS_UNSUPPORTED_FLAGS) return 8;

    if (cxe_open(package, size - 1U, &view) != CXE_STATUS_BAD_LENGTH) return 9;
    if (cxe_open(package, CXE_HEADER_BYTES - 1U, &view) != CXE_STATUS_TOO_SMALL) return 10;
    return 0;
}
