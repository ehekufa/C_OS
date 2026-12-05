#include "apk.h"
#include "string.h"
#include "lodepng.h"
#include "stdlib.h"

#define ZIP_EOCD_SIGNATURE       0x06054B50U
#define ZIP_CENTRAL_SIGNATURE    0x02014B50U
#define ZIP_LOCAL_SIGNATURE      0x04034B50U
#define ZIP_DESCRIPTOR_SIGNATURE 0x08074B50U
#define ZIP_EOCD_BYTES           22U
#define ZIP_CENTRAL_FIXED_BYTES  46U
#define ZIP_LOCAL_FIXED_BYTES    30U
#define ZIP_DESCRIPTOR_BYTES     12U
#define ZIP_MAX_COMMENT_BYTES    65535U
#define ZIP_FLAG_DEFLATE_1       0x0002U
#define ZIP_FLAG_DEFLATE_2       0x0004U
#define ZIP_FLAG_DATA_DESCRIPTOR 0x0008U
#define ZIP_FLAG_UTF8            0x0800U
#define ZIP_ALLOWED_FLAGS        (ZIP_FLAG_DEFLATE_1 | ZIP_FLAG_DEFLATE_2 | \
                                  ZIP_FLAG_DATA_DESCRIPTOR | ZIP_FLAG_UTF8)
#define ZIP_METHOD_STORED        0U
#define ZIP_METHOD_DEFLATE       8U
#define ZIP_EXTRA_ZIP64          0x0001U

#define AXML_CHUNK_STRING_POOL       0x0001U
#define AXML_CHUNK_RESOURCE_MAP      0x0180U
#define AXML_CHUNK_START_NAMESPACE  0x0100U
#define AXML_CHUNK_END_NAMESPACE    0x0101U
#define AXML_CHUNK_START_ELEMENT    0x0102U
#define AXML_CHUNK_END_ELEMENT      0x0103U
#define AXML_CHUNK_CDATA            0x0104U
#define AXML_UTF8_FLAG              0x00000100U
#define AXML_NO_INDEX               0xFFFFFFFFU
#define AXML_TYPE_STRING            0x03U

static const char k_android_namespace[] = "http://schemas.android.com/apk/res/android";

static uint16_t read_le16(const uint8_t* bytes) {
    return (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
}

static uint32_t read_le32(const uint8_t* bytes) {
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
        ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static uint32_t apk_crc32(const uint8_t* bytes, size_t size) {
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

static bool range_is_valid(size_t total_size, uint64_t offset, uint64_t length) {
    return offset <= (uint64_t)total_size && length <= (uint64_t)total_size - offset;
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

static bool byte_view_equals(const uint8_t* bytes, size_t size,
                             const char* text, size_t text_size) {
    return size == text_size && (size == 0 || memcmp(bytes, text, size) == 0);
}

static bool text_view_equals(apk_text_view_t view, const char* text) {
    return byte_view_equals((const uint8_t*)view.data, view.size, text, strlen(text));
}

static bool is_safe_entry_name(const uint8_t* name, size_t name_size) {
    size_t component_start = 0;
    if (!name || name_size == 0 || name_size > APK_MAX_ENTRY_NAME_BYTES || name[0] == '/' ||
        name[0] == '\\') {
        return false;
    }

    for (size_t i = 0; i <= name_size; ++i) {
        if (i == name_size || name[i] == '/') {
            size_t component_size = i - component_start;
            if (component_size == 0) {
                if (i != name_size || i == 0 || name[i - 1U] != '/') return false;
            } else if ((component_size == 1U && name[component_start] == '.') ||
                       (component_size == 2U && name[component_start] == '.' &&
                        name[component_start + 1U] == '.')) {
                return false;
            }
            component_start = i + 1U;
            continue;
        }

        uint8_t ch = name[i];
        if (ch == 0 || ch < 0x20U || ch == 0x7FU || ch == '\\' || ch == ':') return false;
    }
    return true;
}

static apk_status_t validate_extra_fields(const uint8_t* extra, size_t extra_size,
                                          apk_status_t malformed_status) {
    size_t offset = 0;
    while (offset < extra_size) {
        if (!range_is_valid(extra_size, offset, 4U)) return malformed_status;
        uint16_t tag = read_le16(extra + offset);
        uint16_t value_size = read_le16(extra + offset + 2U);
        offset += 4U;
        if (!range_is_valid(extra_size, offset, value_size)) return malformed_status;
        if (tag == ZIP_EXTRA_ZIP64) return APK_STATUS_UNSUPPORTED_FEATURE;
        offset += value_size;
    }
    return APK_STATUS_OK;
}

static bool archive_view_is_valid(const apk_archive_t* archive) {
    if (!archive || !archive->bytes || archive->size < ZIP_EOCD_BYTES ||
        archive->size > APK_MAX_ARCHIVE_BYTES ||
        archive->entry_count > APK_MAX_ENTRY_COUNT ||
        !range_is_valid(archive->size, archive->central_directory_offset,
                        archive->central_directory_size) ||
        buffers_overlap(archive->bytes, archive->size, archive, sizeof(*archive))) {
        return false;
    }
    return true;
}

static bool descriptor_matches(const uint8_t* bytes, size_t available,
                               uint32_t expected_crc, uint32_t expected_compressed,
                               uint32_t expected_uncompressed) {
    if (available >= ZIP_DESCRIPTOR_BYTES + 4U &&
        read_le32(bytes) == ZIP_DESCRIPTOR_SIGNATURE &&
        read_le32(bytes + 4U) == expected_crc &&
        read_le32(bytes + 8U) == expected_compressed &&
        read_le32(bytes + 12U) == expected_uncompressed) {
        return true;
    }
    return available >= ZIP_DESCRIPTOR_BYTES &&
        read_le32(bytes) == expected_crc &&
        read_le32(bytes + 4U) == expected_compressed &&
        read_le32(bytes + 8U) == expected_uncompressed;
}

static apk_status_t validate_local_record(const apk_archive_t* archive,
                                         apk_entry_t* entry) {
    const uint8_t* bytes = archive->bytes;
    uint32_t local_offset = entry->local_header_offset;
    uint32_t central_offset = archive->central_directory_offset;
    if (local_offset >= central_offset ||
        !range_is_valid(archive->size, local_offset, ZIP_LOCAL_FIXED_BYTES)) {
        return APK_STATUS_BAD_LOCAL_HEADER;
    }

    const uint8_t* local = bytes + local_offset;
    if (read_le32(local) != ZIP_LOCAL_SIGNATURE) return APK_STATUS_BAD_LOCAL_HEADER;
    uint16_t flags = read_le16(local + 6U);
    uint16_t method = read_le16(local + 8U);
    uint32_t crc = read_le32(local + 14U);
    uint32_t compressed_size = read_le32(local + 18U);
    uint32_t uncompressed_size = read_le32(local + 22U);
    uint16_t name_size = read_le16(local + 26U);
    uint16_t extra_size = read_le16(local + 28U);
    uint64_t variable_size = (uint64_t)name_size + extra_size;

    if (flags != entry->flags || method != entry->method || name_size != entry->name_size ||
        compressed_size == 0xFFFFFFFFU || uncompressed_size == 0xFFFFFFFFU ||
        !range_is_valid(archive->size, (uint64_t)local_offset + ZIP_LOCAL_FIXED_BYTES,
                        variable_size)) {
        return APK_STATUS_BAD_LOCAL_HEADER;
    }
    const uint8_t* local_name = local + ZIP_LOCAL_FIXED_BYTES;
    const uint8_t* local_extra = local_name + name_size;
    apk_status_t extra_status = validate_extra_fields(local_extra, extra_size,
                                                       APK_STATUS_BAD_LOCAL_HEADER);
    if (extra_status != APK_STATUS_OK) return extra_status;
    if (memcmp(local_name, entry->name, name_size) != 0) return APK_STATUS_BAD_LOCAL_HEADER;

    uint64_t data_offset = (uint64_t)local_offset + ZIP_LOCAL_FIXED_BYTES + variable_size;
    uint64_t data_end = data_offset + entry->compressed_size;
    if (data_offset > UINT32_MAX || data_end < data_offset || data_end > central_offset ||
        !range_is_valid(archive->size, data_offset, entry->compressed_size)) {
        return APK_STATUS_BAD_LOCAL_HEADER;
    }

    if ((flags & ZIP_FLAG_DATA_DESCRIPTOR) == 0) {
        if (crc != entry->crc32 || compressed_size != entry->compressed_size ||
            uncompressed_size != entry->uncompressed_size) {
            return APK_STATUS_BAD_LOCAL_HEADER;
        }
    } else if ((crc != 0 && crc != entry->crc32) ||
               (compressed_size != 0 && compressed_size != entry->compressed_size) ||
               (uncompressed_size != 0 && uncompressed_size != entry->uncompressed_size)) {
        return APK_STATUS_BAD_LOCAL_HEADER;
    }

    if ((flags & ZIP_FLAG_DATA_DESCRIPTOR) != 0) {
        size_t descriptor_available = central_offset - (size_t)data_end;
        if (!descriptor_matches(bytes + data_end, descriptor_available, entry->crc32,
                                entry->compressed_size, entry->uncompressed_size)) {
            return APK_STATUS_BAD_LOCAL_HEADER;
        }
    }

    entry->data_offset = (uint32_t)data_offset;
    return APK_STATUS_OK;
}

static apk_status_t parse_central_record(const apk_archive_t* archive,
                                         uint32_t record_offset,
                                         apk_entry_t* entry,
                                         uint32_t* next_record_offset) {
    uint64_t central_end = (uint64_t)archive->central_directory_offset +
        archive->central_directory_size;
    if (record_offset > central_end ||
        ZIP_CENTRAL_FIXED_BYTES > central_end - record_offset) {
        return APK_STATUS_BAD_CENTRAL_DIRECTORY;
    }

    const uint8_t* record = archive->bytes + record_offset;
    if (read_le32(record) != ZIP_CENTRAL_SIGNATURE) return APK_STATUS_BAD_CENTRAL_DIRECTORY;
    uint16_t flags = read_le16(record + 8U);
    uint16_t method = read_le16(record + 10U);
    uint32_t crc = read_le32(record + 16U);
    uint32_t compressed_size = read_le32(record + 20U);
    uint32_t uncompressed_size = read_le32(record + 24U);
    uint16_t name_size = read_le16(record + 28U);
    uint16_t extra_size = read_le16(record + 30U);
    uint16_t comment_size = read_le16(record + 32U);
    uint16_t disk_start = read_le16(record + 34U);
    uint32_t local_offset = read_le32(record + 42U);
    uint64_t record_size = (uint64_t)ZIP_CENTRAL_FIXED_BYTES + name_size +
        extra_size + comment_size;

    if ((flags & (uint16_t)~ZIP_ALLOWED_FLAGS) != 0 || disk_start != 0) {
        return APK_STATUS_UNSUPPORTED_FEATURE;
    }
    if ((method != ZIP_METHOD_STORED && method != ZIP_METHOD_DEFLATE) ||
        (method == ZIP_METHOD_STORED && (flags & (ZIP_FLAG_DEFLATE_1 | ZIP_FLAG_DEFLATE_2)) != 0)) {
        return APK_STATUS_UNSUPPORTED_COMPRESSION;
    }
    if (compressed_size == 0xFFFFFFFFU || uncompressed_size == 0xFFFFFFFFU ||
        local_offset == 0xFFFFFFFFU) {
        return APK_STATUS_UNSUPPORTED_FEATURE;
    }
    if (name_size == 0 || name_size > APK_MAX_ENTRY_NAME_BYTES ||
        record_size > central_end - record_offset) {
        return APK_STATUS_BAD_CENTRAL_DIRECTORY;
    }
    if (uncompressed_size > APK_MAX_ENTRY_UNCOMPRESSED_BYTES) return APK_STATUS_TOO_LARGE;
    if (method == ZIP_METHOD_STORED && compressed_size != uncompressed_size) {
        return APK_STATUS_BAD_CENTRAL_DIRECTORY;
    }

    const uint8_t* name = record + ZIP_CENTRAL_FIXED_BYTES;
    const uint8_t* extra = name + name_size;
    if (!is_safe_entry_name(name, name_size)) return APK_STATUS_UNSAFE_ENTRY_NAME;
    apk_status_t extra_status = validate_extra_fields(extra, extra_size,
                                                       APK_STATUS_BAD_CENTRAL_DIRECTORY);
    if (extra_status != APK_STATUS_OK) return extra_status;

    memset(entry, 0, sizeof(*entry));
    entry->flags = flags;
    entry->method = method;
    entry->name_size = name_size;
    entry->name = name;
    entry->crc32 = crc;
    entry->compressed_size = compressed_size;
    entry->uncompressed_size = uncompressed_size;
    entry->local_header_offset = local_offset;

    apk_status_t local_status = validate_local_record(archive, entry);
    if (local_status != APK_STATUS_OK) return local_status;
    *next_record_offset = record_offset + (uint32_t)record_size;
    return APK_STATUS_OK;
}

apk_status_t apk_open(const uint8_t* bytes, size_t size, apk_archive_t* archive) {
    size_t lower_bound;
    size_t eocd_offset = 0;
    bool found_eocd = false;
    apk_archive_t candidate;

    if (!bytes || !archive) return APK_STATUS_INVALID_ARGUMENT;
    if (buffers_overlap(bytes, size, archive, sizeof(*archive))) return APK_STATUS_INVALID_ARGUMENT;
    memset(archive, 0, sizeof(*archive));
    if (size < ZIP_EOCD_BYTES) return APK_STATUS_TOO_SMALL;
    if (size > APK_MAX_ARCHIVE_BYTES) return APK_STATUS_TOO_LARGE;

    lower_bound = size > ZIP_EOCD_BYTES + ZIP_MAX_COMMENT_BYTES
        ? size - ZIP_EOCD_BYTES - ZIP_MAX_COMMENT_BYTES : 0;
    size_t search_offset = size - ZIP_EOCD_BYTES;
    for (;;) {
        if (read_le32(bytes + search_offset) == ZIP_EOCD_SIGNATURE) {
            uint16_t comment_size = read_le16(bytes + search_offset + 20U);
            if (search_offset + ZIP_EOCD_BYTES + comment_size == size) {
                eocd_offset = search_offset;
                found_eocd = true;
                break;
            }
        }
        if (search_offset == lower_bound) break;
        --search_offset;
    }
    if (!found_eocd) return APK_STATUS_BAD_ARCHIVE;

    const uint8_t* eocd = bytes + eocd_offset;
    uint16_t disk_number = read_le16(eocd + 4U);
    uint16_t central_disk = read_le16(eocd + 6U);
    uint16_t entries_on_disk = read_le16(eocd + 8U);
    uint16_t entry_count = read_le16(eocd + 10U);
    uint32_t central_size = read_le32(eocd + 12U);
    uint32_t central_offset = read_le32(eocd + 16U);

    if (disk_number != 0 || central_disk != 0 || entries_on_disk != entry_count) {
        return APK_STATUS_UNSUPPORTED_FEATURE;
    }
    if (entry_count == 0xFFFFU || central_size == 0xFFFFFFFFU ||
        central_offset == 0xFFFFFFFFU) {
        return APK_STATUS_UNSUPPORTED_FEATURE;
    }
    if (entry_count > APK_MAX_ENTRY_COUNT) return APK_STATUS_TOO_LARGE;
    if (!range_is_valid(size, central_offset, central_size) ||
        (uint64_t)central_offset + central_size != eocd_offset) {
        return APK_STATUS_BAD_CENTRAL_DIRECTORY;
    }

    candidate.bytes = bytes;
    candidate.size = size;
    candidate.central_directory_offset = central_offset;
    candidate.central_directory_size = central_size;
    candidate.entry_count = entry_count;

    uint32_t cursor = central_offset;
    uint64_t total_uncompressed_size = 0;
    for (uint16_t i = 0; i < entry_count; ++i) {
        apk_entry_t entry;
        uint32_t next_cursor;
        apk_status_t status = parse_central_record(&candidate, cursor, &entry, &next_cursor);
        if (status != APK_STATUS_OK) return status;
        cursor = next_cursor;
        total_uncompressed_size += entry.uncompressed_size;
        if (total_uncompressed_size > APK_MAX_TOTAL_UNCOMPRESSED_BYTES) {
            return APK_STATUS_TOO_LARGE;
        }
    }
    if (cursor != central_offset + central_size) return APK_STATUS_BAD_CENTRAL_DIRECTORY;

    *archive = candidate;
    return APK_STATUS_OK;
}

static apk_status_t get_entry_from_index(const apk_archive_t* archive, uint16_t index,
                                        apk_entry_t* entry) {
    uint32_t cursor = archive->central_directory_offset;
    uint32_t next_cursor = cursor;
    for (uint16_t i = 0; i <= index; ++i) {
        apk_entry_t candidate;
        apk_status_t status = parse_central_record(archive, cursor, &candidate, &next_cursor);
        if (status != APK_STATUS_OK) return status;
        cursor = next_cursor;
        if (i == index) {
            candidate.index = index;
            *entry = candidate;
        }
    }
    return APK_STATUS_OK;
}

apk_status_t apk_entry_at(const apk_archive_t* archive, uint16_t index,
                          apk_entry_t* entry) {
    if (!archive_view_is_valid(archive) || !entry || index >= archive->entry_count ||
        buffers_overlap(archive->bytes, archive->size, entry, sizeof(*entry)) ||
        buffers_overlap(archive, sizeof(*archive), entry, sizeof(*entry))) {
        return APK_STATUS_INVALID_ARGUMENT;
    }
    apk_entry_t candidate;
    apk_status_t status = get_entry_from_index(archive, index, &candidate);
    if (status == APK_STATUS_OK) *entry = candidate;
    return status;
}

apk_status_t apk_find_entry(const apk_archive_t* archive, const char* name,
                            size_t name_size, apk_entry_t* entry) {
    if (!archive_view_is_valid(archive) || !name || !entry || name_size == 0 ||
        name_size > APK_MAX_ENTRY_NAME_BYTES || !is_safe_entry_name((const uint8_t*)name, name_size) ||
        buffers_overlap(archive->bytes, archive->size, entry, sizeof(*entry)) ||
        buffers_overlap(archive, sizeof(*archive), entry, sizeof(*entry))) {
        return APK_STATUS_INVALID_ARGUMENT;
    }

    apk_entry_t match;
    bool found = false;
    uint32_t cursor = archive->central_directory_offset;
    for (uint16_t i = 0; i < archive->entry_count; ++i) {
        apk_entry_t candidate;
        uint32_t next_cursor;
        apk_status_t status = parse_central_record(archive, cursor, &candidate, &next_cursor);
        if (status != APK_STATUS_OK) return status;
        cursor = next_cursor;
        if (candidate.name_size == name_size && memcmp(candidate.name, name, name_size) == 0) {
            if (found) return APK_STATUS_DUPLICATE_ENTRY;
            candidate.index = i;
            match = candidate;
            found = true;
        }
    }
    if (cursor != archive->central_directory_offset + archive->central_directory_size) {
        return APK_STATUS_BAD_CENTRAL_DIRECTORY;
    }
    if (!found) return APK_STATUS_ENTRY_NOT_FOUND;
    *entry = match;
    return APK_STATUS_OK;
}

apk_status_t apk_extract_entry(const apk_archive_t* archive, const apk_entry_t* entry,
                               uint8_t* output, size_t output_capacity,
                               size_t* output_size) {
    if (!archive_view_is_valid(archive) || !entry || !output_size ||
        buffers_overlap(archive->bytes, archive->size, entry, sizeof(*entry)) ||
        buffers_overlap(archive, sizeof(*archive), entry, sizeof(*entry)) ||
        buffers_overlap(archive->bytes, archive->size, output, output_capacity) ||
        buffers_overlap(archive->bytes, archive->size, output_size, sizeof(*output_size)) ||
        buffers_overlap(archive, sizeof(*archive), output, output_capacity) ||
        buffers_overlap(archive, sizeof(*archive), output_size, sizeof(*output_size)) ||
        buffers_overlap(entry, sizeof(*entry), output, output_capacity) ||
        buffers_overlap(entry, sizeof(*entry), output_size, sizeof(*output_size)) ||
        buffers_overlap(output, output_capacity, output_size, sizeof(*output_size))) {
        return APK_STATUS_INVALID_ARGUMENT;
    }
    *output_size = 0;

    if (entry->index >= archive->entry_count) return APK_STATUS_INVALID_ARGUMENT;
    apk_entry_t trusted_entry;
    apk_status_t status = get_entry_from_index(archive, entry->index, &trusted_entry);
    if (status != APK_STATUS_OK) return status;
    if (!output && (output_capacity != 0 || trusted_entry.uncompressed_size != 0)) {
        return APK_STATUS_INVALID_ARGUMENT;
    }
    if (output_capacity < trusted_entry.uncompressed_size) return APK_STATUS_BUFFER_TOO_SMALL;

    const uint8_t* compressed = archive->bytes + trusted_entry.data_offset;
    if (trusted_entry.method == ZIP_METHOD_STORED) {
        if (apk_crc32(compressed, trusted_entry.uncompressed_size) != trusted_entry.crc32) {
            return APK_STATUS_BAD_CRC;
        }
        if (trusted_entry.uncompressed_size != 0) {
            memcpy(output, compressed, trusted_entry.uncompressed_size);
        }
        *output_size = trusted_entry.uncompressed_size;
        return APK_STATUS_OK;
    }

    unsigned char* inflated = NULL;
    size_t inflated_size = 0;
    LodePNGDecompressSettings settings;
    lodepng_decompress_settings_init(&settings);
    settings.max_output_size = trusted_entry.uncompressed_size != 0
        ? trusted_entry.uncompressed_size : 1U;
    unsigned inflate_error = lodepng_inflate(&inflated, &inflated_size, compressed,
                                               trusted_entry.compressed_size, &settings);
    if (inflate_error != 0) {
        free(inflated);
        return APK_STATUS_BAD_DEFLATE;
    }
    if (inflated_size != trusted_entry.uncompressed_size) {
        free(inflated);
        return APK_STATUS_BAD_DEFLATE;
    }
    if (apk_crc32(inflated, inflated_size) != trusted_entry.crc32) {
        free(inflated);
        return APK_STATUS_BAD_CRC;
    }
    if (inflated_size != 0) memcpy(output, inflated, inflated_size);
    free(inflated);
    *output_size = inflated_size;
    return APK_STATUS_OK;
}

/* ----------------------- Android binary XML parser ----------------------- */

typedef struct axml_string_pool {
    const uint8_t* chunk;
    const uint8_t* offsets;
    const uint8_t* string_bytes;
    size_t string_bytes_size;
    uint32_t string_count;
    uint32_t flags;
} axml_string_pool_t;

typedef struct axml_attribute_list {
    const uint8_t* bytes;
    uint32_t count;
    uint32_t first_attribute_offset;
    uint16_t attribute_size;
} axml_attribute_list_t;

typedef struct axml_parser_state {
    axml_string_pool_t strings;
    uint32_t element_names[APK_MAX_XML_DEPTH];
    uint32_t depth;
    int32_t activity_depth;
    int32_t filter_depth;
    apk_text_view_t activity_name;
    bool activity_valid;
    bool activity_has_launcher_filter;
    bool filter_has_main_action;
    bool filter_has_launcher_category;
    bool root_seen;
    bool root_closed;
} axml_parser_state_t;

static bool utf8_measure(const uint8_t* text, size_t length, uint32_t* utf16_units) {
    size_t i = 0;
    uint32_t units = 0;
    while (i < length) {
        uint8_t first = text[i];
        uint32_t codepoint;
        size_t bytes;
        if (first < 0x80U) {
            if (first == 0) return false;
            codepoint = first;
            bytes = 1U;
        } else if (first >= 0xC2U && first <= 0xDFU) {
            if (length - i < 2U || (text[i + 1U] & 0xC0U) != 0x80U) return false;
            codepoint = ((uint32_t)(first & 0x1FU) << 6) | (text[i + 1U] & 0x3FU);
            bytes = 2U;
        } else if (first >= 0xE0U && first <= 0xEFU) {
            if (length - i < 3U || (text[i + 1U] & 0xC0U) != 0x80U ||
                (text[i + 2U] & 0xC0U) != 0x80U) return false;
            codepoint = ((uint32_t)(first & 0x0FU) << 12) |
                ((uint32_t)(text[i + 1U] & 0x3FU) << 6) | (text[i + 2U] & 0x3FU);
            if (codepoint < 0x800U || (codepoint >= 0xD800U && codepoint <= 0xDFFFU)) {
                return false;
            }
            bytes = 3U;
        } else if (first >= 0xF0U && first <= 0xF4U) {
            if (length - i < 4U || (text[i + 1U] & 0xC0U) != 0x80U ||
                (text[i + 2U] & 0xC0U) != 0x80U ||
                (text[i + 3U] & 0xC0U) != 0x80U) return false;
            codepoint = ((uint32_t)(first & 0x07U) << 18) |
                ((uint32_t)(text[i + 1U] & 0x3FU) << 12) |
                ((uint32_t)(text[i + 2U] & 0x3FU) << 6) | (text[i + 3U] & 0x3FU);
            if (codepoint < 0x10000U || codepoint > 0x10FFFFU) return false;
            bytes = 4U;
        } else {
            return false;
        }
        units += codepoint > 0xFFFFU ? 2U : 1U;
        if (units > 0x7FFFU) return false;
        i += bytes;
    }
    *utf16_units = units;
    return true;
}

static bool read_length8(const uint8_t** cursor, const uint8_t* end, uint32_t* value) {
    if (*cursor >= end) return false;
    uint8_t first = *(*cursor)++;
    if ((first & 0x80U) == 0) {
        *value = first;
        return true;
    }
    if (*cursor >= end) return false;
    *value = ((uint32_t)(first & 0x7FU) << 8) | *(*cursor)++;
    return true;
}

static apk_status_t get_pool_string(const axml_string_pool_t* pool, uint32_t index,
                                    apk_text_view_t* view) {
    if (index >= pool->string_count) return APK_STATUS_BAD_MANIFEST;
    uint32_t string_offset = read_le32(pool->offsets + (size_t)index * 4U);
    if (string_offset >= pool->string_bytes_size) return APK_STATUS_BAD_MANIFEST;
    const uint8_t* cursor = pool->string_bytes + string_offset;
    const uint8_t* end = pool->string_bytes + pool->string_bytes_size;
    uint32_t utf16_size;
    uint32_t byte_size;
    if (!read_length8(&cursor, end, &utf16_size) ||
        !read_length8(&cursor, end, &byte_size) ||
        !range_is_valid((size_t)(end - cursor), 0, (uint64_t)byte_size + 1U) ||
        cursor[byte_size] != 0) {
        return APK_STATUS_BAD_MANIFEST;
    }
    uint32_t measured_utf16_size;
    if (!utf8_measure(cursor, byte_size, &measured_utf16_size) ||
        measured_utf16_size != utf16_size) {
        return APK_STATUS_BAD_MANIFEST;
    }
    view->data = (const char*)cursor;
    view->size = byte_size;
    return APK_STATUS_OK;
}

static apk_status_t parse_string_pool(const uint8_t* chunk, uint32_t chunk_size,
                                      uint16_t header_size, axml_string_pool_t* pool) {
    if (header_size < 28U || chunk_size < header_size) return APK_STATUS_BAD_MANIFEST;
    uint32_t string_count = read_le32(chunk + 8U);
    uint32_t style_count = read_le32(chunk + 12U);
    uint32_t flags = read_le32(chunk + 16U);
    uint32_t strings_start = read_le32(chunk + 20U);
    uint32_t styles_start = read_le32(chunk + 24U);
    uint64_t offsets_size = ((uint64_t)string_count + style_count) * 4U;
    if (string_count > APK_MAX_MANIFEST_STRINGS || style_count > APK_MAX_MANIFEST_STRINGS ||
        offsets_size > chunk_size - header_size ||
        strings_start < (uint64_t)header_size + offsets_size || strings_start > chunk_size ||
        (styles_start != 0 && (styles_start < strings_start || styles_start > chunk_size))) {
        return APK_STATUS_BAD_MANIFEST;
    }
    if ((flags & AXML_UTF8_FLAG) == 0) return APK_STATUS_UNSUPPORTED_MANIFEST;

    pool->chunk = chunk;
    pool->offsets = chunk + header_size;
    pool->string_bytes = chunk + strings_start;
    pool->string_bytes_size = (styles_start == 0 ? chunk_size : styles_start) - strings_start;
    pool->string_count = string_count;
    pool->flags = flags;

    for (uint32_t i = 0; i < string_count; ++i) {
        apk_text_view_t ignored;
        apk_status_t status = get_pool_string(pool, i, &ignored);
        if (status != APK_STATUS_OK) return status;
    }
    return APK_STATUS_OK;
}

static apk_status_t parse_start_element(const uint8_t* chunk, uint32_t chunk_size,
                                       uint16_t header_size, const axml_string_pool_t* pool,
                                       uint32_t* namespace_index, uint32_t* name_index,
                                       axml_attribute_list_t* attributes) {
    if (header_size < 16U || chunk_size < 36U || header_size > chunk_size) {
        return APK_STATUS_BAD_MANIFEST;
    }
    *namespace_index = read_le32(chunk + 16U);
    *name_index = read_le32(chunk + 20U);
    uint16_t attribute_start = read_le16(chunk + 24U);
    uint16_t attribute_size = read_le16(chunk + 26U);
    uint16_t attribute_count = read_le16(chunk + 28U);
    uint64_t first_attribute = 16U + attribute_start;
    uint64_t attributes_bytes = (uint64_t)attribute_size * attribute_count;

    if (attribute_start < 20U || attribute_size < 20U || attribute_count > 256U ||
        first_attribute < header_size || first_attribute > chunk_size ||
        attributes_bytes > chunk_size - first_attribute ||
        *name_index >= pool->string_count ||
        (*namespace_index != AXML_NO_INDEX && *namespace_index >= pool->string_count)) {
        return APK_STATUS_BAD_MANIFEST;
    }
    if (read_le32(chunk + 12U) != AXML_NO_INDEX &&
        read_le32(chunk + 12U) >= pool->string_count) {
        return APK_STATUS_BAD_MANIFEST;
    }

    attributes->bytes = chunk + first_attribute;
    attributes->count = attribute_count;
    attributes->first_attribute_offset = (uint32_t)first_attribute;
    attributes->attribute_size = attribute_size;

    for (uint32_t i = 0; i < attributes->count; ++i) {
        const uint8_t* attribute = attributes->bytes + (size_t)i * attribute_size;
        uint32_t ns = read_le32(attribute);
        uint32_t name = read_le32(attribute + 4U);
        uint32_t raw_value = read_le32(attribute + 8U);
        uint16_t value_size = read_le16(attribute + 12U);
        uint8_t data_type = attribute[15U];
        uint32_t data = read_le32(attribute + 16U);
        if (name >= pool->string_count || (ns != AXML_NO_INDEX && ns >= pool->string_count) ||
            value_size < 8U || attribute[14U] != 0 ||
            (raw_value != AXML_NO_INDEX && raw_value >= pool->string_count) ||
            (data_type == AXML_TYPE_STRING && data >= pool->string_count)) {
            return APK_STATUS_BAD_MANIFEST;
        }
    }
    return APK_STATUS_OK;
}

typedef enum attr_lookup_status {
    ATTR_LOOKUP_OK,
    ATTR_LOOKUP_BAD,
    ATTR_LOOKUP_UNSUPPORTED
} attr_lookup_status_t;

static attr_lookup_status_t find_string_attribute(const axml_attribute_list_t* attributes,
                                                  const axml_string_pool_t* pool,
                                                  const char* wanted_name,
                                                  bool require_android_namespace,
                                                  bool require_no_namespace,
                                                  bool* found,
                                                  apk_text_view_t* value) {
    *found = false;
    for (uint32_t i = 0; i < attributes->count; ++i) {
        const uint8_t* attribute = attributes->bytes + (size_t)i * attributes->attribute_size;
        uint32_t namespace_index = read_le32(attribute);
        uint32_t name_index = read_le32(attribute + 4U);
        uint32_t raw_value_index = read_le32(attribute + 8U);
        uint8_t data_type = attribute[15U];
        uint32_t data_index = read_le32(attribute + 16U);
        apk_text_view_t attribute_name;
        if (get_pool_string(pool, name_index, &attribute_name) != APK_STATUS_OK) {
            return ATTR_LOOKUP_BAD;
        }
        if (!text_view_equals(attribute_name, wanted_name)) continue;

        bool namespace_matches = false;
        if (require_no_namespace) {
            namespace_matches = namespace_index == AXML_NO_INDEX;
        } else if (require_android_namespace && namespace_index != AXML_NO_INDEX) {
            apk_text_view_t namespace_name;
            if (get_pool_string(pool, namespace_index, &namespace_name) != APK_STATUS_OK) {
                return ATTR_LOOKUP_BAD;
            }
            namespace_matches = text_view_equals(namespace_name, k_android_namespace);
        } else {
            namespace_matches = true;
        }
        if (!namespace_matches) continue;
        if (*found) return ATTR_LOOKUP_BAD;

        if (data_type != AXML_TYPE_STRING) return ATTR_LOOKUP_UNSUPPORTED;
        apk_text_view_t typed_value;
        if (get_pool_string(pool, data_index, &typed_value) != APK_STATUS_OK) {
            return ATTR_LOOKUP_BAD;
        }
        if (raw_value_index != AXML_NO_INDEX) {
            apk_text_view_t raw_value;
            if (get_pool_string(pool, raw_value_index, &raw_value) != APK_STATUS_OK ||
                raw_value.size != typed_value.size ||
                memcmp(raw_value.data, typed_value.data, raw_value.size) != 0) {
                return ATTR_LOOKUP_BAD;
            }
        }
        *value = typed_value;
        *found = true;
    }
    return ATTR_LOOKUP_OK;
}

static bool is_permission_element(apk_text_view_t name) {
    static const char prefix[] = "uses-permission";
    return name.size >= sizeof(prefix) - 1U &&
        memcmp(name.data, prefix, sizeof(prefix) - 1U) == 0 &&
        (name.size == sizeof(prefix) - 1U || name.data[sizeof(prefix) - 1U] == '-');
}

static bool valid_package_name(apk_text_view_t package_name) {
    if (!package_name.data || package_name.size == 0 ||
        package_name.size >= APK_PACKAGE_NAME_BYTES) return false;
    bool segment_start = true;
    for (uint32_t i = 0; i < package_name.size; ++i) {
        uint8_t ch = (uint8_t)package_name.data[i];
        if (ch == '.') {
            if (segment_start) return false;
            segment_start = true;
        } else {
            bool alpha = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
            bool digit = ch >= '0' && ch <= '9';
            if (segment_start ? !alpha : !(alpha || digit || ch == '_')) return false;
            segment_start = false;
        }
    }
    return !segment_start;
}

static bool safe_class_name(apk_text_view_t name) {
    if (!name.data || name.size == 0) return false;
    for (uint32_t i = 0; i < name.size; ++i) {
        uint8_t ch = (uint8_t)name.data[i];
        if (ch < 0x20U || ch == 0x7FU || ch == '/' || ch == '\\' || ch == ':') return false;
    }
    return true;
}

static apk_status_t resolve_activity_name(const apk_manifest_info_t* info,
                                          apk_text_view_t raw_name,
                                          char output[APK_ACTIVITY_NAME_BYTES]) {
    if (!safe_class_name(raw_name)) return APK_STATUS_BAD_MANIFEST;
    size_t package_size = strlen(info->package_name);
    size_t output_size;
    if (raw_name.data[0] == '.') {
        output_size = package_size + raw_name.size;
        if (output_size >= APK_ACTIVITY_NAME_BYTES) return APK_STATUS_TOO_LARGE;
        memcpy(output, info->package_name, package_size);
        memcpy(output + package_size, raw_name.data, raw_name.size);
    } else if (memchr(raw_name.data, '.', raw_name.size) != NULL) {
        output_size = raw_name.size;
        if (output_size >= APK_ACTIVITY_NAME_BYTES) return APK_STATUS_TOO_LARGE;
        memcpy(output, raw_name.data, output_size);
    } else {
        output_size = package_size + 1U + raw_name.size;
        if (output_size >= APK_ACTIVITY_NAME_BYTES) return APK_STATUS_TOO_LARGE;
        memcpy(output, info->package_name, package_size);
        output[package_size] = '.';
        memcpy(output + package_size + 1U, raw_name.data, raw_name.size);
    }
    output[output_size] = '\0';
    return APK_STATUS_OK;
}

static apk_status_t get_android_name_attribute(const axml_attribute_list_t* attributes,
                                               const axml_string_pool_t* pool,
                                               bool* found, apk_text_view_t* value) {
    attr_lookup_status_t result = find_string_attribute(attributes, pool, "name", true,
                                                         false, found, value);
    if (result == ATTR_LOOKUP_BAD) return APK_STATUS_BAD_MANIFEST;
    if (result == ATTR_LOOKUP_UNSUPPORTED) return APK_STATUS_UNSUPPORTED_MANIFEST;
    return APK_STATUS_OK;
}

apk_status_t apk_parse_binary_manifest(const uint8_t* xml, size_t xml_size,
                                       apk_manifest_info_t* info) {
    apk_manifest_info_t parsed;
    axml_parser_state_t state;
    bool have_string_pool = false;
    size_t position;

    if (!xml || !info) return APK_STATUS_INVALID_ARGUMENT;
    if (buffers_overlap(xml, xml_size, info, sizeof(*info))) return APK_STATUS_INVALID_ARGUMENT;
    memset(info, 0, sizeof(*info));
    if (xml_size < 8U) return APK_STATUS_BAD_MANIFEST;
    if (xml_size > APK_MAX_MANIFEST_BYTES) return APK_STATUS_TOO_LARGE;
    memset(&parsed, 0, sizeof(parsed));
    memset(&state, 0, sizeof(state));
    state.activity_depth = -1;
    state.filter_depth = -1;

    if (read_le16(xml) != 0x0003U) return APK_STATUS_BAD_MANIFEST;
    uint16_t document_header_size = read_le16(xml + 2U);
    uint32_t document_size = read_le32(xml + 4U);
    if (document_header_size < 8U || document_size != xml_size || document_header_size > document_size) {
        return APK_STATUS_BAD_MANIFEST;
    }

    position = document_header_size;
    while (position < document_size) {
        if (!range_is_valid(document_size, position, 8U)) return APK_STATUS_BAD_MANIFEST;
        const uint8_t* chunk = xml + position;
        uint16_t type = read_le16(chunk);
        uint16_t header_size = read_le16(chunk + 2U);
        uint32_t chunk_size = read_le32(chunk + 4U);
        if (header_size < 8U || chunk_size < header_size ||
            !range_is_valid(document_size, position, chunk_size)) {
            return APK_STATUS_BAD_MANIFEST;
        }

        if (type == AXML_CHUNK_STRING_POOL) {
            if (have_string_pool || state.depth != 0 || state.root_seen) {
                return APK_STATUS_BAD_MANIFEST;
            }
            apk_status_t status = parse_string_pool(chunk, chunk_size, header_size, &state.strings);
            if (status != APK_STATUS_OK) return status;
            have_string_pool = true;
        } else if (type == AXML_CHUNK_START_ELEMENT) {
            if (!have_string_pool || state.root_closed || state.depth >= APK_MAX_XML_DEPTH) {
                return APK_STATUS_BAD_MANIFEST;
            }
            uint32_t namespace_index;
            uint32_t name_index;
            axml_attribute_list_t attributes;
            apk_status_t status = parse_start_element(chunk, chunk_size, header_size,
                                                       &state.strings, &namespace_index,
                                                       &name_index, &attributes);
            if (status != APK_STATUS_OK) return status;
            if (namespace_index != AXML_NO_INDEX) return APK_STATUS_UNSUPPORTED_MANIFEST;
            apk_text_view_t element_name;
            if (get_pool_string(&state.strings, name_index, &element_name) != APK_STATUS_OK) {
                return APK_STATUS_BAD_MANIFEST;
            }

            apk_text_view_t parent_name = {0};
            if (state.depth != 0 &&
                get_pool_string(&state.strings, state.element_names[state.depth - 1U],
                                &parent_name) != APK_STATUS_OK) {
                return APK_STATUS_BAD_MANIFEST;
            }

            if (state.depth == 0) {
                if (state.root_seen || !text_view_equals(element_name, "manifest")) {
                    return APK_STATUS_BAD_MANIFEST;
                }
                bool package_found;
                apk_text_view_t package_name;
                attr_lookup_status_t package_result = find_string_attribute(
                    &attributes, &state.strings, "package", false, true,
                    &package_found, &package_name);
                if (package_result == ATTR_LOOKUP_BAD) return APK_STATUS_BAD_MANIFEST;
                if (package_result == ATTR_LOOKUP_UNSUPPORTED) {
                    return APK_STATUS_UNSUPPORTED_MANIFEST;
                }
                if (!package_found || !valid_package_name(package_name)) {
                    return APK_STATUS_BAD_MANIFEST;
                }
                memcpy(parsed.package_name, package_name.data, package_name.size);
                parsed.package_name[package_name.size] = '\0';
                state.root_seen = true;
            }

            if (state.depth == 1U && text_view_equals(parent_name, "manifest") &&
                is_permission_element(element_name)) {
                bool name_found;
                apk_text_view_t permission_name;
                status = get_android_name_attribute(&attributes, &state.strings,
                                                    &name_found, &permission_name);
                if (status != APK_STATUS_OK || !name_found || permission_name.size == 0) {
                    return status == APK_STATUS_OK ? APK_STATUS_BAD_MANIFEST : status;
                }
                bool duplicate = false;
                for (uint16_t i = 0; i < parsed.permission_count; ++i) {
                    apk_text_view_t prior = parsed.permissions[i];
                    if (prior.size == permission_name.size &&
                        memcmp(prior.data, permission_name.data, prior.size) == 0) {
                        duplicate = true;
                        break;
                    }
                }
                if (!duplicate) {
                    if (parsed.permission_count >= APK_MAX_MANIFEST_PERMISSIONS) {
                        return APK_STATUS_TOO_MANY_PERMISSIONS;
                    }
                    parsed.permissions[parsed.permission_count++] = permission_name;
                }
            }

            if (state.depth == 2U && text_view_equals(parent_name, "application") &&
                (text_view_equals(element_name, "activity") ||
                 text_view_equals(element_name, "activity-alias"))) {
                if (state.activity_depth >= 0) return APK_STATUS_BAD_MANIFEST;
                bool name_found;
                status = get_android_name_attribute(&attributes, &state.strings,
                                                    &name_found, &state.activity_name);
                if (status != APK_STATUS_OK) return status;
                state.activity_depth = (int32_t)state.depth;
                state.activity_valid = name_found && state.activity_name.size != 0;
                state.activity_has_launcher_filter = false;
                state.filter_depth = -1;
            }

            if (state.activity_depth >= 0 &&
                state.depth == (uint32_t)state.activity_depth + 1U &&
                (text_view_equals(parent_name, "activity") ||
                 text_view_equals(parent_name, "activity-alias"))) {
                if (text_view_equals(element_name, "intent-filter")) {
                    if (state.filter_depth >= 0) return APK_STATUS_BAD_MANIFEST;
                    state.filter_depth = (int32_t)state.depth;
                    state.filter_has_main_action = false;
                    state.filter_has_launcher_category = false;
                }
            }

            if (state.filter_depth >= 0 && state.depth == (uint32_t)state.filter_depth + 1U &&
                (text_view_equals(parent_name, "intent-filter"))) {
                if (text_view_equals(element_name, "action") ||
                    text_view_equals(element_name, "category")) {
                    bool name_found;
                    apk_text_view_t item_name;
                    status = get_android_name_attribute(&attributes, &state.strings,
                                                        &name_found, &item_name);
                    if (status != APK_STATUS_OK) return status;
                    if (name_found && text_view_equals(item_name, "android.intent.action.MAIN") &&
                        text_view_equals(element_name, "action")) {
                        state.filter_has_main_action = true;
                    }
                    if (name_found && text_view_equals(item_name,
                                                       "android.intent.category.LAUNCHER") &&
                        text_view_equals(element_name, "category")) {
                        state.filter_has_launcher_category = true;
                    }
                }
            }

            state.element_names[state.depth++] = name_index;
        } else if (type == AXML_CHUNK_END_ELEMENT) {
            if (!have_string_pool || header_size < 16U || chunk_size < 24U || state.depth == 0) {
                return APK_STATUS_BAD_MANIFEST;
            }
            uint32_t namespace_index = read_le32(chunk + 16U);
            uint32_t name_index = read_le32(chunk + 20U);
            if (name_index >= state.strings.string_count || namespace_index != AXML_NO_INDEX) {
                return namespace_index == AXML_NO_INDEX
                    ? APK_STATUS_BAD_MANIFEST : APK_STATUS_UNSUPPORTED_MANIFEST;
            }
            apk_text_view_t end_name;
            apk_text_view_t start_name;
            if (get_pool_string(&state.strings, name_index, &end_name) != APK_STATUS_OK ||
                get_pool_string(&state.strings, state.element_names[state.depth - 1U],
                                &start_name) != APK_STATUS_OK ||
                end_name.size != start_name.size ||
                memcmp(end_name.data, start_name.data, end_name.size) != 0) {
                return APK_STATUS_BAD_MANIFEST;
            }

            uint32_t closing_depth = state.depth - 1U;
            if (state.filter_depth == (int32_t)closing_depth) {
                if (state.filter_has_main_action && state.filter_has_launcher_category) {
                    state.activity_has_launcher_filter = true;
                }
                state.filter_depth = -1;
            }
            if (state.activity_depth == (int32_t)closing_depth) {
                if (state.filter_depth >= 0) return APK_STATUS_BAD_MANIFEST;
                if (state.activity_valid && state.activity_has_launcher_filter &&
                    parsed.launcher_activity[0] == '\0') {
                    apk_status_t activity_status = resolve_activity_name(
                        &parsed, state.activity_name, parsed.launcher_activity);
                    if (activity_status != APK_STATUS_OK) return activity_status;
                }
                state.activity_depth = -1;
                state.activity_valid = false;
                state.activity_has_launcher_filter = false;
            }
            --state.depth;
            if (state.depth == 0) state.root_closed = true;
        } else if (type == AXML_CHUNK_START_NAMESPACE || type == AXML_CHUNK_END_NAMESPACE) {
            if (!have_string_pool || header_size < 16U || chunk_size < 24U) {
                return APK_STATUS_BAD_MANIFEST;
            }
            uint32_t prefix = read_le32(chunk + 16U);
            uint32_t uri = read_le32(chunk + 20U);
            if ((prefix != AXML_NO_INDEX && prefix >= state.strings.string_count) ||
                (uri != AXML_NO_INDEX && uri >= state.strings.string_count)) {
                return APK_STATUS_BAD_MANIFEST;
            }
        } else if (type == AXML_CHUNK_RESOURCE_MAP) {
            if (!have_string_pool || ((chunk_size - header_size) & 3U) != 0) {
                return APK_STATUS_BAD_MANIFEST;
            }
        } else if (type == AXML_CHUNK_CDATA) {
            if (!have_string_pool || header_size < 16U || chunk_size < 28U || state.depth == 0) {
                return APK_STATUS_BAD_MANIFEST;
            }
            uint32_t text_index = read_le32(chunk + 16U);
            if (text_index >= state.strings.string_count || read_le16(chunk + 20U) < 8U ||
                chunk[22U] != 0 ||
                (chunk[23U] == AXML_TYPE_STRING && read_le32(chunk + 24U) >= state.strings.string_count)) {
                return APK_STATUS_BAD_MANIFEST;
            }
        } else {
            return APK_STATUS_UNSUPPORTED_MANIFEST;
        }
        position += chunk_size;
    }

    if (!have_string_pool || !state.root_seen || !state.root_closed || state.depth != 0 ||
        parsed.package_name[0] == '\0') {
        return APK_STATUS_BAD_MANIFEST;
    }
    *info = parsed;
    return APK_STATUS_OK;
}

apk_status_t apk_read_manifest(const apk_archive_t* archive, uint8_t* scratch,
                               size_t scratch_capacity, apk_manifest_info_t* info) {
    static const char manifest_path[] = "AndroidManifest.xml";
    if (!archive_view_is_valid(archive) || !info ||
        buffers_overlap(archive->bytes, archive->size, info, sizeof(*info)) ||
        buffers_overlap(info, sizeof(*info), scratch, scratch_capacity)) {
        return APK_STATUS_INVALID_ARGUMENT;
    }
    memset(info, 0, sizeof(*info));

    apk_entry_t entry;
    apk_status_t status = apk_find_entry(archive, manifest_path,
                                         sizeof(manifest_path) - 1U, &entry);
    if (status == APK_STATUS_ENTRY_NOT_FOUND) return APK_STATUS_MISSING_MANIFEST;
    if (status != APK_STATUS_OK) return status;
    if (entry.uncompressed_size > APK_MAX_MANIFEST_BYTES) return APK_STATUS_TOO_LARGE;
    if (scratch_capacity < entry.uncompressed_size ||
        (!scratch && entry.uncompressed_size != 0)) {
        return APK_STATUS_BUFFER_TOO_SMALL;
    }

    size_t manifest_size = 0;
    status = apk_extract_entry(archive, &entry, scratch, scratch_capacity, &manifest_size);
    if (status != APK_STATUS_OK) return status;
    return apk_parse_binary_manifest(scratch, manifest_size, info);
}
