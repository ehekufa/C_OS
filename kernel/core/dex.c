#include "dex.h"
#include "string.h"
#include "mbedtls/sha1.h"

#define DEX_MAP_HEADER_ITEM                 0x0000U
#define DEX_MAP_STRING_ID_ITEM              0x0001U
#define DEX_MAP_TYPE_ID_ITEM                0x0002U
#define DEX_MAP_PROTO_ID_ITEM               0x0003U
#define DEX_MAP_FIELD_ID_ITEM               0x0004U
#define DEX_MAP_METHOD_ID_ITEM              0x0005U
#define DEX_MAP_CLASS_DEF_ITEM              0x0006U
#define DEX_MAP_CALL_SITE_ID_ITEM           0x0007U
#define DEX_MAP_METHOD_HANDLE_ITEM          0x0008U
#define DEX_MAP_MAP_LIST                   0x1000U
#define DEX_MAP_TYPE_LIST                  0x1001U
#define DEX_MAP_ANNOTATION_SET_REF_LIST    0x1002U
#define DEX_MAP_ANNOTATION_SET_ITEM        0x1003U
#define DEX_MAP_CLASS_DATA_ITEM            0x2000U
#define DEX_MAP_CODE_ITEM                  0x2001U
#define DEX_MAP_STRING_DATA_ITEM           0x2002U
#define DEX_MAP_DEBUG_INFO_ITEM            0x2003U
#define DEX_MAP_ANNOTATION_ITEM            0x2004U
#define DEX_MAP_ENCODED_ARRAY_ITEM         0x2005U
#define DEX_MAP_ANNOTATIONS_DIRECTORY_ITEM 0x2006U
#define DEX_ENDIAN_TAG                     0x12345678U
#define DEX_ADLER_MOD                      65521U

static uint16_t read_le16(const uint8_t* bytes) {
    return (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
}

static uint32_t read_le32(const uint8_t* bytes) {
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
        ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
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
    return left_start < right_start + right_size && right_start < left_start + left_size;
}

static uint32_t adler32(const uint8_t* bytes, size_t size) {
    uint32_t a = 1U;
    uint32_t b = 0U;
    while (size != 0) {
        size_t block = size > 5552U ? 5552U : size;
        for (size_t i = 0; i < block; ++i) {
            a += bytes[i];
            b += a;
        }
        a %= DEX_ADLER_MOD;
        b %= DEX_ADLER_MOD;
        bytes += block;
        size -= block;
    }
    return (b << 16) | a;
}

typedef struct dex_map_item {
    uint16_t type;
    uint32_t size;
    uint32_t offset;
} dex_map_item_t;

typedef struct dex_map_view {
    dex_map_item_t items[DEX_MAX_MAP_ITEMS];
    uint32_t count;
    uint32_t string_data_off;
    uint32_t string_data_end;
    uint32_t type_list_off;
    uint32_t type_list_end;
    uint32_t class_data_off;
    uint32_t class_data_end;
    uint32_t annotations_directory_off;
    uint32_t annotations_directory_end;
    uint32_t encoded_array_off;
    uint32_t encoded_array_end;
} dex_map_view_t;

typedef struct dex_header_fields {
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
} dex_header_fields_t;

static uint32_t map_minimum_item_size(uint16_t type) {
    switch (type) {
        case DEX_MAP_HEADER_ITEM: return DEX_HEADER_SIZE;
        case DEX_MAP_STRING_ID_ITEM: return 4U;
        case DEX_MAP_TYPE_ID_ITEM: return 4U;
        case DEX_MAP_PROTO_ID_ITEM: return 12U;
        case DEX_MAP_FIELD_ID_ITEM: return 8U;
        case DEX_MAP_METHOD_ID_ITEM: return 8U;
        case DEX_MAP_CLASS_DEF_ITEM: return 32U;
        case DEX_MAP_CALL_SITE_ID_ITEM: return 4U;
        case DEX_MAP_METHOD_HANDLE_ITEM: return 8U;
        case DEX_MAP_TYPE_LIST: return 4U;
        case DEX_MAP_ANNOTATION_SET_REF_LIST: return 4U;
        case DEX_MAP_ANNOTATION_SET_ITEM: return 4U;
        case DEX_MAP_CLASS_DATA_ITEM: return 4U;
        case DEX_MAP_CODE_ITEM: return 16U;
        case DEX_MAP_STRING_DATA_ITEM: return 2U;
        case DEX_MAP_DEBUG_INFO_ITEM: return 1U;
        case DEX_MAP_ANNOTATION_ITEM: return 1U;
        case DEX_MAP_ENCODED_ARRAY_ITEM: return 1U;
        case DEX_MAP_ANNOTATIONS_DIRECTORY_ITEM: return 16U;
        default: return 0U;
    }
}

static bool map_item_requires_alignment(uint16_t type) {
    switch (type) {
        case DEX_MAP_HEADER_ITEM:
        case DEX_MAP_STRING_ID_ITEM:
        case DEX_MAP_TYPE_ID_ITEM:
        case DEX_MAP_PROTO_ID_ITEM:
        case DEX_MAP_FIELD_ID_ITEM:
        case DEX_MAP_METHOD_ID_ITEM:
        case DEX_MAP_CLASS_DEF_ITEM:
        case DEX_MAP_CALL_SITE_ID_ITEM:
        case DEX_MAP_METHOD_HANDLE_ITEM:
        case DEX_MAP_MAP_LIST:
        case DEX_MAP_TYPE_LIST:
        case DEX_MAP_ANNOTATION_SET_REF_LIST:
        case DEX_MAP_ANNOTATION_SET_ITEM:
        case DEX_MAP_CODE_ITEM:
        case DEX_MAP_ANNOTATIONS_DIRECTORY_ITEM:
            return true;
        default:
            return false;
    }
}

static const dex_map_item_t* find_map_item(const dex_map_item_t* items, uint32_t count,
                                           uint16_t type) {
    for (uint32_t i = 0; i < count; ++i) {
        if (items[i].type == type) return &items[i];
    }
    return NULL;
}

static bool map_type_is_known(uint16_t type) {
    return map_minimum_item_size(type) != 0U || type == DEX_MAP_MAP_LIST;
}

static dex_status_t match_id_map(const dex_map_item_t* items, uint32_t item_count,
                                 uint16_t map_type, uint32_t count, uint32_t offset) {
    const dex_map_item_t* item = find_map_item(items, item_count, map_type);
    if (count == 0) {
        return offset == 0 && item == NULL ? DEX_STATUS_OK : DEX_STATUS_BAD_MAP;
    }
    if (offset == 0 || !item || item->size != count || item->offset != offset) {
        return DEX_STATUS_BAD_MAP;
    }
    return DEX_STATUS_OK;
}

static dex_status_t validate_map(const uint8_t* bytes, uint32_t file_size,
                                 uint32_t map_off, uint32_t data_off,
                                 uint32_t dex_version,
                                 const dex_header_fields_t* fields,
                                 dex_map_view_t* map) {
    if ((map_off & 3U) != 0 || map_off < data_off ||
        !range_is_valid(file_size, map_off, 4U)) {
        return DEX_STATUS_BAD_MAP;
    }
    uint32_t count = read_le32(bytes + map_off);
    uint64_t map_bytes = 4U + (uint64_t)count * 12U;
    if (count == 0 || count > DEX_MAX_MAP_ITEMS ||
        !range_is_valid(file_size, map_off, map_bytes)) {
        return DEX_STATUS_BAD_MAP;
    }

    memset(map, 0, sizeof(*map));
    map->count = count;
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t* raw = bytes + map_off + 4U + (size_t)i * 12U;
        dex_map_item_t* item = &map->items[i];
        item->type = read_le16(raw);
        if (read_le16(raw + 2U) != 0U) return DEX_STATUS_BAD_MAP;
        item->size = read_le32(raw + 4U);
        item->offset = read_le32(raw + 8U);
        if (!map_type_is_known(item->type) || item->size == 0 ||
            item->offset >= file_size ||
            (map_item_requires_alignment(item->type) && (item->offset & 3U) != 0) ||
            (i != 0 && item->offset <= map->items[i - 1U].offset)) {
            return map_type_is_known(item->type)
                ? DEX_STATUS_BAD_MAP : DEX_STATUS_UNSUPPORTED_FEATURE;
        }
        for (uint32_t prior = 0; prior < i; ++prior) {
            if (map->items[prior].type == item->type) return DEX_STATUS_BAD_MAP;
        }
        if (item->type < DEX_MAP_MAP_LIST && item->offset >= data_off) {
            return DEX_STATUS_BAD_MAP;
        }
        if (item->type >= DEX_MAP_MAP_LIST && item->offset < data_off) {
            return DEX_STATUS_BAD_MAP;
        }
        if ((item->type == DEX_MAP_CALL_SITE_ID_ITEM ||
             item->type == DEX_MAP_METHOD_HANDLE_ITEM) && dex_version < 38U) {
            return DEX_STATUS_UNSUPPORTED_FEATURE;
        }
    }

    const dex_map_item_t* header_item = find_map_item(map->items, count,
                                                       DEX_MAP_HEADER_ITEM);
    const dex_map_item_t* map_list_item = find_map_item(map->items, count,
                                                         DEX_MAP_MAP_LIST);
    if (!header_item || header_item->size != 1U || header_item->offset != 0U ||
        !map_list_item || map_list_item->size != 1U || map_list_item->offset != map_off) {
        return DEX_STATUS_BAD_MAP;
    }

    dex_status_t status = match_id_map(map->items, count, DEX_MAP_STRING_ID_ITEM,
                                       fields->string_ids_size, fields->string_ids_off);
    if (status != DEX_STATUS_OK) return status;
    status = match_id_map(map->items, count, DEX_MAP_TYPE_ID_ITEM,
                          fields->type_ids_size, fields->type_ids_off);
    if (status != DEX_STATUS_OK) return status;
    status = match_id_map(map->items, count, DEX_MAP_PROTO_ID_ITEM,
                          fields->proto_ids_size, fields->proto_ids_off);
    if (status != DEX_STATUS_OK) return status;
    status = match_id_map(map->items, count, DEX_MAP_FIELD_ID_ITEM,
                          fields->field_ids_size, fields->field_ids_off);
    if (status != DEX_STATUS_OK) return status;
    status = match_id_map(map->items, count, DEX_MAP_METHOD_ID_ITEM,
                          fields->method_ids_size, fields->method_ids_off);
    if (status != DEX_STATUS_OK) return status;
    status = match_id_map(map->items, count, DEX_MAP_CLASS_DEF_ITEM,
                          fields->class_defs_size, fields->class_defs_off);
    if (status != DEX_STATUS_OK) return status;

    uint32_t first_data_offset = file_size;
    for (uint32_t i = 0; i < count; ++i) {
        const dex_map_item_t* item = &map->items[i];
        uint32_t section_end = i + 1U < count ? map->items[i + 1U].offset : file_size;
        if (item->offset >= section_end) return DEX_STATUS_BAD_MAP;

        uint64_t minimum_size;
        if (item->type == DEX_MAP_MAP_LIST) {
            minimum_size = map_bytes;
        } else {
            uint32_t minimum_item_size = map_minimum_item_size(item->type);
            minimum_size = (uint64_t)item->size * minimum_item_size;
        }
        if (minimum_size > (uint64_t)section_end - item->offset) {
            return DEX_STATUS_BAD_MAP;
        }
        if (item->type >= DEX_MAP_MAP_LIST && item->offset < first_data_offset) {
            first_data_offset = item->offset;
        }
    }
    if (first_data_offset == file_size || first_data_offset < data_off) {
        return DEX_STATUS_BAD_MAP;
    }

    const dex_map_item_t* string_data = find_map_item(map->items, count,
                                                       DEX_MAP_STRING_DATA_ITEM);
    if (string_data) {
        uint32_t index = (uint32_t)(string_data - map->items);
        map->string_data_off = string_data->offset;
        map->string_data_end = index + 1U < count ? map->items[index + 1U].offset : file_size;
    }
    const dex_map_item_t* type_list = find_map_item(map->items, count, DEX_MAP_TYPE_LIST);
    if (type_list) {
        uint32_t index = (uint32_t)(type_list - map->items);
        map->type_list_off = type_list->offset;
        map->type_list_end = index + 1U < count ? map->items[index + 1U].offset : file_size;
    }
    const dex_map_item_t* class_data = find_map_item(map->items, count,
                                                      DEX_MAP_CLASS_DATA_ITEM);
    if (class_data) {
        uint32_t index = (uint32_t)(class_data - map->items);
        map->class_data_off = class_data->offset;
        map->class_data_end = index + 1U < count ? map->items[index + 1U].offset : file_size;
    }
    const dex_map_item_t* annotations_directory = find_map_item(
        map->items, count, DEX_MAP_ANNOTATIONS_DIRECTORY_ITEM);
    if (annotations_directory) {
        uint32_t index = (uint32_t)(annotations_directory - map->items);
        map->annotations_directory_off = annotations_directory->offset;
        map->annotations_directory_end = index + 1U < count
            ? map->items[index + 1U].offset : file_size;
    }
    const dex_map_item_t* encoded_array = find_map_item(map->items, count,
                                                         DEX_MAP_ENCODED_ARRAY_ITEM);
    if (encoded_array) {
        uint32_t index = (uint32_t)(encoded_array - map->items);
        map->encoded_array_off = encoded_array->offset;
        map->encoded_array_end = index + 1U < count ? map->items[index + 1U].offset : file_size;
    }

    if ((fields->string_ids_size != 0) != (string_data != NULL)) {
        return DEX_STATUS_BAD_MAP;
    }
    return DEX_STATUS_OK;
}

static bool offset_is_in_section(uint32_t offset, uint32_t section_start,
                                 uint32_t section_end) {
    return offset != 0 && section_start != 0 && offset >= section_start && offset < section_end;
}

static dex_status_t read_uleb128(const uint8_t** cursor, const uint8_t* end,
                                 uint32_t* value) {
    uint32_t result = 0;
    for (uint32_t i = 0; i < 5U; ++i) {
        if (*cursor >= end) return DEX_STATUS_BAD_STRING;
        uint8_t byte = *(*cursor)++;
        uint32_t payload = byte & 0x7FU;
        if (i == 4U && payload > 0x0FU) return DEX_STATUS_BAD_STRING;
        result |= payload << (i * 7U);
        if ((byte & 0x80U) == 0) {
            if (i != 0 && payload == 0U) return DEX_STATUS_BAD_STRING;
            *value = result;
            return DEX_STATUS_OK;
        }
    }
    return DEX_STATUS_BAD_STRING;
}

static dex_status_t parse_string_data(const dex_file_t* file, uint32_t string_offset,
                                     dex_string_view_t* string_view) {
    if (!offset_is_in_section(string_offset, file->string_data_off,
                              file->string_data_end)) {
        return DEX_STATUS_BAD_SECTION;
    }
    const uint8_t* cursor = file->bytes + string_offset;
    const uint8_t* end = file->bytes + file->string_data_end;
    uint32_t expected_utf16_size;
    dex_status_t status = read_uleb128(&cursor, end, &expected_utf16_size);
    if (status != DEX_STATUS_OK) return status;

    const uint8_t* text = cursor;
    uint32_t utf16_size = 0;
    while (cursor < end && *cursor != 0U) {
        uint8_t first = *cursor++;
        if (first < 0x80U) {
            ++utf16_size;
        } else if (first >= 0xC0U && first <= 0xDFU) {
            if (cursor >= end || (*cursor & 0xC0U) != 0x80U) return DEX_STATUS_BAD_STRING;
            uint8_t second = *cursor++;
            uint32_t code_unit = ((uint32_t)(first & 0x1FU) << 6) | (second & 0x3FU);
            if (code_unit < 0x80U && !(first == 0xC0U && second == 0x80U)) {
                return DEX_STATUS_BAD_STRING;
            }
            ++utf16_size;
        } else if (first >= 0xE0U && first <= 0xEFU) {
            if (end - cursor < 2 || (cursor[0] & 0xC0U) != 0x80U ||
                (cursor[1] & 0xC0U) != 0x80U) {
                return DEX_STATUS_BAD_STRING;
            }
            uint32_t code_unit = ((uint32_t)(first & 0x0FU) << 12) |
                ((uint32_t)(cursor[0] & 0x3FU) << 6) | (cursor[1] & 0x3FU);
            if (code_unit < 0x800U) return DEX_STATUS_BAD_STRING;
            cursor += 2U;
            ++utf16_size;
        } else {
            /* DEX uses modified UTF-8; four-byte UTF-8 sequences are not valid. */
            return DEX_STATUS_BAD_STRING;
        }
        if (utf16_size > expected_utf16_size) return DEX_STATUS_BAD_STRING;
    }
    if (cursor >= end || *cursor != 0U || utf16_size != expected_utf16_size ||
        (uint64_t)(cursor - text) > UINT32_MAX) {
        return DEX_STATUS_BAD_STRING;
    }
    string_view->data = (const char*)text;
    string_view->byte_size = (uint32_t)(cursor - text);
    string_view->utf16_size = utf16_size;
    return DEX_STATUS_OK;
}

static dex_status_t type_descriptor_status(dex_string_view_t descriptor,
                                           bool allow_void) {
    if (!descriptor.data || descriptor.byte_size == 0) return DEX_STATUS_BAD_DESCRIPTOR;
    uint32_t position = 0;
    while (position < descriptor.byte_size && descriptor.data[position] == '[') {
        ++position;
        if (position > 255U) return DEX_STATUS_BAD_DESCRIPTOR;
    }
    if (position >= descriptor.byte_size) return DEX_STATUS_BAD_DESCRIPTOR;

    char kind = descriptor.data[position];
    if (kind == 'V') {
        return allow_void && position == 0U && descriptor.byte_size == 1U
            ? DEX_STATUS_OK : DEX_STATUS_BAD_DESCRIPTOR;
    }
    if (kind == 'Z' || kind == 'B' || kind == 'S' || kind == 'C' || kind == 'I' ||
        kind == 'J' || kind == 'F' || kind == 'D') {
        return position + 1U == descriptor.byte_size
            ? DEX_STATUS_OK : DEX_STATUS_BAD_DESCRIPTOR;
    }
    if (kind != 'L' || descriptor.byte_size < position + 3U ||
        descriptor.data[descriptor.byte_size - 1U] != ';') {
        return DEX_STATUS_BAD_DESCRIPTOR;
    }

    uint32_t component_size = 0;
    for (uint32_t i = position + 1U; i + 1U < descriptor.byte_size; ++i) {
        uint8_t ch = (uint8_t)descriptor.data[i];
        if (ch == '/') {
            if (component_size == 0) return DEX_STATUS_BAD_DESCRIPTOR;
            component_size = 0;
            continue;
        }
        if (ch == 0xC0U && i + 1U < descriptor.byte_size - 1U &&
            (uint8_t)descriptor.data[i + 1U] == 0x80U) {
            return DEX_STATUS_BAD_DESCRIPTOR;
        }
        if (ch < 0x20U || ch == 0x7FU || ch == '.' || ch == ';' || ch == '[' ||
            ch == ']' || ch == '(' || ch == ')' || ch == ':' || ch == '\\') {
            return DEX_STATUS_BAD_DESCRIPTOR;
        }
        ++component_size;
    }
    return component_size != 0 ? DEX_STATUS_OK : DEX_STATUS_BAD_DESCRIPTOR;
}

static bool descriptor_is_class(dex_string_view_t descriptor) {
    return descriptor.byte_size >= 3U && descriptor.data[0] == 'L' &&
        descriptor.data[descriptor.byte_size - 1U] == ';';
}

static dex_status_t validate_type_list_bounds(const dex_file_t* file,
                                              const dex_map_view_t* map,
                                              uint32_t offset) {
    if (offset == 0) return DEX_STATUS_OK;
    if (!offset_is_in_section(offset, map->type_list_off, map->type_list_end) ||
        (offset & 3U) != 0 || !range_is_valid(map->type_list_end, offset, 4U)) {
        return DEX_STATUS_BAD_SECTION;
    }
    uint32_t count = read_le32(file->bytes + offset);
    uint64_t bytes = 4U + (uint64_t)count * 2U + ((count & 1U) ? 2U : 0U);
    if (!range_is_valid(map->type_list_end, offset, bytes)) {
        return DEX_STATUS_BAD_SECTION;
    }
    return DEX_STATUS_OK;
}

static dex_status_t validate_optional_data_offset(uint32_t offset,
                                                  uint32_t section_start,
                                                  uint32_t section_end) {
    if (offset == 0) return DEX_STATUS_OK;
    return offset_is_in_section(offset, section_start, section_end)
        ? DEX_STATUS_OK : DEX_STATUS_BAD_SECTION;
}

static dex_status_t validate_id_tables(const dex_file_t* file,
                                       const dex_map_view_t* map) {
    for (uint32_t i = 0; i < file->string_ids_size; ++i) {
        uint32_t string_offset = read_le32(file->bytes + file->string_ids_off + (size_t)i * 4U);
        if (!offset_is_in_section(string_offset, file->string_data_off,
                                  file->string_data_end)) {
            return DEX_STATUS_BAD_SECTION;
        }
    }

    for (uint32_t i = 0; i < file->type_ids_size; ++i) {
        uint32_t descriptor_index = read_le32(file->bytes + file->type_ids_off + (size_t)i * 4U);
        if (descriptor_index >= file->string_ids_size) return DEX_STATUS_BAD_INDEX;
    }

    for (uint32_t i = 0; i < file->proto_ids_size; ++i) {
        const uint8_t* proto = file->bytes + file->proto_ids_off + (size_t)i * 12U;
        uint32_t shorty_index = read_le32(proto);
        uint32_t return_type_index = read_le32(proto + 4U);
        uint32_t parameters_offset = read_le32(proto + 8U);
        if (shorty_index >= file->string_ids_size || return_type_index >= file->type_ids_size) {
            return DEX_STATUS_BAD_INDEX;
        }
        dex_status_t status = validate_type_list_bounds(file, map, parameters_offset);
        if (status != DEX_STATUS_OK) return status;
    }

    for (uint32_t i = 0; i < file->field_ids_size; ++i) {
        const uint8_t* field = file->bytes + file->field_ids_off + (size_t)i * 8U;
        uint16_t class_index = read_le16(field);
        uint16_t type_index = read_le16(field + 2U);
        uint32_t name_index = read_le32(field + 4U);
        if (class_index >= file->type_ids_size || type_index >= file->type_ids_size ||
            name_index >= file->string_ids_size) {
            return DEX_STATUS_BAD_INDEX;
        }
    }

    for (uint32_t i = 0; i < file->method_ids_size; ++i) {
        const uint8_t* method = file->bytes + file->method_ids_off + (size_t)i * 8U;
        uint16_t class_index = read_le16(method);
        uint16_t proto_index = read_le16(method + 2U);
        uint32_t name_index = read_le32(method + 4U);
        if (class_index >= file->type_ids_size || proto_index >= file->proto_ids_size ||
            name_index >= file->string_ids_size) {
            return DEX_STATUS_BAD_INDEX;
        }
    }

    uint32_t previous_class_index = 0;
    for (uint32_t i = 0; i < file->class_defs_size; ++i) {
        const uint8_t* class_def = file->bytes + file->class_defs_off + (size_t)i * 32U;
        uint32_t class_index = read_le32(class_def);
        uint32_t superclass_index = read_le32(class_def + 8U);
        uint32_t interfaces_offset = read_le32(class_def + 12U);
        uint32_t source_file_index = read_le32(class_def + 16U);
        uint32_t annotations_offset = read_le32(class_def + 20U);
        uint32_t class_data_offset = read_le32(class_def + 24U);
        uint32_t static_values_offset = read_le32(class_def + 28U);
        if (class_index >= file->type_ids_size ||
            (i != 0 && class_index <= previous_class_index) ||
            (superclass_index != DEX_NO_INDEX && superclass_index >= file->type_ids_size) ||
            (source_file_index != DEX_NO_INDEX && source_file_index >= file->string_ids_size)) {
            return DEX_STATUS_BAD_INDEX;
        }
        previous_class_index = class_index;

        dex_status_t status = validate_type_list_bounds(file, map, interfaces_offset);
        if (status != DEX_STATUS_OK) return status;
        status = validate_optional_data_offset(annotations_offset,
                                               map->annotations_directory_off,
                                               map->annotations_directory_end);
        if (status != DEX_STATUS_OK) return status;
        status = validate_optional_data_offset(class_data_offset, map->class_data_off,
                                               map->class_data_end);
        if (status != DEX_STATUS_OK) return status;
        status = validate_optional_data_offset(static_values_offset,
                                               map->encoded_array_off,
                                               map->encoded_array_end);
        if (status != DEX_STATUS_OK) return status;
    }
    return DEX_STATUS_OK;
}

static bool header_field_matches(const dex_file_t* file, const uint8_t* bytes) {
    return file->version == (uint32_t)(bytes[4] - '0') * 100U +
            (uint32_t)(bytes[5] - '0') * 10U + (uint32_t)(bytes[6] - '0') &&
        file->map_off == read_le32(bytes + 52U) &&
        file->string_ids_size == read_le32(bytes + 56U) &&
        file->string_ids_off == read_le32(bytes + 60U) &&
        file->type_ids_size == read_le32(bytes + 64U) &&
        file->type_ids_off == read_le32(bytes + 68U) &&
        file->proto_ids_size == read_le32(bytes + 72U) &&
        file->proto_ids_off == read_le32(bytes + 76U) &&
        file->field_ids_size == read_le32(bytes + 80U) &&
        file->field_ids_off == read_le32(bytes + 84U) &&
        file->method_ids_size == read_le32(bytes + 88U) &&
        file->method_ids_off == read_le32(bytes + 92U) &&
        file->class_defs_size == read_le32(bytes + 96U) &&
        file->class_defs_off == read_le32(bytes + 100U) &&
        file->data_size == read_le32(bytes + 104U) &&
        file->data_off == read_le32(bytes + 108U);
}

static bool file_view_is_valid(const dex_file_t* file) {
    if (!file || !file->bytes || file->size < DEX_HEADER_SIZE ||
        file->size > DEX_MAX_FILE_BYTES ||
        buffers_overlap(file->bytes, file->size, file, sizeof(*file)) ||
        memcmp(file->bytes, "dex\n", 4U) != 0 || file->bytes[7] != 0 ||
        file->bytes[4] < '0' || file->bytes[4] > '9' ||
        file->bytes[5] < '0' || file->bytes[5] > '9' ||
        file->bytes[6] < '0' || file->bytes[6] > '9' ||
        file->version < 35U || file->version > 39U ||
        read_le32(file->bytes + 32U) != file->size ||
        read_le32(file->bytes + 36U) != DEX_HEADER_SIZE ||
        !header_field_matches(file, file->bytes) ||
        file->data_off < DEX_HEADER_SIZE ||
        !range_is_valid(file->size, file->data_off, file->data_size) ||
        (uint64_t)file->data_off + file->data_size != file->size ||
        (file->string_ids_size != 0 &&
         (file->string_data_off < file->data_off ||
          file->string_data_off >= file->string_data_end ||
          file->string_data_end > file->size)) ||
        (file->string_ids_size == 0 &&
         (file->string_data_off != 0 || file->string_data_end != 0))) {
        return false;
    }
    return true;
}

dex_status_t dex_open(const uint8_t* bytes, size_t size, dex_file_t* file) {
    dex_file_t parsed;
    dex_header_fields_t fields;
    dex_map_view_t map;

    if (!bytes || !file) return DEX_STATUS_INVALID_ARGUMENT;
    if (buffers_overlap(bytes, size, file, sizeof(*file))) return DEX_STATUS_INVALID_ARGUMENT;
    memset(file, 0, sizeof(*file));
    if (size < DEX_HEADER_SIZE) return DEX_STATUS_TOO_SMALL;
    if (size > DEX_MAX_FILE_BYTES) return DEX_STATUS_TOO_LARGE;
    if (memcmp(bytes, "dex\n", 4U) != 0 || bytes[7] != 0) return DEX_STATUS_BAD_MAGIC;
    if (bytes[4] < '0' || bytes[4] > '9' || bytes[5] < '0' || bytes[5] > '9' ||
        bytes[6] < '0' || bytes[6] > '9') {
        return DEX_STATUS_BAD_MAGIC;
    }
    uint32_t version = ((uint32_t)(bytes[4] - '0') * 100U) +
        ((uint32_t)(bytes[5] - '0') * 10U) + (uint32_t)(bytes[6] - '0');
    if (version < 35U || version > 39U) return DEX_STATUS_UNSUPPORTED_VERSION;

    uint32_t file_size = read_le32(bytes + 32U);
    uint32_t header_size = read_le32(bytes + 36U);
    uint32_t endian_tag = read_le32(bytes + 40U);
    uint32_t link_size = read_le32(bytes + 44U);
    uint32_t link_off = read_le32(bytes + 48U);
    uint32_t map_off = read_le32(bytes + 52U);
    uint32_t data_size = read_le32(bytes + 104U);
    uint32_t data_off = read_le32(bytes + 108U);
    if (file_size != size || header_size != DEX_HEADER_SIZE ||
        data_size == 0 || data_off < DEX_HEADER_SIZE || (data_off & 3U) != 0 ||
        !range_is_valid(size, data_off, data_size) ||
        (uint64_t)data_off + data_size != file_size) {
        return DEX_STATUS_BAD_HEADER;
    }
    if (endian_tag == 0x78563412U) return DEX_STATUS_UNSUPPORTED_FEATURE;
    if (endian_tag != DEX_ENDIAN_TAG) return DEX_STATUS_BAD_HEADER;
    if (link_size != 0 || link_off != 0) return DEX_STATUS_UNSUPPORTED_FEATURE;

    fields.string_ids_size = read_le32(bytes + 56U);
    fields.string_ids_off = read_le32(bytes + 60U);
    fields.type_ids_size = read_le32(bytes + 64U);
    fields.type_ids_off = read_le32(bytes + 68U);
    fields.proto_ids_size = read_le32(bytes + 72U);
    fields.proto_ids_off = read_le32(bytes + 76U);
    fields.field_ids_size = read_le32(bytes + 80U);
    fields.field_ids_off = read_le32(bytes + 84U);
    fields.method_ids_size = read_le32(bytes + 88U);
    fields.method_ids_off = read_le32(bytes + 92U);
    fields.class_defs_size = read_le32(bytes + 96U);
    fields.class_defs_off = read_le32(bytes + 100U);
    if (fields.string_ids_size > DEX_MAX_STRING_IDS ||
        fields.type_ids_size > DEX_MAX_TYPE_IDS ||
        fields.proto_ids_size > DEX_MAX_PROTO_IDS ||
        fields.field_ids_size > DEX_MAX_FIELD_IDS ||
        fields.method_ids_size > DEX_MAX_METHOD_IDS ||
        fields.class_defs_size > DEX_MAX_CLASS_DEFS) {
        return DEX_STATUS_TOO_LARGE;
    }

    const uint32_t counts[] = {
        fields.string_ids_size, fields.type_ids_size, fields.proto_ids_size,
        fields.field_ids_size, fields.method_ids_size, fields.class_defs_size
    };
    const uint32_t offsets[] = {
        fields.string_ids_off, fields.type_ids_off, fields.proto_ids_off,
        fields.field_ids_off, fields.method_ids_off, fields.class_defs_off
    };
    const uint32_t widths[] = {4U, 4U, 12U, 8U, 8U, 32U};
    for (size_t i = 0; i < sizeof(counts) / sizeof(counts[0]); ++i) {
        uint64_t table_size = (uint64_t)counts[i] * widths[i];
        if ((counts[i] == 0 && offsets[i] != 0) ||
            (counts[i] != 0 && ((offsets[i] & 3U) != 0 || offsets[i] < DEX_HEADER_SIZE ||
                                !range_is_valid(size, offsets[i], table_size) ||
                                (uint64_t)offsets[i] + table_size > data_off))) {
            return DEX_STATUS_BAD_SECTION;
        }
    }

    memset(&parsed, 0, sizeof(parsed));
    parsed.bytes = bytes;
    parsed.size = size;
    parsed.version = version;
    parsed.map_off = map_off;
    parsed.data_off = data_off;
    parsed.data_size = data_size;
    parsed.string_ids_size = fields.string_ids_size;
    parsed.string_ids_off = fields.string_ids_off;
    parsed.type_ids_size = fields.type_ids_size;
    parsed.type_ids_off = fields.type_ids_off;
    parsed.proto_ids_size = fields.proto_ids_size;
    parsed.proto_ids_off = fields.proto_ids_off;
    parsed.field_ids_size = fields.field_ids_size;
    parsed.field_ids_off = fields.field_ids_off;
    parsed.method_ids_size = fields.method_ids_size;
    parsed.method_ids_off = fields.method_ids_off;
    parsed.class_defs_size = fields.class_defs_size;
    parsed.class_defs_off = fields.class_defs_off;

    dex_status_t status = validate_map(bytes, file_size, map_off, data_off, version,
                                       &fields, &map);
    if (status != DEX_STATUS_OK) return status;
    parsed.string_data_off = map.string_data_off;
    parsed.string_data_end = map.string_data_end;
    if (parsed.string_ids_size == 0 && parsed.string_data_off != 0) {
        return DEX_STATUS_BAD_MAP;
    }

    if (adler32(bytes + 12U, size - 12U) != read_le32(bytes + 8U)) {
        return DEX_STATUS_BAD_CHECKSUM;
    }
    uint8_t signature[20];
    if (mbedtls_sha1_ret(bytes + 32U, size - 32U, signature) != 0) {
        return DEX_STATUS_UNSUPPORTED_FEATURE;
    }
    uint8_t signature_difference = 0;
    for (size_t i = 0; i < sizeof(signature); ++i) {
        signature_difference |= signature[i] ^ bytes[12U + i];
    }
    if (signature_difference != 0) return DEX_STATUS_BAD_SIGNATURE;

    status = validate_id_tables(&parsed, &map);
    if (status != DEX_STATUS_OK) return status;
    *file = parsed;
    return DEX_STATUS_OK;
}

dex_status_t dex_string_at(const dex_file_t* file, uint32_t string_index,
                           dex_string_view_t* string_view) {
    if (!string_view || !file_view_is_valid(file) ||
        buffers_overlap(file->bytes, file->size, string_view, sizeof(*string_view)) ||
        buffers_overlap(file, sizeof(*file), string_view, sizeof(*string_view))) {
        return DEX_STATUS_INVALID_ARGUMENT;
    }
    memset(string_view, 0, sizeof(*string_view));
    if (string_index >= file->string_ids_size) return DEX_STATUS_BAD_INDEX;
    if (!range_is_valid(file->size, file->string_ids_off,
                        (uint64_t)file->string_ids_size * 4U)) {
        return DEX_STATUS_BAD_SECTION;
    }
    uint32_t string_offset = read_le32(file->bytes + file->string_ids_off +
                                       (size_t)string_index * 4U);
    return parse_string_data(file, string_offset, string_view);
}

dex_status_t dex_type_descriptor_at(const dex_file_t* file, uint32_t type_index,
                                    dex_string_view_t* descriptor) {
    if (!descriptor || !file_view_is_valid(file) ||
        buffers_overlap(file->bytes, file->size, descriptor, sizeof(*descriptor)) ||
        buffers_overlap(file, sizeof(*file), descriptor, sizeof(*descriptor))) {
        return DEX_STATUS_INVALID_ARGUMENT;
    }
    memset(descriptor, 0, sizeof(*descriptor));
    if (type_index >= file->type_ids_size) return DEX_STATUS_BAD_INDEX;
    if (!range_is_valid(file->size, file->type_ids_off,
                        (uint64_t)file->type_ids_size * 4U)) {
        return DEX_STATUS_BAD_SECTION;
    }
    uint32_t string_index = read_le32(file->bytes + file->type_ids_off +
                                      (size_t)type_index * 4U);
    dex_status_t status = dex_string_at(file, string_index, descriptor);
    if (status != DEX_STATUS_OK) return status;
    return type_descriptor_status(*descriptor, true);
}

dex_status_t dex_class_at(const dex_file_t* file, uint32_t class_index,
                          dex_class_info_t* class_info) {
    if (!class_info || !file_view_is_valid(file) ||
        buffers_overlap(file->bytes, file->size, class_info, sizeof(*class_info)) ||
        buffers_overlap(file, sizeof(*file), class_info, sizeof(*class_info))) {
        return DEX_STATUS_INVALID_ARGUMENT;
    }
    memset(class_info, 0, sizeof(*class_info));
    if (class_index >= file->class_defs_size) return DEX_STATUS_BAD_INDEX;
    if (!range_is_valid(file->size, file->class_defs_off,
                        (uint64_t)file->class_defs_size * 32U)) {
        return DEX_STATUS_BAD_SECTION;
    }

    const uint8_t* class_def = file->bytes + file->class_defs_off + (size_t)class_index * 32U;
    dex_class_info_t parsed;
    memset(&parsed, 0, sizeof(parsed));
    parsed.class_index = read_le32(class_def);
    parsed.access_flags = read_le32(class_def + 4U);
    parsed.superclass_index = read_le32(class_def + 8U);
    parsed.source_file_index = read_le32(class_def + 16U);
    dex_status_t status = dex_type_descriptor_at(file, parsed.class_index,
                                                 &parsed.descriptor);
    if (status != DEX_STATUS_OK) return status;
    if (!descriptor_is_class(parsed.descriptor)) return DEX_STATUS_BAD_DESCRIPTOR;
    if (parsed.superclass_index != DEX_NO_INDEX) {
        dex_string_view_t superclass_descriptor;
        status = dex_type_descriptor_at(file, parsed.superclass_index,
                                        &superclass_descriptor);
        if (status != DEX_STATUS_OK) return status;
        if (!descriptor_is_class(superclass_descriptor)) return DEX_STATUS_BAD_DESCRIPTOR;
    }
    *class_info = parsed;
    return DEX_STATUS_OK;
}

dex_status_t dex_method_at(const dex_file_t* file, uint32_t method_index,
                           dex_method_info_t* method_info) {
    if (!method_info || !file_view_is_valid(file) ||
        buffers_overlap(file->bytes, file->size, method_info, sizeof(*method_info)) ||
        buffers_overlap(file, sizeof(*file), method_info, sizeof(*method_info))) {
        return DEX_STATUS_INVALID_ARGUMENT;
    }
    memset(method_info, 0, sizeof(*method_info));
    if (method_index >= file->method_ids_size) return DEX_STATUS_BAD_INDEX;
    if (!range_is_valid(file->size, file->method_ids_off,
                        (uint64_t)file->method_ids_size * 8U)) {
        return DEX_STATUS_BAD_SECTION;
    }

    const uint8_t* method = file->bytes + file->method_ids_off + (size_t)method_index * 8U;
    dex_method_info_t parsed;
    memset(&parsed, 0, sizeof(parsed));
    parsed.method_index = method_index;
    parsed.class_index = read_le16(method);
    parsed.proto_index = read_le16(method + 2U);
    parsed.name_index = read_le32(method + 4U);
    dex_status_t status = dex_type_descriptor_at(file, parsed.class_index,
                                                 &parsed.class_descriptor);
    if (status != DEX_STATUS_OK) return status;
    if (!descriptor_is_class(parsed.class_descriptor)) return DEX_STATUS_BAD_DESCRIPTOR;
    status = dex_string_at(file, parsed.name_index, &parsed.name);
    if (status != DEX_STATUS_OK) return status;
    if (parsed.name.byte_size == 0) return DEX_STATUS_BAD_STRING;
    *method_info = parsed;
    return DEX_STATUS_OK;
}
