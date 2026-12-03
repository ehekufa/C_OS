#ifndef COS_APPS_HPP
#define COS_APPS_HPP

#include "window.hpp"

class SettingsWindow : public Window {
public:
    int  selected_cat;
    int  scroll_y;
    bool dragging_vol;

    SettingsWindow(int scr_w, int scr_h);
    void draw_content(Canvas& cv, int cx, int cy, int cw, int ch, bool focused) override;
    void on_mouse_down(int lx, int ly, uint8_t button) override;
    void on_mouse_move(int lx, int ly, uint8_t buttons) override;
    void on_scroll(int delta) override;
};

class FilesWindow : public Window {
public:
    int current_dir;
    int selected_node;
    int folder_counter;

    FilesWindow(int px, int py, int start_dir = -1);
    void navigate_to(int dir_idx);
    void draw_content(Canvas& cv, int cx, int cy, int cw, int ch, bool focused) override;
    void on_mouse_down(int lx, int ly, uint8_t button) override;
};

class TerminalWindow : public Window {
public:
    static const int MAX_LINES = 22;
    static const int LINE_LEN  = 76;
    char lines[MAX_LINES][LINE_LEN];
    int  line_count;
    char input_buf[LINE_LEN];
    int  input_len;
    int  cwd_idx;

    TerminalWindow(int px, int py);
    void print_line(const char* s);
    void execute_command(const char* cmd);
    void draw_content(Canvas& cv, int cx, int cy, int cw, int ch, bool focused) override;
    void on_key(const key_event_t& ev) override;
};

class TextEditorWindow : public Window {
public:
    int  file_node;
    char buffer[3072];
    int  buf_len;
    int  cursor_pos;
    bool modified;

    TextEditorWindow(int px, int py, int node_idx = -1);
    void load_node(int node_idx);
    void save_file();
    void draw_content(Canvas& cv, int cx, int cy, int cw, int ch, bool focused) override;
    void on_mouse_down(int lx, int ly, uint8_t button) override;
    void on_key(const key_event_t& ev) override;
};

class SystemMonitorWindow : public Window {
public:
    int      history[60];
    uint32_t last_sample_tick;

    SystemMonitorWindow(int px, int py);
    void draw_content(Canvas& cv, int cx, int cy, int cw, int ch, bool focused) override;
    bool on_tick(uint32_t ticks) override;
};

class AppCenterWindow : public Window {
public:
    AppCenterWindow(int px, int py);
    void draw_content(Canvas& cv, int cx, int cy, int cw, int ch, bool focused) override;
    void on_mouse_down(int lx, int ly, uint8_t button) override;
};

class BrowserWindow : public Window {
public:
    int page_idx;
    BrowserWindow(int px, int py, int start_page = 0);
    void draw_content(Canvas& cv, int cx, int cy, int cw, int ch, bool focused) override;
    void on_mouse_down(int lx, int ly, uint8_t button) override;
};

class MusicWindow : public Window {
public:
    bool     playing;
    int      track_idx;
    int      step_idx;
    uint32_t last_note_tick;

    MusicWindow(int px, int py);
    void draw_content(Canvas& cv, int cx, int cy, int cw, int ch, bool focused) override;
    void on_mouse_down(int lx, int ly, uint8_t button) override;
    bool on_tick(uint32_t ticks) override;
};

#endif
