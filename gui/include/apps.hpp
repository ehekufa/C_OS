#ifndef COS_APPS_HPP
#define COS_APPS_HPP

#include "window.hpp"

class MaterialYouWindow : public Window {
public:
    struct ContactItem {
        char initial[4];
        char name[48];
        char sub[64];
        int  color_role; /* 0: tertiary, 1: primary, 2: secondary */
    };

    int         scroll_y;
    int         active_nav;      /* 0: Главная, 1: Поиск, 2: Профиль */
    int         selected_chip;   /* 0: Java, 1: Kotlin, 2: Compose, 3: Flutter */
    int         prev_chip;
    bool        banner_visible;
    bool        notif_enabled;
    bool        autosave_enabled;
    int         progress_pct;
    uint32_t    last_prog_tick;

    char        input_text[96];
    int         input_len;
    bool        input_focused;
    char        last_sent_text[96];

    ContactItem contacts[12];
    int         contact_count;
    int         fab_seq;

    char        logs[10][72];
    int         log_count;

    /* Snackbar state */
    bool        snack_visible;
    char        snack_msg[72];
    char        snack_action[24];
    int         snack_undo_kind; /* 0: none, 1: chip, 2: filled, 3: sent_text, 4: fab_add, 5: banner */
    uint32_t    snack_expire_tick;

    /* Modal Dialog state */
    bool        dialog_visible;
    int         dialog_kind;     /* 1: confirm outlined, 2: nav drawer menu */
    char        dialog_title[48];
    char        dialog_body[128];
    char        dialog_ok_lbl[24];

    MaterialYouWindow(int px, int py, int pw, int ph);
    void append_log(const char* msg);
    void show_snack(const char* msg, const char* action_lbl, int undo_kind);
    void trigger_snack_undo();
    void send_input_message();

    void draw_content(Canvas& cv, int cx, int cy, int cw, int ch, bool focused) override;
    void on_mouse_down(int lx, int ly, uint8_t button) override;
    void on_scroll(int delta) override;
    void on_key(const key_event_t& ev) override;
    bool on_tick(uint32_t ticks) override;
};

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
    static const int MAX_TABS = 5;
    static const int MAX_HIST = 8;

    struct TabState {
        char url[96];
        char title[40];
        char search_query[64];
        char history[MAX_HIST][96];
        int  hist_len;
        int  hist_pos;
        int  scroll_y;
        bool bookmarked;
    };

    TabState tabs[MAX_TABS];
    int      tab_count;
    int      active_tab;

    /* AwesomeBar URL / Home Search editing state */
    char     url_input[96];
    int      url_len;
    bool     url_focused;

    char     home_search[64];
    int      home_search_len;
    bool     home_search_focused;

    /* Interactive page state */
    bool     cfg_subpixel_aa;
    bool     cfg_fullhd_1080p;
    bool     cfg_proton_tabs;
    bool     cfg_tracking_prot;
    int      trackers_blocked;
    int      gh_stars;
    bool     gh_starred;

    BrowserWindow(int px, int py, int start_page = 0);
    void navigate(const char* target_url, bool push_hist = true);
    void open_new_tab(const char* initial_url = "about:home");
    void close_tab(int idx);
    void go_back();
    void go_forward();
    void reload_tab();
    int  tabs_end_x() const;

    void draw_content(Canvas& cv, int cx, int cy, int cw, int ch, bool focused) override;
    void on_mouse_down(int lx, int ly, uint8_t button) override;
    void on_scroll(int delta) override;
    void on_key(const key_event_t& ev) override;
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
