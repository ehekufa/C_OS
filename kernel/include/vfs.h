#ifndef COS_VFS_H
#define COS_VFS_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define VFS_MAX_NODES     128
#define VFS_NAME_MAX      48
#define VFS_CONTENT_MAX   4096

#define VFS_TYPE_UNUSED   0
#define VFS_TYPE_FILE     1
#define VFS_TYPE_DIR      2

typedef struct vfs_node {
    uint8_t  type;
    int16_t  parent;
    char     name[VFS_NAME_MAX];
    char*    data;
    uint32_t size;
    uint32_t capacity;
} vfs_node_t;

void              vfs_init(void);
int               vfs_resolve(const char* path, int cwd_idx);
int               vfs_mkdir(int parent_idx, const char* name);
int               vfs_create_file(int parent_idx, const char* name, const char* content);
bool              vfs_write_file(int node_idx, const char* content, uint32_t len);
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
