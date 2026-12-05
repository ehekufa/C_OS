#ifndef COS_VFS_H
#define COS_VFS_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define VFS_MAX_NODES     128
#define VFS_NAME_MAX      48
#define VFS_DEFAULT_CAPACITY 64U
#define VFS_SNAPSHOT_HEADER_SIZE 20U
#define VFS_SNAPSHOT_RECORD_SIZE 16U
#define VFS_SNAPSHOT_VERSION 1U

#define VFS_TYPE_UNUSED   0
#define VFS_TYPE_FILE     1
#define VFS_TYPE_DIR      2

#define VFS_NODE_FLAG_BINARY 0x01U

typedef struct vfs_node {
    uint8_t  type;
    uint8_t  flags;
    int16_t  parent;
    char     name[VFS_NAME_MAX];
    char*    data; /* Owned bytes; storage includes a trailing NUL sentinel. */
    uint32_t size; /* Payload length in bytes; excludes the sentinel. */
    uint32_t capacity; /* Allocated bytes, including space for the sentinel. */
} vfs_node_t;

typedef bool (*vfs_sync_hook_t)(void);

void              vfs_init(void);
void              vfs_set_sync_hook(vfs_sync_hook_t hook);
bool              vfs_sync(void);
bool              vfs_is_dirty(void);

/* Versioned, bounded snapshot stream used by the persistent block layer. */
bool              vfs_snapshot_measure(uint32_t* size_out);
bool              vfs_snapshot_export(uint8_t* output, uint32_t capacity,
                                      uint32_t* size_out);
bool              vfs_snapshot_import(const uint8_t* snapshot, uint32_t size);
int               vfs_resolve(const char* path, int cwd_idx);
int               vfs_mkdir(int parent_idx, const char* name);
int               vfs_create_file(int parent_idx, const char* name, const char* content);
/* Blob operations preserve exactly len bytes (including embedded NULs) and set the binary flag. */
int               vfs_create_blob(int parent_idx, const char* name, const void* bytes, uint32_t len);
bool              vfs_write_file(int node_idx, const char* content, uint32_t len);
bool              vfs_write_blob(int node_idx, const void* bytes, uint32_t len);
bool              vfs_delete(int node_idx);
bool              vfs_move_to_trash(int node_idx);
const vfs_node_t* vfs_get_node(int idx);
int               vfs_list_children(int dir_idx, int* out_indices, int max_out);
void              vfs_get_path(int node_idx, char* out_buf, size_t buf_size);
int               vfs_count_used_nodes(void);

#ifdef __cplusplus
}
#endif

#endif
