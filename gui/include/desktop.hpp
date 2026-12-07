#ifndef COS_DESKTOP_HPP
#define COS_DESKTOP_HPP

#include "theme.hpp"

enum AppIconId : uint8_t {
    ICON_SHOWCASE = 0,
    ICON_BROWSER,
    ICON_FILES,
    ICON_MUSIC,
    ICON_EDITOR,
    ICON_APPCENTER,
    ICON_SETTINGS,
    ICON_TERMINAL,
    ICON_SYSMON,
    ICON_COUNT
};

namespace cos_desktop {

void init(int scr_w, int scr_h);
void run_loop();
struct DesktopTaskInfo {
    AppIconId app;
    bool minimized;
    bool active;
};

void open_or_focus_app(AppIconId app_id);
int task_snapshot(DesktopTaskInfo* output, int capacity);
void focus_task(AppIconId app_id);
bool end_task(AppIconId app_id);
void refresh_theme();
void save_language_preference();

} // namespace cos_desktop

#endif
