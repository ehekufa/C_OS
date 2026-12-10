#include "vfs.h"
#include "pmm.h"
#include "string.h"

static vfs_node_t nodes[VFS_MAX_NODES];
static int        trash_dir_idx = -1;
static bool       snapshot_dirty;
static bool       suppress_dirty;
static bool       sync_in_progress;
static vfs_sync_hook_t sync_hook;

static void note_change(void) {
    if (suppress_dirty) return;
    snapshot_dirty = true;
    if (sync_hook && !sync_in_progress) (void)vfs_sync();
}

static bool valid_node_name(const char* name) {
    if (!name || !name[0] || strlen(name) >= VFS_NAME_MAX ||
        strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        return false;
    }
    for (const char* p = name; *p; ++p) {
        if (*p == '/') return false;
    }
    return true;
}

static void discard_node_tree(int node_idx) {
    if (node_idx < 0 || node_idx >= VFS_MAX_NODES || nodes[node_idx].type == VFS_TYPE_UNUSED) return;
    if (nodes[node_idx].type == VFS_TYPE_DIR) {
        for (int i = 0; i < VFS_MAX_NODES; ++i) {
            if (nodes[i].type != VFS_TYPE_UNUSED && nodes[i].parent == node_idx) {
                discard_node_tree(i);
            }
        }
    }
    if (nodes[node_idx].data) {
        kfree(nodes[node_idx].data);
        nodes[node_idx].data = NULL;
    }
    memset(&nodes[node_idx], 0, sizeof(nodes[node_idx]));
}

static int alloc_node(void) {
    for (int i = 0; i < VFS_MAX_NODES; i++) {
        if (nodes[i].type == VFS_TYPE_UNUSED) {
            memset(&nodes[i], 0, sizeof(vfs_node_t));
            return i;
        }
    }
    return -1;
}

static int find_child(int dir_idx, const char* name) {
    if (dir_idx < 0 || dir_idx >= VFS_MAX_NODES || nodes[dir_idx].type != VFS_TYPE_DIR) return -1;
    for (int i = 0; i < VFS_MAX_NODES; i++) {
        if (nodes[i].type != VFS_TYPE_UNUSED && nodes[i].parent == dir_idx) {
            if (strcmp(nodes[i].name, name) == 0) return i;
        }
    }
    return -1;
}

static int create_file_node(int parent_idx, const char* name, bool* created) {
    if (created) *created = false;
    if (!valid_node_name(name) ||
        parent_idx < 0 || parent_idx >= VFS_MAX_NODES || nodes[parent_idx].type != VFS_TYPE_DIR) {
        return -1;
    }

    int idx = find_child(parent_idx, name);
    if (idx >= 0) return (nodes[idx].type == VFS_TYPE_FILE) ? idx : -1;

    idx = alloc_node();
    if (idx < 0) return -1;
    nodes[idx].type = VFS_TYPE_FILE;
    nodes[idx].parent = (int16_t)parent_idx;
    strncpy(nodes[idx].name, name, VFS_NAME_MAX - 1);
    if (created) *created = true;
    return idx;
}

static bool ensure_capacity(vfs_node_t* node, uint32_t required) {
    if (required == 0) required = 1;
    /* kmalloc rounds to 16 bytes; reject sizes that would overflow that rounding. */
    if (required > UINT32_MAX - 15U) return false;
    if (node->data && node->capacity >= required) return true;

    uint32_t capacity = node->capacity ? node->capacity : VFS_DEFAULT_CAPACITY;
    while (capacity < required) {
        if (capacity > UINT32_MAX / 2U) {
            capacity = required;
            break;
        }
        capacity *= 2U;
    }
    char* resized = (char*)krealloc(node->data, capacity);
    if (!resized) return false;
    node->data = resized;
    node->capacity = capacity;
    return true;
}

static bool store_file_bytes(int node_idx, const void* bytes, uint32_t len, bool binary) {
    if (node_idx < 0 || node_idx >= VFS_MAX_NODES || nodes[node_idx].type != VFS_TYPE_FILE ||
        (!bytes && len != 0) || len == UINT32_MAX) {
        return false;
    }

    vfs_node_t* node = &nodes[node_idx];
    const void* source = bytes;
    void* alias_copy = NULL;
    if (len && bytes && node->data) {
        uintptr_t base = (uintptr_t)node->data;
        uintptr_t src = (uintptr_t)bytes;
        if (src >= base && src - base < node->capacity) {
            uint32_t offset = (uint32_t)(src - base);
            if (len > node->capacity - offset) return false;
            alias_copy = kmalloc(len ? len : 1U);
            if (!alias_copy) return false;
            if (len) memcpy(alias_copy, bytes, len);
            source = alias_copy;
        }
    }

    if (!ensure_capacity(node, len + 1U)) {
        if (alias_copy) kfree(alias_copy);
        return false;
    }
    if (len) memcpy(node->data, source, len);
    node->data[len] = '\0'; /* Keep a safe sentinel even for binary blobs. */
    if (alias_copy) kfree(alias_copy);
    node->size = len;
    node->flags = binary ? VFS_NODE_FLAG_BINARY : 0;
    return true;
}

int vfs_mkdir(int parent_idx, const char* name) {
    if (!valid_node_name(name) ||
        parent_idx < 0 || parent_idx >= VFS_MAX_NODES || nodes[parent_idx].type != VFS_TYPE_DIR) {
        return -1;
    }
    int existing = find_child(parent_idx, name);
    if (existing >= 0) return (nodes[existing].type == VFS_TYPE_DIR) ? existing : -1;

    int idx = alloc_node();
    if (idx < 0) return -1;
    nodes[idx].type = VFS_TYPE_DIR;
    nodes[idx].parent = (int16_t)parent_idx;
    strncpy(nodes[idx].name, name, VFS_NAME_MAX - 1);
    note_change();
    return idx;
}

int vfs_create_file(int parent_idx, const char* name, const char* content) {
    bool created = false;
    int idx = create_file_node(parent_idx, name, &created);
    if (idx < 0) return -1;

    bool changed = false;
    if (content) {
        size_t length = strlen(content);
        if (length >= UINT32_MAX || !store_file_bytes(idx, content, (uint32_t)length, false)) {
            if (created) discard_node_tree(idx);
            return -1;
        }
        changed = true;
    } else if (created) {
        if (!store_file_bytes(idx, NULL, 0, false)) {
            discard_node_tree(idx);
            return -1;
        }
        changed = true;
    }
    if (changed) note_change();
    return idx;
}

int vfs_create_blob(int parent_idx, const char* name, const void* bytes, uint32_t len) {
    bool created = false;
    int idx = create_file_node(parent_idx, name, &created);
    if (idx < 0) return -1;
    if (!store_file_bytes(idx, bytes, len, true)) {
        if (created) discard_node_tree(idx);
        return -1;
    }
    note_change();
    return idx;
}

bool vfs_write_file(int node_idx, const char* content, uint32_t len) {
    if (!store_file_bytes(node_idx, content, len, false)) return false;
    note_change();
    return true;
}

bool vfs_write_blob(int node_idx, const void* bytes, uint32_t len) {
    if (!store_file_bytes(node_idx, bytes, len, true)) return false;
    note_change();
    return true;
}

bool vfs_delete(int node_idx) {
    if (node_idx <= 0 || node_idx >= VFS_MAX_NODES || nodes[node_idx].type == VFS_TYPE_UNUSED) return false;
    discard_node_tree(node_idx);
    if (node_idx == trash_dir_idx) trash_dir_idx = -1;
    note_change();
    return true;
}

bool vfs_move_to_trash(int node_idx) {
    if (node_idx <= 0 || node_idx >= VFS_MAX_NODES ||
        node_idx == trash_dir_idx || nodes[node_idx].type == VFS_TYPE_UNUSED) {
        return false;
    }
    if (trash_dir_idx >= 0) {
        nodes[node_idx].parent = (int16_t)trash_dir_idx;
        note_change();
        return true;
    }
    return vfs_delete(node_idx);
}

int vfs_resolve(const char* path, int cwd_idx) {
    if (!path || !path[0]) return cwd_idx;
    int cur = (path[0] == '/') ? 0 : cwd_idx;
    if (cur < 0 || cur >= VFS_MAX_NODES) cur = 0;

    char seg[VFS_NAME_MAX];
    const char* p = path;
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        int k = 0;
        while (*p && *p != '/' && k + 1 < VFS_NAME_MAX) {
            seg[k++] = *p++;
        }
        seg[k] = '\0';
        while (*p && *p != '/') p++;

        if (strcmp(seg, ".") == 0) continue;
        if (strcmp(seg, "..") == 0) {
            if (nodes[cur].parent >= 0) cur = nodes[cur].parent;
            continue;
        }
        int next = find_child(cur, seg);
        if (next < 0) return -1;
        cur = next;
    }
    return cur;
}

const vfs_node_t* vfs_get_node(int idx) {
    if (idx < 0 || idx >= VFS_MAX_NODES || nodes[idx].type == VFS_TYPE_UNUSED) return NULL;
    return &nodes[idx];
}

int vfs_list_children(int dir_idx, int* out_indices, int max_out) {
    if (dir_idx < 0 || dir_idx >= VFS_MAX_NODES || nodes[dir_idx].type != VFS_TYPE_DIR) return 0;
    int count = 0;
    /* Directories first, then files */
    for (int pass = 0; pass < 2; pass++) {
        uint8_t target = (pass == 0) ? VFS_TYPE_DIR : VFS_TYPE_FILE;
        for (int i = 1; i < VFS_MAX_NODES && count < max_out; i++) {
            if (nodes[i].type == target && nodes[i].parent == dir_idx) {
                out_indices[count++] = i;
            }
        }
    }
    return count;
}

void vfs_get_path(int node_idx, char* out_buf, size_t buf_size) {
    if (!out_buf || buf_size == 0) return;
    if (node_idx <= 0 || node_idx >= VFS_MAX_NODES) {
        strncpy(out_buf, "/", buf_size);
        return;
    }
    int stack[16];
    int depth = 0;
    int cur = node_idx;
    while (cur > 0 && depth < 16) {
        stack[depth++] = cur;
        cur = nodes[cur].parent;
    }
    out_buf[0] = '\0';
    for (int i = depth - 1; i >= 0; i--) {
        if (strlen(out_buf) + strlen(nodes[stack[i]].name) + 2 < buf_size) {
            strcat(out_buf, "/");
            strcat(out_buf, nodes[stack[i]].name);
        }
    }
}

int vfs_count_used_nodes(void) {
    int c = 0;
    for (int i = 0; i < VFS_MAX_NODES; i++) {
        if (nodes[i].type != VFS_TYPE_UNUSED) c++;
    }
    return c;
}

void vfs_set_sync_hook(vfs_sync_hook_t hook) {
    sync_hook = hook;
}

bool vfs_sync(void) {
    if (!snapshot_dirty) return true;
    if (!sync_hook || sync_in_progress) return false;
    sync_in_progress = true;
    bool ok = sync_hook();
    sync_in_progress = false;
    if (ok) snapshot_dirty = false;
    return ok;
}

bool vfs_is_dirty(void) {
    return snapshot_dirty;
}

static void put_le16(uint8_t* out, uint16_t value) {
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8);
}

static void put_le32(uint8_t* out, uint32_t value) {
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8);
    out[2] = (uint8_t)(value >> 16);
    out[3] = (uint8_t)(value >> 24);
}

static uint16_t get_le16(const uint8_t* in) {
    return (uint16_t)in[0] | (uint16_t)((uint16_t)in[1] << 8);
}

static uint32_t get_le32(const uint8_t* in) {
    return (uint32_t)in[0] | ((uint32_t)in[1] << 8) |
        ((uint32_t)in[2] << 16) | ((uint32_t)in[3] << 24);
}

bool vfs_snapshot_measure(uint32_t* size_out) {
    if (!size_out || nodes[0].type != VFS_TYPE_DIR || nodes[0].parent != -1) return false;
    uint64_t total = VFS_SNAPSHOT_HEADER_SIZE;
    for (int i = 1; i < VFS_MAX_NODES; ++i) {
        const vfs_node_t* node = &nodes[i];
        if (node->type == VFS_TYPE_UNUSED) continue;
        if ((node->type != VFS_TYPE_FILE && node->type != VFS_TYPE_DIR) ||
            !valid_node_name(node->name) || node->parent < 0 || node->parent >= VFS_MAX_NODES ||
            nodes[node->parent].type != VFS_TYPE_DIR) {
            return false;
        }
        size_t name_len = strnlen(node->name, VFS_NAME_MAX);
        if (name_len == 0 || name_len >= VFS_NAME_MAX) return false;
        if (node->type == VFS_TYPE_DIR) {
            if (node->flags != 0 || node->size != 0 || node->data != NULL) return false;
        } else {
            if ((node->flags & (uint8_t)~VFS_NODE_FLAG_BINARY) != 0 ||
                (node->size != 0 && !node->data) ||
                (node->data && node->capacity <= node->size)) {
                return false;
            }
        }
        total += VFS_SNAPSHOT_RECORD_SIZE + name_len;
        if (node->type == VFS_TYPE_FILE) total += node->size;
        if (total > UINT32_MAX) return false;
    }
    *size_out = (uint32_t)total;
    return true;
}

bool vfs_snapshot_export(uint8_t* output, uint32_t capacity, uint32_t* size_out) {
    uint32_t total_size = 0;
    if (!output || !size_out || !vfs_snapshot_measure(&total_size) || capacity < total_size) return false;

    memcpy(output, "COVFSNAP", 8);
    put_le32(output + 8, VFS_SNAPSHOT_VERSION);
    put_le32(output + 12, total_size);
    put_le32(output + 16, (uint32_t)(vfs_count_used_nodes() - 1));

    uint32_t cursor = VFS_SNAPSHOT_HEADER_SIZE;
    for (uint16_t i = 1; i < VFS_MAX_NODES; ++i) {
        const vfs_node_t* node = &nodes[i];
        if (node->type == VFS_TYPE_UNUSED) continue;
        uint16_t name_len = (uint16_t)strnlen(node->name, VFS_NAME_MAX);
        uint8_t* record = output + cursor;
        put_le16(record, i);
        put_le16(record + 2, (uint16_t)node->parent);
        record[4] = node->type;
        record[5] = node->flags;
        put_le16(record + 6, name_len);
        put_le32(record + 8, node->type == VFS_TYPE_FILE ? node->size : 0);
        put_le32(record + 12, 0);
        cursor += VFS_SNAPSHOT_RECORD_SIZE;
        memcpy(output + cursor, node->name, name_len);
        cursor += name_len;
        if (node->type == VFS_TYPE_FILE && node->size != 0) {
            memcpy(output + cursor, node->data, node->size);
            cursor += node->size;
        }
    }
    if (cursor != total_size) return false;
    *size_out = total_size;
    return true;
}

typedef struct vfs_snapshot_entry {
    bool present;
    uint8_t type;
    uint8_t flags;
    uint16_t parent;
    uint16_t name_size;
    uint32_t data_size;
    uint32_t name_offset;
    uint32_t data_offset;
} vfs_snapshot_entry_t;

bool vfs_snapshot_import(const uint8_t* snapshot, uint32_t size) {
    if (!snapshot || size < VFS_SNAPSHOT_HEADER_SIZE ||
        memcmp(snapshot, "COVFSNAP", 8) != 0 ||
        get_le32(snapshot + 8) != VFS_SNAPSHOT_VERSION ||
        get_le32(snapshot + 12) != size) {
        return false;
    }

    uint32_t record_count = get_le32(snapshot + 16);
    if (record_count >= VFS_MAX_NODES) return false;

    vfs_snapshot_entry_t entries[VFS_MAX_NODES];
    memset(entries, 0, sizeof(entries));
    uint32_t cursor = VFS_SNAPSHOT_HEADER_SIZE;
    for (uint32_t n = 0; n < record_count; ++n) {
        if (cursor > size || size - cursor < VFS_SNAPSHOT_RECORD_SIZE) return false;
        const uint8_t* record = snapshot + cursor;
        uint16_t index = get_le16(record);
        uint16_t parent = get_le16(record + 2);
        uint8_t type = record[4];
        uint8_t flags = record[5];
        uint16_t name_size = get_le16(record + 6);
        uint32_t data_size = get_le32(record + 8);
        if (get_le32(record + 12) != 0 || index == 0 || index >= VFS_MAX_NODES ||
            parent >= VFS_MAX_NODES || entries[index].present ||
            (type != VFS_TYPE_FILE && type != VFS_TYPE_DIR) ||
            name_size == 0 || name_size >= VFS_NAME_MAX) {
            return false;
        }
        if ((type == VFS_TYPE_DIR && (flags != 0 || data_size != 0)) ||
            (type == VFS_TYPE_FILE && (flags & (uint8_t)~VFS_NODE_FLAG_BINARY) != 0) ||
            data_size == UINT32_MAX) {
            return false;
        }
        cursor += VFS_SNAPSHOT_RECORD_SIZE;
        if (name_size > size - cursor) return false;
        uint32_t name_offset = cursor;
        for (uint16_t i = 0; i < name_size; ++i) {
            if (snapshot[name_offset + i] == 0 || snapshot[name_offset + i] == '/') return false;
        }
        if ((name_size == 1 && snapshot[name_offset] == '.') ||
            (name_size == 2 && snapshot[name_offset] == '.' && snapshot[name_offset + 1] == '.')) {
            return false;
        }
        cursor += name_size;
        if (data_size > size - cursor) return false;
        uint32_t data_offset = cursor;
        cursor += data_size;

        entries[index].present = true;
        entries[index].type = type;
        entries[index].flags = flags;
        entries[index].parent = parent;
        entries[index].name_size = name_size;
        entries[index].data_size = data_size;
        entries[index].name_offset = name_offset;
        entries[index].data_offset = data_offset;
    }
    if (cursor != size) return false;

    uint32_t seen = 0;
    for (uint32_t index = 1; index < VFS_MAX_NODES; ++index) {
        const vfs_snapshot_entry_t* entry = &entries[index];
        if (!entry->present) continue;
        ++seen;
        if (entry->parent != 0 &&
            (!entries[entry->parent].present || entries[entry->parent].type != VFS_TYPE_DIR)) {
            return false;
        }
        for (uint32_t other = index + 1; other < VFS_MAX_NODES; ++other) {
            const vfs_snapshot_entry_t* candidate = &entries[other];
            if (candidate->present && candidate->parent == entry->parent &&
                candidate->name_size == entry->name_size &&
                memcmp(snapshot + candidate->name_offset,
                       snapshot + entry->name_offset, entry->name_size) == 0) {
                return false;
            }
        }

        uint32_t current = index;
        uint32_t steps = 0;
        while (current != 0) {
            if (steps++ >= record_count || !entries[current].present) return false;
            current = entries[current].parent;
        }
    }
    if (seen != record_count) return false;

    vfs_node_t replacement[VFS_MAX_NODES];
    memset(replacement, 0, sizeof(replacement));
    replacement[0].type = VFS_TYPE_DIR;
    replacement[0].parent = -1;
    strcpy(replacement[0].name, "/");

    for (uint32_t index = 1; index < VFS_MAX_NODES; ++index) {
        const vfs_snapshot_entry_t* entry = &entries[index];
        if (!entry->present) continue;
        vfs_node_t* node = &replacement[index];
        node->type = entry->type;
        node->flags = entry->flags;
        node->parent = (int16_t)entry->parent;
        memcpy(node->name, snapshot + entry->name_offset, entry->name_size);
        node->name[entry->name_size] = '\0';
        node->size = entry->data_size;
        if (entry->type == VFS_TYPE_FILE) {
            node->capacity = entry->data_size + 1U;
            node->data = (char*)kmalloc(node->capacity);
            if (!node->data) {
                for (uint32_t cleanup = 0; cleanup < VFS_MAX_NODES; ++cleanup) {
                    if (replacement[cleanup].data) kfree(replacement[cleanup].data);
                }
                return false;
            }
            if (entry->data_size) {
                memcpy(node->data, snapshot + entry->data_offset, entry->data_size);
            }
            node->data[entry->data_size] = '\0';
        }
    }

    for (int i = 0; i < VFS_MAX_NODES; ++i) {
        if (nodes[i].data) kfree(nodes[i].data);
    }
    memcpy(nodes, replacement, sizeof(nodes));
    trash_dir_idx = -1;
    for (int i = 1; i < VFS_MAX_NODES; ++i) {
        if (nodes[i].type == VFS_TYPE_DIR && nodes[i].parent == 0 &&
            strcmp(nodes[i].name, "Trash") == 0) {
            trash_dir_idx = i;
            break;
        }
    }
    snapshot_dirty = false;
    return true;
}

void vfs_init(void) {
    sync_hook = NULL;
    sync_in_progress = false;
    suppress_dirty = true;
    snapshot_dirty = false;
    for (int i = 0; i < VFS_MAX_NODES; i++) {
        if (nodes[i].data) kfree(nodes[i].data);
    }
    memset(nodes, 0, sizeof(nodes));
    trash_dir_idx = -1;

    /* Root directory '/' at index 0 */
    nodes[0].type   = VFS_TYPE_DIR;
    nodes[0].parent = -1;
    strcpy(nodes[0].name, "/");

    int boot_dir = vfs_mkdir(0, "boot");
    int etc_dir  = vfs_mkdir(0, "etc");
    int home_dir = vfs_mkdir(0, "home");
    int usr_dir  = vfs_mkdir(0, "usr");
    trash_dir_idx = vfs_mkdir(0, "Trash");

    int user_dir = vfs_mkdir(home_dir, "user");
    int desktop  = vfs_mkdir(user_dir, "Desktop");
    int docs     = vfs_mkdir(user_dir, "Documents");
    int pics     = vfs_mkdir(user_dir, "Pictures");
    int music    = vfs_mkdir(user_dir, "Music");
    int pingvin  = vfs_mkdir(user_dir, "Pingvinus");

    UNUSED(desktop);
    UNUSED(pics);
    UNUSED(usr_dir);

    vfs_create_file(etc_dir, "os-release",
        "NAME=\"C_OS Questing Quokka\"\n"
        "VERSION=\"25.10 (C_OS Prism Edition)\"\n"
        "ID=cos\n"
        "KERNEL=\"C_OS Custom x86 Kernel (No Linux)\"\n"
        "ARCH=\"i686 32-bit Protected Mode\"\n"
        "LANG_STACK=\"Pure x86 Assembly + C11 + C++17\"\n");

    vfs_create_file(etc_dir, "hostname", "cos-quokka\n");

    vfs_create_file(boot_dir, "grub.cfg",
        "set timeout=0\n"
        "menuentry \"C_OS Desktop\" {\n"
        "    multiboot2 /boot/kernel.elf\n"
        "}\n");

    vfs_create_file(user_dir, "welcome.txt",
        "Welcome to C_OS 25.10 — Prism workspace\n"
        "=======================================\n\n"
        "C_OS is an independent bare-metal system; it does not use the Linux kernel.\n"
        "Its native workspace is built from:\n"
        "  * x86 Assembly (Multiboot, GDT, IDT, interrupts and framebuffer setup)\n"
        "  * Freestanding C (devices, memory, storage, network and VFS)\n"
        "  * Freestanding C++ (C_OS desktop, native apps and browser)\n\n"
        "Open Settings -> Appearance to choose a C_OS accent and wallpaper, or type 'help' in Terminal.\n"
        "Try 'python hello.py' in Terminal to run the bundled MiniPy example.\n");

    vfs_create_file(user_dir, "hello.py",
        "# A tiny script for the C_OS MiniPy subset\n"
        "name = 'C_OS'\n"
        "print('Hello from', name)\n"
        "print('The answer is', 6 * 7)\n");

    vfs_create_file(docs, "architecture.md",
        "# C_OS Kernel Architecture\n\n"
        "- Boot: Multiboot 1 & Multiboot 2 dual-header ELF32\n"
        "- Memory: 48 MiB coalescing kernel heap allocator\n"
        "- Graphics: 32-bpp VESA VBE / Bochs BGA double-buffered compositor\n"
        "- Input: IRQ1 PS/2 Keyboard + IRQ12 PS/2 IntelliMouse\n"
        "- Desktop: C_OS workspace with app list, taskbar, quick settings and rose-violet-blue wallpapers\n");

    vfs_create_file(pingvin, "about_pingvinus.txt",
        "C_OS Workspace Showcase\n"
        "-----------------------\n"
        "An original x86 desktop environment built around the C_OS orbit mark,\n"
        "a signature rose-violet-blue palette, and a practical native app workspace.\n");

    vfs_create_file(pingvin, "todo.txt",
        "[x] Custom GDT / IDT / PIC / PIT / RTC\n"
        "[x] VBE 1024x600x32 Linear Framebuffer\n"
        "[x] C_OS taskbar + application list + quick settings\n"
        "[x] Settings -> Appearance live wallpaper switcher\n"
        "[x] Automated bootable ISO build via GitHub Actions\n");

    vfs_create_file(music, "quokka_theme.melody",
        "Track 01: Questing Quokka Synth Arpeggio (PC Speaker PIT Ch2)\n");

    vfs_create_file(user_dir, "index.html",
        "<h1>C_OS Local Web Page (VFS Live HTML)</h1>\n"
        "<h2>Rendered natively by Mozilla Firefox for C_OS</h2>\n"
        "<p>Локальная HTML-страница загружена из виртуальной ФС RAMFS (file:///home/user/index.html).</p>\n"
        "<ul>\n"
        "<li>Движок векторной графики: 256-уровневый кубический Безье + Hermite SDF AA (режим 1024x600 по умолчанию)</li>\n"
        "<li>Шрифты: Ubuntu Regular, Ubuntu Medium и Ubuntu Mono (.ttf) с 4x субпиксельным позиционированием</li>\n"
        "<li>Попробуйте изменить /home/user/index.html в Редакторе и нажать кнопку Обновить в Firefox!</li>\n"
        "</ul>\n"
        "<code>kernel.elf -> Multiboot2 -> VBE/BGA LFB 1024x600x32 -> Firefox Gecko-Lite Vector Engine</code>\n");

    suppress_dirty = false;
    snapshot_dirty = false;
}
