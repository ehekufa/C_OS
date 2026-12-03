#ifndef COS_DESKTOP_HPP
#define COS_DESKTOP_HPP

#include "window.hpp"

#define TOPBAR_H      30
#define TASKBAR_H     66
#define MAX_WINDOWS   16

namespace cos_desktop {

void init(int screen_w, int screen_h);
void run_loop();

/* App launcher helpers callable from Taskbar, AppDrawer, Files, AppCenter, ContextMenu */
void open_or_focus_app(AppIconId app_id);
void open_files_at(const char* path);
void open_editor_with_node(int node_idx);
void open_settings_page(int category_idx);
void request_redraw();

int            get_window_count();
const Window*  get_window(int idx);

} // namespace cos_desktop

#endif
