#include "pmm.h"
#include "string.h"
#include "vfs.h"

/* Hosted allocator shims let the kernel VFS implementation run in this test. */
extern void* malloc(size_t size);
extern void* realloc(void* ptr, size_t size);
extern void  free(void* ptr);

void* kmalloc(size_t size) {
    return malloc(size);
}

void* kcalloc(size_t count, size_t size) {
    if (size && count > SIZE_MAX / size) return NULL;
    size_t total = count * size;
    void* ptr = malloc(total);
    if (ptr) memset(ptr, 0, total);
    return ptr;
}

void* krealloc(void* ptr, size_t size) {
    return realloc(ptr, size);
}

void kfree(void* ptr) {
    free(ptr);
}

#define REQUIRE(condition, code) do { if (!(condition)) return (code); } while (0)

int main(void) {
    static const uint8_t initial[] = {0x41, 0x00, 0x42, 0xFF, 0x43};
    static const uint8_t initial_slice[] = {0x00, 0x42, 0xFF};
    uint8_t large[513];
    uint8_t alias_payload[VFS_DEFAULT_CAPACITY];
    char overlong_name[VFS_NAME_MAX + 1];

    vfs_init();
    int user_dir = vfs_resolve("/home/user", 0);
    REQUIRE(user_dir > 0, 1);

    int blob_idx = vfs_create_blob(user_dir, "payload.bin", initial, sizeof(initial));
    REQUIRE(blob_idx > 0, 2);
    const vfs_node_t* blob = vfs_get_node(blob_idx);
    REQUIRE(blob && blob->type == VFS_TYPE_FILE, 3);
    REQUIRE((blob->flags & VFS_NODE_FLAG_BINARY) != 0, 4);
    REQUIRE(blob->size == sizeof(initial), 5);
    REQUIRE(blob->capacity >= blob->size + 1U, 6);
    REQUIRE(memcmp(blob->data, initial, sizeof(initial)) == 0, 7);
    REQUIRE(blob->data[blob->size] == '\0', 8);

    /* Self-referential writes must survive both overlap and reallocation. */
    REQUIRE(vfs_write_blob(blob_idx, blob->data + 1, sizeof(initial_slice)), 9);
    blob = vfs_get_node(blob_idx);
    REQUIRE(blob->size == sizeof(initial_slice), 10);
    REQUIRE(memcmp(blob->data, initial_slice, sizeof(initial_slice)) == 0, 11);

    int alias_idx = vfs_create_blob(user_dir, "alias.bin", initial, sizeof(initial));
    REQUIRE(alias_idx > 0, 12);
    uint8_t full_capacity[VFS_DEFAULT_CAPACITY];
    for (uint32_t i = 0; i < VFS_DEFAULT_CAPACITY - 1U; ++i) {
        full_capacity[i] = (uint8_t)(i ^ 0x5AU);
    }
    full_capacity[VFS_DEFAULT_CAPACITY - 1U] = 0;
    REQUIRE(vfs_write_blob(alias_idx, full_capacity, VFS_DEFAULT_CAPACITY - 1U), 13);
    const vfs_node_t* alias_node = vfs_get_node(alias_idx);
    REQUIRE(alias_node && alias_node->capacity == VFS_DEFAULT_CAPACITY, 14);
    memcpy(alias_payload, alias_node->data, alias_node->capacity);
    REQUIRE(vfs_write_blob(alias_idx, alias_node->data, alias_node->capacity), 15);
    alias_node = vfs_get_node(alias_idx);
    REQUIRE(alias_node->size == VFS_DEFAULT_CAPACITY, 16);
    REQUIRE(alias_node->capacity > VFS_DEFAULT_CAPACITY, 17);
    REQUIRE(memcmp(alias_node->data, alias_payload, sizeof(alias_payload)) == 0, 18);
    REQUIRE(alias_node->data[alias_node->size] == '\0', 19);

    for (uint32_t i = 0; i < sizeof(large); ++i) large[i] = (uint8_t)(i * 37U);
    REQUIRE(vfs_write_blob(blob_idx, large, sizeof(large)), 20);
    blob = vfs_get_node(blob_idx);
    REQUIRE(blob->size == sizeof(large), 21);
    REQUIRE(blob->capacity >= sizeof(large) + 1U, 22);
    REQUIRE(memcmp(blob->data, large, sizeof(large)) == 0, 23);
    REQUIRE((blob->flags & VFS_NODE_FLAG_BINARY) != 0, 24);

    /* Text writes keep their legacy NUL-terminated contract and clear the flag. */
    static const char text[] = "hello";
    REQUIRE(vfs_write_file(blob_idx, text, sizeof(text) - 1U), 25);
    blob = vfs_get_node(blob_idx);
    REQUIRE(blob->size == sizeof(text) - 1U, 26);
    REQUIRE((blob->flags & VFS_NODE_FLAG_BINARY) == 0, 27);
    REQUIRE(memcmp(blob->data, text, sizeof(text)) == 0, 28);

    /* Invalid writes must not corrupt existing contents or create partial files. */
    REQUIRE(!vfs_write_blob(blob_idx, NULL, 1), 29);
    REQUIRE(!vfs_write_blob(blob_idx, large, UINT32_MAX), 30);
    REQUIRE(!vfs_write_blob(blob_idx, large, UINT32_MAX - 15U), 49);
    blob = vfs_get_node(blob_idx);
    REQUIRE(blob->size == sizeof(text) - 1U && memcmp(blob->data, text, sizeof(text)) == 0, 31);
    int used_before = vfs_count_used_nodes();
    REQUIRE(vfs_create_blob(user_dir, "failed.bin", NULL, 1) < 0, 32);
    REQUIRE(vfs_create_blob(user_dir, "too-large.bin", large, UINT32_MAX) < 0, 33);
    REQUIRE(vfs_count_used_nodes() == used_before, 34);
    REQUIRE(vfs_resolve("/home/user/failed.bin", 0) < 0, 35);
    REQUIRE(!vfs_write_blob(user_dir, initial, sizeof(initial)), 36);

    /* Empty binary files remain distinguishable from empty text files. */
    int empty_blob_idx = vfs_create_blob(user_dir, "empty.bin", NULL, 0);
    REQUIRE(empty_blob_idx > 0, 37);
    const vfs_node_t* empty_blob = vfs_get_node(empty_blob_idx);
    REQUIRE(empty_blob && empty_blob->size == 0 && empty_blob->data, 38);
    REQUIRE((empty_blob->flags & VFS_NODE_FLAG_BINARY) != 0, 39);
    REQUIRE(empty_blob->data[0] == '\0', 40);

    int empty_text_idx = vfs_create_file(user_dir, "empty.txt", NULL);
    REQUIRE(empty_text_idx > 0, 41);
    const vfs_node_t* empty_text = vfs_get_node(empty_text_idx);
    REQUIRE(empty_text && empty_text->size == 0 && empty_text->data, 42);
    REQUIRE((empty_text->flags & VFS_NODE_FLAG_BINARY) == 0, 43);

    /* Existing directories cannot be replaced by either file-creation API. */
    int dir_idx = vfs_mkdir(user_dir, "folder");
    REQUIRE(dir_idx > 0, 44);
    REQUIRE(vfs_create_blob(user_dir, "folder", initial, sizeof(initial)) < 0, 45);
    REQUIRE(vfs_create_file(user_dir, "folder", "no") < 0, 46);

    memset(overlong_name, 'x', sizeof(overlong_name));
    overlong_name[VFS_NAME_MAX] = '\0';
    REQUIRE(vfs_create_blob(user_dir, overlong_name, initial, sizeof(initial)) < 0, 47);
    REQUIRE(vfs_create_blob(-1, "bad-parent.bin", initial, sizeof(initial)) < 0, 48);

    return 0;
}
