#ifndef COS_DESKTOP_HPP
#define COS_DESKTOP_HPP

#include "cos_lvgl.hpp"

namespace cos_desktop {

struct CosWindow {
    AppIconId app_id;
    lv_obj_t* frame;
    lv_obj_t* titlebar;
    lv_obj_t* title_lbl;
    lv_obj_t* content;
    bool      maximized;
    int32_t   saved_x, saved_y, saved_w, saved_h;
};

void init(int scr_w, int scr_h);
void run_loop();

void open_or_focus_app(AppIconId app_id);
void refresh_theme();

} // namespace cos_desktop

#endif
