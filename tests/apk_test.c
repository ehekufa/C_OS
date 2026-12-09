#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "apk.h"

#define TEST_XML_CAPACITY     4096U
#define TEST_ARCHIVE_CAPACITY 16384U
#define TEST_MAX_ENTRIES      4U
#define TEST_NO_INDEX         0xFFFFFFFFU
#define TEST_ZIP_UTF8_FLAG    0x0800U
#define TEST_ZIP_DESCRIPTOR   0x0008U
#define TEST_LOCAL_SIGNATURE  0x04034B50U
#define TEST_CENTRAL_SIGNATURE 0x02014B50U
#define TEST_EOCD_SIGNATURE   0x06054B50U
#define TEST_DESCRIPTOR_SIGNATURE 0x08074B50U

static uint8_t xml_bytes[TEST_XML_CAPACITY];
static uint8_t archive_bytes[TEST_ARCHIVE_CAPACITY];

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

static uint16_t get16(const uint8_t* bytes, size_t offset) {
    return (uint16_t)bytes[offset] | ((uint16_t)bytes[offset + 1U] << 8);
}

static uint32_t get32(const uint8_t* bytes, size_t offset) {
    return (uint32_t)bytes[offset] | ((uint32_t)bytes[offset + 1U] << 8) |
        ((uint32_t)bytes[offset + 2U] << 16) | ((uint32_t)bytes[offset + 3U] << 24);
}

static uint32_t test_crc32(const uint8_t* bytes, size_t size) {
    static const uint32_t table[16] = {
        0x00000000U, 0x1DB71064U, 0x3B6E20C8U, 0x26D930ACU,
        0x76DC4190U, 0x6B6B51F4U, 0x4DB26158U, 0x5005713CU,
        0xEDB88320U, 0xF00F9344U, 0xD6D6A3E8U, 0xCB61B38CU,
        0x9B64C2B0U, 0x86D3D2D4U, 0xA00AE278U, 0xBDBDF21CU
    };
    uint32_t crc = 0xFFFFFFFFU;
    for (size_t i = 0; i < size; ++i) {
        crc = table[(crc ^ bytes[i]) & 0x0FU] ^ (crc >> 4);
        crc = table[(crc ^ (bytes[i] >> 4)) & 0x0FU] ^ (crc >> 4);
    }
    return crc ^ 0xFFFFFFFFU;
}

static size_t align4(size_t value) {
    return (value + 3U) & ~((size_t)3U);
}

static size_t find_start_element(const uint8_t* xml, size_t xml_size, uint32_t name_index) {
    size_t position = get16(xml, 2U);
    while (position <= xml_size && xml_size - position >= 8U) {
        uint16_t type = get16(xml, position);
        uint32_t chunk_size = get32(xml, position + 4U);
        if (chunk_size < 8U || chunk_size > xml_size - position) return xml_size;
        if (type == 0x0102U && chunk_size >= 24U &&
            get32(xml, position + 20U) == name_index) {
            return position;
        }
        position += chunk_size;
    }
    return xml_size;
}

typedef struct test_string {
    const char* text;
    uint32_t length;
} test_string_t;

static const test_string_t k_strings[] = {
    {"manifest", 8U},
    {"package", 7U},
    {"com.example.demo", 16U},
    {"uses-permission", 15U},
    {"name", 4U},
    {"android.permission.INTERNET", 27U},
    {"application", 11U},
    {"activity", 8U},
    {".MainActivity", 13U},
    {"intent-filter", 13U},
    {"action", 6U},
    {"android.intent.action.MAIN", 26U},
    {"category", 8U},
    {"android.intent.category.LAUNCHER", 32U},
    {"android", 7U},
    {"http://schemas.android.com/apk/res/android", 42U},
    {"uses-permission-sdk-23", 22U},
    {"android.permission.ACCESS_NETWORK_STATE", 39U},
};

enum {
    S_MANIFEST,
    S_PACKAGE,
    S_PACKAGE_VALUE,
    S_USES_PERMISSION,
    S_NAME,
    S_PERMISSION_INTERNET,
    S_APPLICATION,
    S_ACTIVITY,
    S_MAIN_ACTIVITY,
    S_INTENT_FILTER,
    S_ACTION,
    S_MAIN_ACTION,
    S_CATEGORY,
    S_LAUNCHER_CATEGORY,
    S_ANDROID_PREFIX,
    S_ANDROID_URI,
    S_USES_PERMISSION_SDK,
    S_PERMISSION_NETWORK_STATE,
};

typedef struct test_attribute {
    uint32_t namespace_index;
    uint32_t name_index;
    uint32_t value_index;
} test_attribute_t;

static size_t append_string_pool(uint8_t* output, size_t capacity) {
    const size_t count = sizeof(k_strings) / sizeof(k_strings[0]);
    const size_t header_size = 28U;
    const size_t strings_start = header_size + count * 4U;
    size_t strings_size = 0;
    for (size_t i = 0; i < count; ++i) strings_size += 2U + k_strings[i].length + 1U;
    size_t chunk_size = align4(strings_start + strings_size);
    assert(chunk_size <= capacity);

    memset(output, 0, chunk_size);
    put16(output, 0U, 0x0001U);
    put16(output, 2U, (uint16_t)header_size);
    put32(output, 4U, (uint32_t)chunk_size);
    put32(output, 8U, (uint32_t)count);
    put32(output, 12U, 0U); /* style count */
    put32(output, 16U, 0x00000100U); /* UTF-8 string pool */
    put32(output, 20U, (uint32_t)strings_start);
    put32(output, 24U, 0U); /* no styles */

    size_t string_offset = 0;
    size_t data_offset = strings_start;
    for (size_t i = 0; i < count; ++i) {
        assert(k_strings[i].length < 0x80U); /* fixture uses one-byte lengths */
        put32(output, header_size + i * 4U, (uint32_t)string_offset);
        output[data_offset++] = (uint8_t)k_strings[i].length; /* UTF-16 unit length */
        output[data_offset++] = (uint8_t)k_strings[i].length; /* UTF-8 byte length */
        memcpy(output + data_offset, k_strings[i].text, k_strings[i].length);
        data_offset += k_strings[i].length;
        output[data_offset++] = 0U;
        string_offset = data_offset - strings_start;
    }
    return chunk_size;
}

static size_t append_namespace(uint8_t* output, size_t capacity, bool start) {
    const size_t chunk_size = 24U;
    assert(capacity >= chunk_size);
    memset(output, 0, chunk_size);
    put16(output, 0U, start ? 0x0100U : 0x0101U);
    put16(output, 2U, 16U);
    put32(output, 4U, (uint32_t)chunk_size);
    put32(output, 8U, 1U); /* line number */
    put32(output, 12U, TEST_NO_INDEX);
    put32(output, 16U, S_ANDROID_PREFIX);
    put32(output, 20U, S_ANDROID_URI);
    return chunk_size;
}

static size_t append_start_element(uint8_t* output, size_t capacity, uint32_t name_index,
                                   const test_attribute_t* attributes, uint16_t count) {
    const size_t chunk_size = 36U + (size_t)count * 20U;
    assert(capacity >= chunk_size);
    memset(output, 0, chunk_size);
    put16(output, 0U, 0x0102U);
    put16(output, 2U, 16U);
    put32(output, 4U, (uint32_t)chunk_size);
    put32(output, 8U, 1U);
    put32(output, 12U, TEST_NO_INDEX);
    put32(output, 16U, TEST_NO_INDEX); /* element namespace */
    put32(output, 20U, name_index);
    put16(output, 24U, 20U); /* attributes begin after ResXMLTree_attrExt */
    put16(output, 26U, 20U);
    put16(output, 28U, count);

    for (uint16_t i = 0; i < count; ++i) {
        size_t attribute_offset = 36U + (size_t)i * 20U;
        put32(output, attribute_offset, attributes[i].namespace_index);
        put32(output, attribute_offset + 4U, attributes[i].name_index);
        put32(output, attribute_offset + 8U, attributes[i].value_index);
        put16(output, attribute_offset + 12U, 8U);
        output[attribute_offset + 14U] = 0U;
        output[attribute_offset + 15U] = 0x03U; /* TYPE_STRING */
        put32(output, attribute_offset + 16U, attributes[i].value_index);
    }
    return chunk_size;
}

static size_t append_end_element(uint8_t* output, size_t capacity, uint32_t name_index) {
    const size_t chunk_size = 24U;
    assert(capacity >= chunk_size);
    memset(output, 0, chunk_size);
    put16(output, 0U, 0x0103U);
    put16(output, 2U, 16U);
    put32(output, 4U, (uint32_t)chunk_size);
    put32(output, 8U, 1U);
    put32(output, 12U, TEST_NO_INDEX);
    put32(output, 16U, TEST_NO_INDEX);
    put32(output, 20U, name_index);
    return chunk_size;
}

static size_t make_manifest(uint8_t* output, size_t capacity) {
    size_t offset = 8U;
    assert(capacity >= 8U);
    memset(output, 0, capacity);
    put16(output, 0U, 0x0003U);
    put16(output, 2U, 8U);

    size_t chunk_size = append_string_pool(output + offset, capacity - offset);
    offset += chunk_size;

    chunk_size = append_namespace(output + offset, capacity - offset, true);
    offset += chunk_size;

    const test_attribute_t package_attr[] = {{TEST_NO_INDEX, S_PACKAGE, S_PACKAGE_VALUE}};
    chunk_size = append_start_element(output + offset, capacity - offset,
                                      S_MANIFEST, package_attr, 1U);
    offset += chunk_size;

    const test_attribute_t internet_attr[] = {
        {S_ANDROID_URI, S_NAME, S_PERMISSION_INTERNET}
    };
    chunk_size = append_start_element(output + offset, capacity - offset,
                                      S_USES_PERMISSION, internet_attr, 1U);
    offset += chunk_size;
    chunk_size = append_end_element(output + offset, capacity - offset, S_USES_PERMISSION);
    offset += chunk_size;

    const test_attribute_t network_state_attr[] = {
        {S_ANDROID_URI, S_NAME, S_PERMISSION_NETWORK_STATE}
    };
    chunk_size = append_start_element(output + offset, capacity - offset,
                                      S_USES_PERMISSION_SDK, network_state_attr, 1U);
    offset += chunk_size;
    chunk_size = append_end_element(output + offset, capacity - offset, S_USES_PERMISSION_SDK);
    offset += chunk_size;

    chunk_size = append_start_element(output + offset, capacity - offset,
                                      S_APPLICATION, NULL, 0U);
    offset += chunk_size;
    const test_attribute_t activity_attr[] = {{S_ANDROID_URI, S_NAME, S_MAIN_ACTIVITY}};
    chunk_size = append_start_element(output + offset, capacity - offset,
                                      S_ACTIVITY, activity_attr, 1U);
    offset += chunk_size;

    chunk_size = append_start_element(output + offset, capacity - offset,
                                      S_INTENT_FILTER, NULL, 0U);
    offset += chunk_size;
    const test_attribute_t main_attr[] = {{S_ANDROID_URI, S_NAME, S_MAIN_ACTION}};
    chunk_size = append_start_element(output + offset, capacity - offset, S_ACTION, main_attr, 1U);
    offset += chunk_size;
    chunk_size = append_end_element(output + offset, capacity - offset, S_ACTION);
    offset += chunk_size;
    const test_attribute_t launcher_attr[] = {{S_ANDROID_URI, S_NAME, S_LAUNCHER_CATEGORY}};
    chunk_size = append_start_element(output + offset, capacity - offset,
                                      S_CATEGORY, launcher_attr, 1U);
    offset += chunk_size;
    chunk_size = append_end_element(output + offset, capacity - offset, S_CATEGORY);
    offset += chunk_size;
    chunk_size = append_end_element(output + offset, capacity - offset, S_INTENT_FILTER);
    offset += chunk_size;

    chunk_size = append_end_element(output + offset, capacity - offset, S_ACTIVITY);
    offset += chunk_size;
    chunk_size = append_end_element(output + offset, capacity - offset, S_APPLICATION);
    offset += chunk_size;
    chunk_size = append_end_element(output + offset, capacity - offset, S_MANIFEST);
    offset += chunk_size;
    chunk_size = append_namespace(output + offset, capacity - offset, false);
    offset += chunk_size;

    put32(output, 4U, (uint32_t)offset);
    return offset;
}

typedef struct test_zip_entry {
    const char* name;
    const uint8_t* data;
    uint32_t size;
    uint16_t method;
    const uint8_t* compressed;
    uint32_t compressed_size;
    bool descriptor;
} test_zip_entry_t;

typedef struct test_zip_layout {
    uint32_t local_offset[TEST_MAX_ENTRIES];
    uint32_t data_offset[TEST_MAX_ENTRIES];
    uint32_t central_entry_offset[TEST_MAX_ENTRIES];
    uint32_t eocd_offset;
    uint32_t central_offset;
} test_zip_layout_t;

static size_t make_zip(uint8_t* output, size_t capacity,
                       const test_zip_entry_t* entries, uint16_t entry_count,
                       test_zip_layout_t* layout) {
    assert(entry_count <= TEST_MAX_ENTRIES);
    memset(output, 0, capacity);
    memset(layout, 0, sizeof(*layout));
    size_t offset = 0;
    uint32_t crc[TEST_MAX_ENTRIES];
    uint32_t compressed_size[TEST_MAX_ENTRIES];
    uint16_t flags[TEST_MAX_ENTRIES];

    for (uint16_t i = 0; i < entry_count; ++i) {
        size_t name_size = strlen(entries[i].name);
        assert(name_size <= 255U);
        const uint8_t* compressed = entries[i].method == 0U
            ? entries[i].data : entries[i].compressed;
        uint32_t compressed_len = entries[i].method == 0U
            ? entries[i].size : entries[i].compressed_size;
        assert(compressed_len != 0U && entries[i].size != 0U);
        crc[i] = test_crc32(entries[i].data, entries[i].size);
        compressed_size[i] = compressed_len;
        flags[i] = TEST_ZIP_UTF8_FLAG | (entries[i].descriptor ? TEST_ZIP_DESCRIPTOR : 0U);
        layout->local_offset[i] = (uint32_t)offset;

        assert(offset + 30U + name_size + compressed_len + 16U < capacity);
        put32(output, offset, TEST_LOCAL_SIGNATURE);
        put16(output, offset + 4U, 20U);
        put16(output, offset + 6U, flags[i]);
        put16(output, offset + 8U, entries[i].method);
        put16(output, offset + 10U, 0U);
        put16(output, offset + 12U, 0U);
        put32(output, offset + 14U, entries[i].descriptor ? 0U : crc[i]);
        put32(output, offset + 18U, entries[i].descriptor ? 0U : compressed_len);
        put32(output, offset + 22U, entries[i].descriptor ? 0U : entries[i].size);
        put16(output, offset + 26U, (uint16_t)name_size);
        put16(output, offset + 28U, 0U);
        memcpy(output + offset + 30U, entries[i].name, name_size);
        layout->data_offset[i] = (uint32_t)(offset + 30U + name_size);
        memcpy(output + layout->data_offset[i], compressed, compressed_len);
        offset += 30U + name_size + compressed_len;
        if (entries[i].descriptor) {
            put32(output, offset, TEST_DESCRIPTOR_SIGNATURE);
            put32(output, offset + 4U, crc[i]);
            put32(output, offset + 8U, compressed_len);
            put32(output, offset + 12U, entries[i].size);
            offset += 16U;
        }
    }

    layout->central_offset = (uint32_t)offset;
    for (uint16_t i = 0; i < entry_count; ++i) {
        size_t name_size = strlen(entries[i].name);
        layout->central_entry_offset[i] = (uint32_t)offset;
        assert(offset + 46U + name_size < capacity);
        put32(output, offset, TEST_CENTRAL_SIGNATURE);
        put16(output, offset + 4U, 20U);
        put16(output, offset + 6U, 20U);
        put16(output, offset + 8U, flags[i]);
        put16(output, offset + 10U, entries[i].method);
        put16(output, offset + 12U, 0U);
        put16(output, offset + 14U, 0U);
        put32(output, offset + 16U, crc[i]);
        put32(output, offset + 20U, compressed_size[i]);
        put32(output, offset + 24U, entries[i].size);
        put16(output, offset + 28U, (uint16_t)name_size);
        put16(output, offset + 30U, 0U);
        put16(output, offset + 32U, 0U);
        put16(output, offset + 34U, 0U);
        put16(output, offset + 36U, 0U);
        put32(output, offset + 38U, 0U);
        put32(output, offset + 42U, layout->local_offset[i]);
        memcpy(output + offset + 46U, entries[i].name, name_size);
        offset += 46U + name_size;
    }

    size_t central_size = offset - layout->central_offset;
    layout->eocd_offset = (uint32_t)offset;
    assert(offset + 22U <= capacity);
    put32(output, offset, TEST_EOCD_SIGNATURE);
    put16(output, offset + 4U, 0U);
    put16(output, offset + 6U, 0U);
    put16(output, offset + 8U, entry_count);
    put16(output, offset + 10U, entry_count);
    put32(output, offset + 12U, (uint32_t)central_size);
    put32(output, offset + 16U, layout->central_offset);
    put16(output, offset + 20U, 0U);
    return offset + 22U;
}

static size_t make_test_archive(uint8_t* archive, size_t capacity,
                                const uint8_t* manifest, size_t manifest_size,
                                test_zip_layout_t* layout) {
    static const uint8_t payload[] = "hello from raw deflate";
    static const uint8_t deflated_payload[] = {
        0xCB, 0x48, 0xCD, 0xC9, 0xC9, 0x57, 0x48, 0x2B,
        0xCA, 0xCF, 0x55, 0x28, 0x4A, 0x2C, 0x57, 0x48,
        0x49, 0x4D, 0xCB, 0x49, 0x2C, 0x49, 0x05, 0x00
    };
    const test_zip_entry_t entries[] = {
        {"AndroidManifest.xml", manifest, (uint32_t)manifest_size, 0U,
         NULL, 0U, false},
        {"assets/message.txt", payload, sizeof(payload) - 1U, 8U,
         deflated_payload, sizeof(deflated_payload), true}
    };
    return make_zip(archive, capacity, entries, 2U, layout);
}

static void test_manifest_parser(void) {
    size_t xml_size = make_manifest(xml_bytes, sizeof(xml_bytes));
    apk_manifest_info_t info;
    assert(apk_parse_binary_manifest(xml_bytes, xml_size, &info) == APK_STATUS_OK);
    assert(strcmp(info.package_name, "com.example.demo") == 0);
    assert(strcmp(info.launcher_activity, "com.example.demo.MainActivity") == 0);
    assert(info.permission_count == 2U);
    assert(info.permissions[0].size == strlen("android.permission.INTERNET"));
    assert(memcmp(info.permissions[0].data, "android.permission.INTERNET",
                  info.permissions[0].size) == 0);
    assert(memcmp(info.permissions[1].data, "android.permission.ACCESS_NETWORK_STATE",
                  info.permissions[1].size) == 0);

    uint8_t damaged[TEST_XML_CAPACITY];
    memcpy(damaged, xml_bytes, xml_size);
    put32(damaged, 4U, (uint32_t)(xml_size - 1U));
    assert(apk_parse_binary_manifest(damaged, xml_size, &info) == APK_STATUS_BAD_MANIFEST);

    memcpy(damaged, xml_bytes, xml_size);
    put32(damaged, 8U + 16U, 0U); /* The subset deliberately requires UTF-8 string pools. */
    assert(apk_parse_binary_manifest(damaged, xml_size, &info) ==
           APK_STATUS_UNSUPPORTED_MANIFEST);

    size_t manifest_element = find_start_element(xml_bytes, xml_size, S_MANIFEST);
    assert(manifest_element < xml_size);
    memcpy(damaged, xml_bytes, xml_size);
    put32(damaged, manifest_element + 16U, S_ANDROID_URI);
    assert(apk_parse_binary_manifest(damaged, xml_size, &info) ==
           APK_STATUS_UNSUPPORTED_MANIFEST);

    memcpy(damaged, xml_bytes, xml_size);
    put32(damaged, manifest_element + 36U + 8U, S_PACKAGE);
    assert(apk_parse_binary_manifest(damaged, xml_size, &info) == APK_STATUS_BAD_MANIFEST);
}

static void test_archive_and_extract(void) {
    size_t xml_size = make_manifest(xml_bytes, sizeof(xml_bytes));
    test_zip_layout_t layout;
    size_t archive_size = make_test_archive(archive_bytes, sizeof(archive_bytes),
                                            xml_bytes, xml_size, &layout);
    apk_archive_t archive;
    apk_entry_t manifest_entry;
    apk_entry_t message_entry;
    assert(apk_open(archive_bytes, archive_size, &archive) == APK_STATUS_OK);
    assert(archive.entry_count == 2U);
    assert(apk_entry_at(&archive, 0U, &manifest_entry) == APK_STATUS_OK);
    assert(manifest_entry.name_size == strlen("AndroidManifest.xml"));
    assert(apk_find_entry(&archive, "assets/message.txt", strlen("assets/message.txt"),
                          &message_entry) == APK_STATUS_OK);

    uint8_t output[128];
    size_t output_size = 0;
    memset(output, 0xA5, sizeof(output));
    assert(apk_extract_entry(&archive, &message_entry, output, sizeof(output),
                             &output_size) == APK_STATUS_OK);
    assert(output_size == strlen("hello from raw deflate"));
    assert(memcmp(output, "hello from raw deflate", output_size) == 0);

    memset(output, 0xA5, sizeof(output));
    output_size = 77U;
    assert(apk_extract_entry(&archive, &message_entry, output, 3U,
                             &output_size) == APK_STATUS_BUFFER_TOO_SMALL);
    assert(output_size == 0U && output[0] == 0xA5U);

    uint8_t scratch[TEST_XML_CAPACITY];
    apk_manifest_info_t manifest_info;
    assert(apk_read_manifest(&archive, scratch, sizeof(scratch), &manifest_info) == APK_STATUS_OK);
    assert(strcmp(manifest_info.package_name, "com.example.demo") == 0);
    assert(strcmp(manifest_info.launcher_activity, "com.example.demo.MainActivity") == 0);
    assert(manifest_info.permission_count == 2U);
    assert(memcmp(manifest_info.permissions[0].data, "android.permission.INTERNET",
                  manifest_info.permissions[0].size) == 0);

    assert(apk_find_entry(&archive, "missing.dex", strlen("missing.dex"), &message_entry) ==
           APK_STATUS_ENTRY_NOT_FOUND);

    uint8_t damaged[TEST_ARCHIVE_CAPACITY];
    memcpy(damaged, archive_bytes, archive_size);
    damaged[layout.local_offset[0] + 30U] ^= 1U;
    assert(apk_open(damaged, archive_size, &archive) == APK_STATUS_BAD_LOCAL_HEADER);

    memcpy(damaged, archive_bytes, archive_size);
    put32(damaged, layout.eocd_offset + 12U, get32(damaged, layout.eocd_offset + 12U) + 1U);
    assert(apk_open(damaged, archive_size, &archive) == APK_STATUS_BAD_CENTRAL_DIRECTORY);

    memcpy(damaged, archive_bytes, archive_size);
    damaged[layout.eocd_offset] ^= 1U;
    assert(apk_open(damaged, archive_size, &archive) == APK_STATUS_BAD_ARCHIVE);

    memcpy(damaged, archive_bytes, archive_size);
    put16(damaged, layout.eocd_offset + 4U, 1U); /* multi-disk ZIP */
    assert(apk_open(damaged, archive_size, &archive) == APK_STATUS_UNSUPPORTED_FEATURE);

    memcpy(damaged, archive_bytes, archive_size);
    put32(damaged, layout.central_entry_offset[1] + 20U, 0xFFFFFFFFU); /* ZIP64 sentinel */
    assert(apk_open(damaged, archive_size, &archive) == APK_STATUS_UNSUPPORTED_FEATURE);

    memcpy(damaged, archive_bytes, archive_size);
    put16(damaged, layout.central_entry_offset[1] + 8U,
          TEST_ZIP_UTF8_FLAG | TEST_ZIP_DESCRIPTOR | 1U); /* encrypted entry */
    assert(apk_open(damaged, archive_size, &archive) == APK_STATUS_UNSUPPORTED_FEATURE);

    memcpy(damaged, archive_bytes, archive_size);
    put16(damaged, layout.central_entry_offset[1] + 10U, 99U); /* unknown compression */
    assert(apk_open(damaged, archive_size, &archive) == APK_STATUS_UNSUPPORTED_COMPRESSION);

    memcpy(damaged, archive_bytes, archive_size);
    uint32_t wrong_crc = get32(damaged, layout.central_entry_offset[1] + 16U) ^ 0x01020304U;
    put32(damaged, layout.central_entry_offset[1] + 16U, wrong_crc);
    put32(damaged, layout.data_offset[1] + 24U + 4U, wrong_crc); /* signed descriptor CRC */
    assert(apk_open(damaged, archive_size, &archive) == APK_STATUS_OK);
    assert(apk_find_entry(&archive, "assets/message.txt", strlen("assets/message.txt"),
                          &message_entry) == APK_STATUS_OK);
    memset(output, 0xA5, sizeof(output));
    assert(apk_extract_entry(&archive, &message_entry, output, sizeof(output),
                             &output_size) == APK_STATUS_BAD_CRC);
    assert(output[0] == 0xA5U);

    memcpy(damaged, archive_bytes, archive_size);
    damaged[layout.data_offset[1]] = 0xFFU; /* Reserved DEFLATE block type. */
    assert(apk_open(damaged, archive_size, &archive) == APK_STATUS_OK);
    assert(apk_find_entry(&archive, "assets/message.txt", strlen("assets/message.txt"),
                          &message_entry) == APK_STATUS_OK);
    assert(apk_extract_entry(&archive, &message_entry, output, sizeof(output),
                             &output_size) == APK_STATUS_BAD_DEFLATE);

    assert(apk_open(archive_bytes, APK_MAX_ARCHIVE_BYTES + 1U, &archive) ==
           APK_STATUS_TOO_LARGE);
}

static void test_rejected_paths_and_missing_manifest(void) {
    static const uint8_t body[] = {1U};
    const test_zip_entry_t traversal[] = {{"../escape", body, 1U, 0U, NULL, 0U, false}};
    test_zip_layout_t layout;
    size_t size = make_zip(archive_bytes, sizeof(archive_bytes), traversal, 1U, &layout);
    apk_archive_t archive;
    assert(apk_open(archive_bytes, size, &archive) == APK_STATUS_UNSAFE_ENTRY_NAME);

    static const uint8_t payload[] = "hello from raw deflate";
    static const uint8_t deflated_payload[] = {
        0xCB, 0x48, 0xCD, 0xC9, 0xC9, 0x57, 0x48, 0x2B,
        0xCA, 0xCF, 0x55, 0x28, 0x4A, 0x2C, 0x57, 0x48,
        0x49, 0x4D, 0xCB, 0x49, 0x2C, 0x49, 0x05, 0x00
    };
    const test_zip_entry_t no_manifest[] = {
        {"assets/message.txt", payload, sizeof(payload) - 1U, 8U,
         deflated_payload, sizeof(deflated_payload), false}
    };
    size = make_zip(archive_bytes, sizeof(archive_bytes), no_manifest, 1U, &layout);
    assert(apk_open(archive_bytes, size, &archive) == APK_STATUS_OK);
    uint8_t scratch[TEST_XML_CAPACITY];
    apk_manifest_info_t info;
    assert(apk_read_manifest(&archive, scratch, sizeof(scratch), &info) ==
           APK_STATUS_MISSING_MANIFEST);

    const test_zip_entry_t duplicates[] = {
        {"same.txt", body, 1U, 0U, NULL, 0U, false},
        {"same.txt", body, 1U, 0U, NULL, 0U, false}
    };
    size = make_zip(archive_bytes, sizeof(archive_bytes), duplicates, 2U, &layout);
    assert(apk_open(archive_bytes, size, &archive) == APK_STATUS_OK);
    apk_entry_t entry;
    assert(apk_find_entry(&archive, "same.txt", strlen("same.txt"), &entry) ==
           APK_STATUS_DUPLICATE_ENTRY);
}

int main(void) {
    test_manifest_parser();
    test_archive_and_extract();
    test_rejected_paths_and_missing_manifest();
    puts("APK ZIP/DEFLATE and binary-manifest validation tests passed (no runtime execution)");
    return 0;
}
