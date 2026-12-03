#ifndef COS_ICONS_HPP
#define COS_ICONS_HPP

#include "canvas.hpp"

enum AppIconId {
    ICON_BROWSER = 0,
    ICON_FILES,
    ICON_MUSIC,
    ICON_EDITOR,
    ICON_APPCENTER,
    ICON_HELP,
    ICON_SETTINGS,
    ICON_TERMINAL,
    ICON_SYSMON,
    ICON_DISK,
    ICON_TRASH,
    ICON_SHOW_APPS
};

namespace cos_icons {

void draw_app_icon(Canvas& cv, int x, int y, int size, AppIconId id);
void draw_folder_icon(Canvas& cv, int x, int y, int w, int h, bool home_badge);
void draw_file_icon(Canvas& cv, int x, int y, int w, int h);
void draw_cursor(Canvas& cv, int x, int y);
void draw_settings_sidebar_glyph(Canvas& cv, int cx, int cy, int cat_idx, uint32_t col);
void draw_topbar_icons(Canvas& cv, int right_x, int cy, bool muted);

} // namespace cos_icons

#endif
