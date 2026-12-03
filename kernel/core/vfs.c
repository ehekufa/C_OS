#include "vfs.h"
#include "pmm.h"
#include "string.h"

static vfs_node_t nodes[VFS_MAX_NODES];
static int        trash_dir_idx = -1;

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

int vfs_mkdir(int parent_idx, const char* name) {
    if (!name || !name[0]) return -1;
    int existing = find_child(parent_idx, name);
    if (existing >= 0) return existing;

    int idx = alloc_node();
    if (idx < 0) return -1;
    nodes[idx].type   = VFS_TYPE_DIR;
    nodes[idx].parent = (int16_t)parent_idx;
    strncpy(nodes[idx].name, name, VFS_NAME_MAX - 1);
    return idx;
}

int vfs_create_file(int parent_idx, const char* name, const char* content) {
    if (!name || !name[0]) return -1;
    int idx = find_child(parent_idx, name);
    if (idx >= 0 && nodes[idx].type == VFS_TYPE_DIR) return -1;

    if (idx < 0) {
        idx = alloc_node();
        if (idx < 0) return -1;
        nodes[idx].type   = VFS_TYPE_FILE;
        nodes[idx].parent = (int16_t)parent_idx;
        strncpy(nodes[idx].name, name, VFS_NAME_MAX - 1);
        nodes[idx].capacity = VFS_CONTENT_MAX;
        nodes[idx].data     = (char*)kcalloc(1, VFS_CONTENT_MAX);
    }

    if (content) {
        vfs_write_file(idx, content, (uint32_t)strlen(content));
    }
    return idx;
}

bool vfs_write_file(int node_idx, const char* content, uint32_t len) {
    if (node_idx < 0 || node_idx >= VFS_MAX_NODES || nodes[node_idx].type != VFS_TYPE_FILE) return false;
    if (!nodes[node_idx].data) {
        nodes[node_idx].capacity = VFS_CONTENT_MAX;
        nodes[node_idx].data = (char*)kcalloc(1, VFS_CONTENT_MAX);
        if (!nodes[node_idx].data) return false;
    }
    if (len >= nodes[node_idx].capacity) len = nodes[node_idx].capacity - 1;
    memcpy(nodes[node_idx].data, content, len);
    nodes[node_idx].data[len] = '\0';
    nodes[node_idx].size = len;
    return true;
}

bool vfs_delete(int node_idx) {
    if (node_idx <= 0 || node_idx >= VFS_MAX_NODES || nodes[node_idx].type == VFS_TYPE_UNUSED) return false;
    if (nodes[node_idx].type == VFS_TYPE_DIR) {
        for (int i = 0; i < VFS_MAX_NODES; i++) {
            if (nodes[i].type != VFS_TYPE_UNUSED && nodes[i].parent == node_idx) {
                vfs_delete(i);
            }
        }
    }
    if (nodes[node_idx].data) {
        kfree(nodes[node_idx].data);
        nodes[node_idx].data = NULL;
    }
    nodes[node_idx].type = VFS_TYPE_UNUSED;
    return true;
}

bool vfs_move_to_trash(int node_idx) {
    if (node_idx <= 0 || node_idx == trash_dir_idx || node_idx >= VFS_MAX_NODES) return false;
    if (trash_dir_idx >= 0) {
        nodes[node_idx].parent = (int16_t)trash_dir_idx;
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

void vfs_init(void) {
    memset(nodes, 0, sizeof(nodes));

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
        "VERSION=\"25.10 (Bare-Metal GNOME Edition)\"\n"
        "ID=cos\n"
        "KERNEL=\"C_OS Custom x86 Kernel (No Linux)\"\n"
        "ARCH=\"i686 32-bit Protected Mode\"\n"
        "LANG_STACK=\"Pure x86 Assembly + C11 + C++17\"\n");

    vfs_create_file(etc_dir, "hostname", "cos-quokka\n");

    vfs_create_file(boot_dir, "grub.cfg",
        "set timeout=0\n"
        "menuentry \"C_OS GNOME Desktop\" {\n"
        "    multiboot2 /boot/kernel.elf\n"
        "}\n");

    vfs_create_file(user_dir, "welcome.txt",
        "Welcome to C_OS 25.10 (Questing Quokka)!\n"
        "========================================\n\n"
        "This operating system runs 100% bare-metal without the Linux kernel.\n"
        "Every component is written from scratch in:\n"
        "  * x86 Assembly (Multiboot1/2, GDT, IDT, ISR/IRQ, CPUID, fast blits)\n"
        "  * Freestanding C (8259 PIC, PIT 1000Hz, CMOS RTC, PCI, VBE/BGA, PS/2, Heap, VFS)\n"
        "  * Freestanding C++ (GNOME 49 Compositor, Libadwaita Settings, Nautilus, Terminal)\n\n"
        "Try switching wallpapers in Settings -> Appearance or running 'neofetch' in Terminal!\n");

    vfs_create_file(docs, "architecture.md",
        "# C_OS Kernel Architecture\n\n"
        "- Boot: Multiboot 1 & Multiboot 2 dual-header ELF32\n"
        "- Memory: 48 MiB coalescing kernel heap allocator\n"
        "- Graphics: 32-bpp VESA VBE / Bochs BGA double-buffered compositor\n"
        "- Input: IRQ1 PS/2 Keyboard + IRQ12 PS/2 IntelliMouse\n"
        "- Desktop: GNOME Shell + Ubuntu Dock + 11 procedural wallpapers\n");

    vfs_create_file(pingvin, "about_pingvinus.txt",
        "Pingvinus Showcase Folder\n"
        "-------------------------\n"
        "Ubuntu 25.10 'Questing Quokka' inspired GNOME Shell desktop\n"
        "running on a custom bare-metal C/C++/Assembly microkernel!\n");

    vfs_create_file(pingvin, "todo.txt",
        "[x] Custom GDT / IDT / PIC / PIT / RTC\n"
        "[x] VBE 1280x720x32 Linear Framebuffer\n"
        "[x] Ubuntu Dock + Top Bar + Quick Settings\n"
        "[x] Settings -> Appearance live wallpaper switcher\n"
        "[x] Automated bootable ISO build via GitHub Actions\n");

    vfs_create_file(music, "quokka_theme.melody",
        "Track 01: Questing Quokka Synth Arpeggio (PC Speaker PIT Ch2)\n");

    vfs_create_file(user_dir, "index.html",
        "<h1>C_OS Local Web Page (VFS Live HTML)</h1>\n"
        "<h2>Rendered natively by Mozilla Firefox for C_OS</h2>\n"
        "<p>Локальная HTML-страница загружена из виртуальной ФС RAMFS (file:///home/user/index.html).</p>\n"
        "<ul>\n"
        "<li>Движок векторной графики: 256-уровневый кубический Безье + Hermite SDF AA (1920x1080 Full HD)</li>\n"
        "<li>Шрифты: Ubuntu Regular, Ubuntu Medium и Ubuntu Mono (.ttf) с 4x субпиксельным позиционированием</li>\n"
        "<li>Попробуйте изменить /home/user/index.html в Редакторе и нажать кнопку Обновить в Firefox!</li>\n"
        "</ul>\n"
        "<code>kernel.elf -> Multiboot2 -> BGA 1920x1080x32 -> Firefox Gecko-Lite Vector Engine</code>\n");
}
