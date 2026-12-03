#include "apps.hpp"
#include "desktop.hpp"
#include "theme.hpp"
#include "font.hpp"
#include "vfs.h"
#include "string.h"

struct PlaceItem {
    const char* label;
    const char* path;
};

static const PlaceItem g_places[] = {
    {"Home",      "/home/user"},
    {"Pingvinus", "/home/user/Pingvinus"},
    {"Documents", "/home/user/Documents"},
    {"Music",     "/home/user/Music"},
    {"System /",  "/"},
    {"Config",    "/etc"},
    {"Trash",     "/Trash"}
};
static const int PLACES_COUNT = (int)(sizeof(g_places) / sizeof(g_places[0]));

FilesWindow::FilesWindow(int px, int py, int start_dir)
    : Window("Files", ICON_FILES, px, py, 560, 410, false),
      selected_node(-1),
      folder_counter(1) {
    if (start_dir >= 0) {
        current_dir = start_dir;
    } else {
        current_dir = vfs_resolve("/home/user", 0);
        if (current_dir < 0) current_dir = 0;
    }
}

void FilesWindow::navigate_to(int dir_idx) {
    const vfs_node_t* n = vfs_get_node(dir_idx);
    if (n && n->type == VFS_TYPE_DIR) {
        current_dir = dir_idx;
        selected_node = -1;
    }
}

void FilesWindow::draw_content(Canvas& cv, int cx, int cy, int cw, int ch, bool focused) {
    (void)focused;
    int side_w = 136;
    int bar_h  = 38;

    uint32_t txt_pri = g_theme.text_primary();
    uint32_t txt_sec = g_theme.text_secondary();
    uint32_t accent  = g_theme.accent_color();

    /* Left Sidebar */
    cv.fill_rect(cx, cy, side_w, ch, g_theme.sidebar_bg());
    cv.fill_rect(cx + side_w, cy, 1, ch, g_theme.border_col());

    for (int i = 0; i < PLACES_COUNT; i++) {
        int ry = cy + 8 + i * 34;
        int resolved = vfs_resolve(g_places[i].path, 0);
        if (resolved == current_dir) {
            cv.fill_round_rect(cx + 6, ry, side_w - 12, 30, 7, g_theme.selected_row_bg());
        }
        cos_font::draw_text(cv, cx + 16, ry + 7, g_places[i].label, txt_pri, resolved == current_dir);
    }

    /* Navigation Subbar (Up button + Path Breadcrumb + New Folder + New File) */
    int px = cx + side_w + 1;
    int pw = cw - side_w - 1;
    cv.fill_rect(px, cy, pw, bar_h, g_theme.header_bg());
    cv.fill_rect(px, cy + bar_h, pw, 1, g_theme.border_col());

    /* Up vector button (smooth chevron) */
    cv.draw_vector_button(px + 8, cy + 6, 30, 26, 7, g_theme.hover_bg(), g_theme.border_col());
    cv.draw_capsule_16((px + 18) * 16, (cy + 21) * 16, (px + 23) * 16, (cy + 16) * 16, 12, txt_pri);
    cv.draw_capsule_16((px + 23) * 16, (cy + 16) * 16, (px + 28) * 16, (cy + 21) * 16, 12, txt_pri);

    /* Path bar */
    char path_str[128];
    vfs_get_path(current_dir, path_str, sizeof(path_str));
    cv.draw_vector_panel(px + 44, cy + 6, pw - 196, 26, 7, g_theme.card_bg(), g_theme.card_bg(), g_theme.border_col(), 16);
    cos_font::draw_text_clipped(cv, px + 52, cy + 11, pw - 212, path_str, txt_pri);

    /* +Folder vector button */
    cv.draw_vector_button(px + pw - 144, cy + 6, 66, 26, 7, g_theme.hover_bg(), g_theme.border_col());
    cos_font::draw_text_centered(cv, px + pw - 111, cy + 11, "+Folder", txt_pri, true, 13);

    /* +File vector button */
    cv.draw_vector_button(px + pw - 72, cy + 6, 64, 26, 7, accent, 0);
    cos_font::draw_text_centered(cv, px + pw - 40, cy + 11, "+File", 0xFFFFFFFFU, true, 13);

    /* Directory Grid */
    int children[64];
    int count = vfs_list_children(current_dir, children, 64);

    int gx0 = px + 14;
    int gy0 = cy + bar_h + 14;
    int cols = (pw - 20) / 96;
    if (cols < 1) cols = 1;

    if (count == 0) {
        cos_font::draw_text_centered(cv, px + pw / 2, cy + ch / 2 - 8, "Folder is Empty", txt_sec);
    }

    for (int i = 0; i < count; i++) {
        int col = i % cols;
        int row = i / cols;
        int ix = gx0 + col * 96;
        int iy = gy0 + row * 86;
        if (iy + 76 > cy + ch) break;

        int nidx = children[i];
        const vfs_node_t* node = vfs_get_node(nidx);
        if (!node) continue;

        if (nidx == selected_node) {
            cv.fill_round_rect(ix - 4, iy - 4, 88, 78, 8, accent, 55);
            cv.stroke_round_rect(ix - 4, iy - 4, 88, 78, 8, accent);
        }

        if (node->type == VFS_TYPE_DIR) {
            cos_icons::draw_folder_icon(cv, ix + 18, iy + 2, 44, 38, strcmp(node->name, "user") == 0);
        } else {
            cos_icons::draw_file_icon(cv, ix + 20, iy + 2, 40, 40);
        }
        cos_font::draw_text_clipped(cv, ix + 2, iy + 48, 78, node->name, txt_pri);
    }
}

void FilesWindow::on_mouse_down(int lx, int ly, uint8_t button) {
    int side_w = 136;
    int bar_h  = 38;

    /* Sidebar click */
    if (lx < side_w && button == 1) {
        for (int i = 0; i < PLACES_COUNT; i++) {
            int ry = 8 + i * 34;
            if (ly >= ry && ly < ry + 30) {
                int target = vfs_resolve(g_places[i].path, 0);
                if (target >= 0) navigate_to(target);
                return;
            }
        }
        return;
    }

    int px = side_w + 1;
    int pw = w - side_w - 1;

    /* Toolbar click */
    if (ly < bar_h && button == 1) {
        if (lx >= px + 8 && lx < px + 38) {
            const vfs_node_t* cur = vfs_get_node(current_dir);
            if (cur && cur->parent >= 0) navigate_to(cur->parent);
            return;
        }
        if (lx >= px + pw - 144 && lx < px + pw - 78) {
            char fname[32];
            ksnprintf(fname, sizeof(fname), "Folder_%d", folder_counter++);
            vfs_mkdir(current_dir, fname);
            return;
        }
        if (lx >= px + pw - 72 && lx < px + pw - 8) {
            char fname[32];
            ksnprintf(fname, sizeof(fname), "note_%d.txt", folder_counter++);
            int n = vfs_create_file(current_dir, fname, "New C_OS document.\n");
            if (n >= 0) cos_desktop::open_editor_with_node(n);
            return;
        }
        return;
    }

    /* Grid items click */
    int children[64];
    int count = vfs_list_children(current_dir, children, 64);
    int gx0 = px + 14;
    int gy0 = bar_h + 14;
    int cols = (pw - 20) / 96;
    if (cols < 1) cols = 1;

    for (int i = 0; i < count; i++) {
        int col = i % cols;
        int row = i / cols;
        int ix = gx0 + col * 96;
        int iy = gy0 + row * 86;
        if (lx >= ix - 4 && lx < ix + 84 && ly >= iy - 4 && ly < iy + 74) {
            int nidx = children[i];
            const vfs_node_t* node = vfs_get_node(nidx);
            if (!node) return;
            if (button == 2) {
                /* Right-click moves item to Trash */
                vfs_move_to_trash(nidx);
                selected_node = -1;
                return;
            }
            if (selected_node == nidx || node->type == VFS_TYPE_DIR) {
                if (node->type == VFS_TYPE_DIR) {
                    navigate_to(nidx);
                } else {
                    cos_desktop::open_editor_with_node(nidx);
                }
            } else {
                selected_node = nidx;
            }
            return;
        }
    }
    selected_node = -1;
}
