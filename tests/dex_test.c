#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dex.h"
#include "mbedtls/sha1.h"

#define TEST_HEADER_SIZE 0x70U
#define TEST_DEX_CAPACITY 2048U

static uint8_t dex_bytes[TEST_DEX_CAPACITY];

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

static uint32_t test_adler32(const uint8_t* bytes, size_t size) {
    uint32_t a = 1U;
    uint32_t b = 0U;
    for (size_t i = 0; i < size; ++i) {
        a = (a + bytes[i]) % 65521U;
        b = (b + a) % 65521U;
    }
    return (b << 16) | a;
}

static void update_checksum(uint8_t* bytes, size_t size) {
    put32(bytes, 8U, test_adler32(bytes + 12U, size - 12U));
}

static void update_integrity(uint8_t* bytes, size_t size) {
    uint8_t signature[20];
    assert(mbedtls_sha1_ret(bytes + 32U, size - 32U, signature) == 0);
    memcpy(bytes + 12U, signature, sizeof(signature));
    update_checksum(bytes, size);
}

static size_t append_string_data(uint8_t* bytes, size_t offset,
                                 const char* text, uint32_t length) {
    assert(length < 0x80U);
    bytes[offset++] = (uint8_t)length; /* UTF-16 code units for ASCII fixtures. */
    memcpy(bytes + offset, text, length);
    offset += length;
    bytes[offset++] = 0U;
    return offset;
}

static size_t align4(size_t offset) {
    return (offset + 3U) & ~((size_t)3U);
}

static size_t build_test_dex(uint8_t* bytes, size_t capacity) {
    static const char* const strings[] = {
        "Lcom/example/Main;",
        "Ljava/lang/Object;",
        "V",
        "VL",
        "Main.java",
        "run"
    };
    static const uint32_t string_lengths[] = {18U, 18U, 1U, 2U, 9U, 3U};
    const uint32_t string_count = (uint32_t)(sizeof(strings) / sizeof(strings[0]));
    const uint32_t string_ids_off = TEST_HEADER_SIZE;
    const uint32_t type_ids_off = string_ids_off + string_count * 4U;
    const uint32_t proto_ids_off = type_ids_off + 3U * 4U;
    const uint32_t method_ids_off = proto_ids_off + 12U;
    const uint32_t class_defs_off = method_ids_off + 8U;
    const uint32_t data_off = class_defs_off + 32U;
    const uint32_t type_list_off = data_off;
    const uint32_t string_data_off = type_list_off + 8U;

    memset(bytes, 0, capacity);
    memcpy(bytes, "dex\n035\0", 8U);
    put32(bytes, 36U, TEST_HEADER_SIZE);
    put32(bytes, 40U, 0x12345678U);
    put32(bytes, 56U, string_count);
    put32(bytes, 60U, string_ids_off);
    put32(bytes, 64U, 3U); /* type_ids_size */
    put32(bytes, 68U, type_ids_off);
    put32(bytes, 72U, 1U); /* proto_ids_size */
    put32(bytes, 76U, proto_ids_off);
    put32(bytes, 80U, 0U); /* field_ids_size */
    put32(bytes, 84U, 0U);
    put32(bytes, 88U, 1U); /* method_ids_size */
    put32(bytes, 92U, method_ids_off);
    put32(bytes, 96U, 1U); /* class_defs_size */
    put32(bytes, 100U, class_defs_off);
    put32(bytes, 108U, data_off);

    put32(bytes, type_list_off, 1U); /* one method parameter type */
    put16(bytes, type_list_off + 4U, 0U); /* class type */
    put16(bytes, type_list_off + 6U, 0U); /* required alignment padding */

    uint32_t string_offsets[6];
    size_t cursor = string_data_off;
    for (uint32_t i = 0; i < string_count; ++i) {
        string_offsets[i] = (uint32_t)cursor;
        cursor = append_string_data(bytes, cursor, strings[i], string_lengths[i]);
    }
    size_t map_off = align4(cursor);
    const uint32_t map_count = 9U;
    size_t file_size = map_off + 4U + map_count * 12U;
    assert(file_size <= capacity);

    for (uint32_t i = 0; i < string_count; ++i) {
        put32(bytes, string_ids_off + i * 4U, string_offsets[i]);
    }
    put32(bytes, type_ids_off, 0U);
    put32(bytes, type_ids_off + 4U, 1U);
    put32(bytes, type_ids_off + 8U, 2U);
    put32(bytes, proto_ids_off, 3U); /* shorty: V followed by L */
    put32(bytes, proto_ids_off + 4U, 2U); /* return type: V */
    put32(bytes, proto_ids_off + 8U, type_list_off);
    put16(bytes, method_ids_off, 0U); /* class_idx */
    put16(bytes, method_ids_off + 2U, 0U); /* proto_idx */
    put32(bytes, method_ids_off + 4U, 5U); /* name_idx: run */
    put32(bytes, class_defs_off, 0U); /* class_idx */
    put32(bytes, class_defs_off + 4U, 1U); /* public */
    put32(bytes, class_defs_off + 8U, 1U); /* superclass_idx */
    put32(bytes, class_defs_off + 12U, 0U); /* interfaces_off */
    put32(bytes, class_defs_off + 16U, 4U); /* source_file_idx */
    put32(bytes, class_defs_off + 20U, 0U); /* annotations_off */
    put32(bytes, class_defs_off + 24U, 0U); /* class_data_off */
    put32(bytes, class_defs_off + 28U, 0U); /* static_values_off */

    put32(bytes, map_off, map_count);
    const uint16_t map_types[9] = {
        0x0000U, 0x0001U, 0x0002U, 0x0003U, 0x0005U, 0x0006U,
        0x1001U, 0x2002U, 0x1000U
    };
    const uint32_t map_sizes[9] = {
        1U, string_count, 3U, 1U, 1U, 1U, 1U, string_count, 1U
    };
    const uint32_t map_offsets[9] = {
        0U, string_ids_off, type_ids_off, proto_ids_off, method_ids_off,
        class_defs_off, type_list_off, string_data_off, (uint32_t)map_off
    };
    for (uint32_t i = 0; i < map_count; ++i) {
        size_t item = map_off + 4U + i * 12U;
        put16(bytes, item, map_types[i]);
        put16(bytes, item + 2U, 0U);
        put32(bytes, item + 4U, map_sizes[i]);
        put32(bytes, item + 8U, map_offsets[i]);
    }

    put32(bytes, 32U, (uint32_t)file_size);
    put32(bytes, 104U, (uint32_t)(file_size - data_off));
    put32(bytes, 52U, (uint32_t)map_off);
    update_integrity(bytes, file_size);
    return file_size;
}

static void test_read_header_and_metadata(void) {
    size_t size = build_test_dex(dex_bytes, sizeof(dex_bytes));
    dex_file_t file;
    assert(dex_open(dex_bytes, size, &file) == DEX_STATUS_OK);
    assert(file.version == 35U);
    assert(file.string_ids_size == 6U);
    assert(file.type_ids_size == 3U);
    assert(file.proto_ids_size == 1U);
    assert(file.method_ids_size == 1U);
    assert(file.class_defs_size == 1U);

    dex_string_view_t string_view;
    assert(dex_string_at(&file, 5U, &string_view) == DEX_STATUS_OK);
    assert(string_view.byte_size == 3U && string_view.utf16_size == 3U);
    assert(memcmp(string_view.data, "run", 3U) == 0);
    assert(dex_string_at(&file, file.string_ids_size, &string_view) == DEX_STATUS_BAD_INDEX);

    dex_string_view_t descriptor;
    assert(dex_type_descriptor_at(&file, 0U, &descriptor) == DEX_STATUS_OK);
    assert(descriptor.byte_size == strlen("Lcom/example/Main;"));
    assert(memcmp(descriptor.data, "Lcom/example/Main;", descriptor.byte_size) == 0);

    dex_class_info_t class_info;
    assert(dex_class_at(&file, 0U, &class_info) == DEX_STATUS_OK);
    assert(class_info.class_index == 0U && class_info.access_flags == 1U);
    assert(class_info.superclass_index == 1U && class_info.source_file_index == 4U);
    assert(memcmp(class_info.descriptor.data, "Lcom/example/Main;",
                  class_info.descriptor.byte_size) == 0);

    dex_method_info_t method_info;
    assert(dex_method_at(&file, 0U, &method_info) == DEX_STATUS_OK);
    assert(method_info.method_index == 0U && method_info.class_index == 0U);
    assert(method_info.proto_index == 0U && method_info.name_index == 5U);
    assert(memcmp(method_info.class_descriptor.data, "Lcom/example/Main;",
                  method_info.class_descriptor.byte_size) == 0);
    assert(method_info.name.byte_size == 3U && memcmp(method_info.name.data, "run", 3U) == 0);
}

static void test_rejects_corruption_and_unsupported_forms(void) {
    size_t size = build_test_dex(dex_bytes, sizeof(dex_bytes));
    uint8_t damaged[TEST_DEX_CAPACITY];
    dex_file_t file;

    memcpy(damaged, dex_bytes, size);
    damaged[8U] ^= 1U;
    assert(dex_open(damaged, size, &file) == DEX_STATUS_BAD_CHECKSUM);

    memcpy(damaged, dex_bytes, size);
    damaged[12U] ^= 1U;
    update_checksum(damaged, size);
    assert(dex_open(damaged, size, &file) == DEX_STATUS_BAD_SIGNATURE);

    memcpy(damaged, dex_bytes, size);
    memcpy(damaged + 4U, "041", 3U);
    assert(dex_open(damaged, size, &file) == DEX_STATUS_UNSUPPORTED_VERSION);

    memcpy(damaged, dex_bytes, size);
    put32(damaged, 60U, 0xFFFFFFFCU); /* Out-of-range string_ids table. */
    update_integrity(damaged, size);
    assert(dex_open(damaged, size, &file) == DEX_STATUS_BAD_SECTION);

    memcpy(damaged, dex_bytes, size);
    put32(damaged, 52U, 0xFFFFFFFCU); /* Out-of-range map list. */
    update_integrity(damaged, size);
    assert(dex_open(damaged, size, &file) == DEX_STATUS_BAD_MAP);

    memcpy(damaged, dex_bytes, size);
    put32(damaged, TEST_HEADER_SIZE + 6U * 4U + 3U * 4U + 8U,
          0xFFFFFFFCU); /* Invalid proto parameter-list offset. */
    update_integrity(damaged, size);
    assert(dex_open(damaged, size, &file) == DEX_STATUS_BAD_SECTION);

    memcpy(damaged, dex_bytes, size);
    put32(damaged, 32U, (uint32_t)(size - 1U));
    update_integrity(damaged, size);
    assert(dex_open(damaged, size, &file) == DEX_STATUS_BAD_HEADER);

    memcpy(damaged, dex_bytes, size);
    damaged[0] = 'c';
    assert(dex_open(damaged, size, &file) == DEX_STATUS_BAD_MAGIC);

    assert(dex_open(dex_bytes, DEX_HEADER_SIZE - 1U, &file) == DEX_STATUS_TOO_SMALL);
    assert(dex_open(dex_bytes, DEX_MAX_FILE_BYTES + 1U, &file) == DEX_STATUS_TOO_LARGE);
}

static void test_validates_mutf8_on_access(void) {
    size_t size = build_test_dex(dex_bytes, sizeof(dex_bytes));
    uint8_t damaged[TEST_DEX_CAPACITY];
    memcpy(damaged, dex_bytes, size);

    /* Find the first string-data offset from the first string_id. */
    uint32_t first_data = (uint32_t)damaged[112U] |
        ((uint32_t)damaged[113U] << 8) | ((uint32_t)damaged[114U] << 16) |
        ((uint32_t)damaged[115U] << 24);
    damaged[first_data + 1U] = 0xF0U; /* Four-byte UTF-8 is not DEX MUTF-8. */
    update_integrity(damaged, size);

    dex_file_t file;
    assert(dex_open(damaged, size, &file) == DEX_STATUS_OK);
    dex_class_info_t class_info;
    assert(dex_class_at(&file, 0U, &class_info) == DEX_STATUS_BAD_STRING);
}

int main(void) {
    test_read_header_and_metadata();
    test_rejects_corruption_and_unsupported_forms();
    test_validates_mutf8_on_access();
    puts("DEX header, map, index, integrity, and metadata tests passed (no bytecode execution)");
    return 0;
}
