#include "apps.hpp"
#include "theme.hpp"
#include "font.hpp"
#include "vfs.h"
#include "string.h"

TextEditorWindow::TextEditorWindow(int px, int py, int node_idx)
    : Window("Text Editor", ICON_EDITOR, px, py, 540, 390, false),
      file_node(-1), buf_len(0), cursor_pos(0), modified(false) {
    memset(buffer, 0, sizeof(buffer));
    if (node_idx < 0) {
        node_idx = vfs_resolve("/home/user/welcome.txt", 0);
    }
    load_node(node_idx);
}

void TextEditorWindow::load_node(int node_idx) {
    const vfs_node_t* n = vfs_get_node(node_idx);
    if (n && n->type == VFS_TYPE_FILE) {
        file_node = node_idx;
        ksnprintf(title, sizeof(title), "Text Editor — %s", n->name);
        if (n->data) {
            strncpy(buffer, n->data, sizeof(buffer) - 1);
            buf_len = (int)strlen(buffer);
        } else {
            buffer[0] = '\0';
            buf_len = 0;
        }
        cursor_pos = buf_len;
        modified = false;
    }
}

void TextEditorWindow::save_file() {
    if (file_node < 0) {
        int home = vfs_resolve("/home/user", 0);
        file_node = vfs_create_file(home >= 0 ? home : 0, "notes.txt", buffer);
    } else {
        vfs_write_file(file_node, buffer, (uint32_t)buf_len);
    }
    modified = false;
}

void TextEditorWindow::draw_content(Canvas& cv, int cx, int cy, int cw, int ch, bool focused) {
    int bar_h = 34;
    uint32_t txt_pri = g_theme.text_primary();
    uint32_t txt_sec = g_theme.text_secondary();
    uint32_t accent  = g_theme.accent_color();

    /* Editor Toolbar */
    cv.fill_rect(cx, cy, cw, bar_h, g_theme.header_bg());
    cv.fill_rect(cx, cy + bar_h, cw, 1, g_theme.border_col());

    const vfs_node_t* n = vfs_get_node(file_node);
    char info[80];
    ksnprintf(info, sizeof(info), "%s%s  (%d bytes)",
              n ? n->name : "untitled.txt", modified ? " *" : "", buf_len);
    cos_font::draw_text(cv, cx + 12, cy + 9, info, txt_sec);

    cv.draw_vector_button(cx + cw - 78, cy + 4, 68, 26, 7, accent, 0);
    cos_font::draw_text_centered(cv, cx + cw - 44, cy + 9, "Save", 0xFFFFFFFFU, true, 13);

    /* Line-number gutter + text area */
    int body_y = cy + bar_h + 1;
    int body_h = ch - bar_h - 1;
    cv.fill_rect(cx, body_y, 38, body_h, g_theme.sidebar_bg());
    cv.fill_rect(cx + 38, body_y, 1, body_h, g_theme.border_col());
    cv.fill_rect(cx + 39, body_y, cw - 39, body_h, g_theme.card_bg());

    int line_no = 1;
    int col_idx = 0;
    int ty = body_y + 8;

    char num_s[8];
    ksnprintf(num_s, sizeof(num_s), "%2d", line_no);
    cos_font::draw_text(cv, cx + 10, ty, num_s, txt_sec, false, true);

    for (int i = 0; i <= buf_len; i++) {
        if (focused && i == cursor_pos && ty + 15 < cy + ch) {
            cv.fill_rect(cx + 46 + col_idx * 8, ty, 2, 15, accent);
        }
        if (i == buf_len) break;

        char ch_c = buffer[i];
        if (ch_c == '\n') {
            line_no++;
            col_idx = 0;
            ty += 18;
            if (ty + 16 > cy + ch) break;
            ksnprintf(num_s, sizeof(num_s), "%2d", line_no);
            cos_font::draw_text(cv, cx + 10, ty, num_s, txt_sec, false, true);
        } else {
            if (46 + (col_idx + 1) * 8 < cw - 6) {
                char s[2] = {ch_c, '\0'};
                cos_font::draw_text(cv, cx + 46 + col_idx * 8, ty, s, txt_pri, false, true);
            }
            col_idx++;
        }
    }
}

void TextEditorWindow::on_mouse_down(int lx, int ly, uint8_t button) {
    if (button == 1 && ly < 34 && lx >= w - 78 && lx <= w - 10) {
        save_file();
    }
}

void TextEditorWindow::on_key(const key_event_t& ev) {
    if (!ev.pressed) return;
    if (ev.ctrl && (ev.ascii == 's' || ev.ascii == 'S')) {
        save_file();
        return;
    }
    if (ev.key == KEY_LEFT) {
        if (cursor_pos > 0) cursor_pos--;
    } else if (ev.key == KEY_RIGHT) {
        if (cursor_pos < buf_len) cursor_pos++;
    } else if (ev.ascii == '\b') {
        if (cursor_pos > 0) {
            memmove(buffer + cursor_pos - 1, buffer + cursor_pos, (size_t)(buf_len - cursor_pos + 1));
            cursor_pos--;
            buf_len--;
            modified = true;
        }
    } else if (ev.ascii == '\n' || (ev.ascii >= 32 && ev.ascii <= 126)) {
        if (buf_len + 1 < (int)sizeof(buffer) - 1) {
            memmove(buffer + cursor_pos + 1, buffer + cursor_pos, (size_t)(buf_len - cursor_pos + 1));
            buffer[cursor_pos++] = ev.ascii;
            buf_len++;
            modified = true;
        }
    }
}
