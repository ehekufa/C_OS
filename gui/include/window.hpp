#ifndef COS_WINDOW_HPP
#define COS_WINDOW_HPP

#include "canvas.hpp"
#include "icons.hpp"
#include "keyboard.h"

class Window {
public:
    char      title[64];
    AppIconId icon_id;
    int       x, y, w, h;
    int       saved_x, saved_y, saved_w, saved_h;
    int       workspace;
    bool      visible;
    bool      minimized;
    bool      maximized;
    bool      custom_header; /* true if app draws its own split Libadwaita headerbar */

    Window(const char* t, AppIconId icon, int px, int py, int pw, int ph, bool custom_hdr = false);
    virtual ~Window() {}

    virtual void draw_content(Canvas& cv, int cx, int cy, int cw, int ch, bool focused) = 0;
    virtual void on_mouse_down(int lx, int ly, uint8_t button) { (void)lx; (void)ly; (void)button; }
    virtual void on_mouse_move(int lx, int ly, uint8_t buttons) { (void)lx; (void)ly; (void)buttons; }
    virtual void on_mouse_up(int lx, int ly, uint8_t button) { (void)lx; (void)ly; (void)button; }
    virtual void on_scroll(int delta) { (void)delta; }
    virtual void on_key(const key_event_t& ev) { (void)ev; }
    virtual bool on_tick(uint32_t ticks) { (void)ticks; return false; }

    void toggle_maximize(int desk_x, int desk_y, int desk_w, int desk_h);
};

#endif
