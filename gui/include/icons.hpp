#ifndef COS_ICONS_HPP
#define COS_ICONS_HPP

#include "canvas.hpp"

#define CURSOR_SIZE 28

enum AppIconId {
    ICON_MATERIAL_YOU = 0,
    ICON_BROWSER,      /* Mozilla Firefox Vector Browser */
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

enum WinBtnType {
    WINBTN_MINIMIZE = 0,
    WINBTN_MAXIMIZE = 1,
    WINBTN_CLOSE    = 2
};

namespace cos_icons {

void draw_app_icon(Canvas& cv, int x, int y, int size, AppIconId id);
void draw_firefox_logo(Canvas& cv, int x, int y, int size);
void draw_android_svg(Canvas& cv, int x, int y, int size, uint32_t col);
void draw_folder_icon(Canvas& cv, int x, int y, int w, int h, bool home_badge);
void draw_file_icon(Canvas& cv, int x, int y, int w, int h);
void draw_cursor(Canvas& cv, int x, int y);
void draw_window_button(Canvas& cv, int cx, int cy, WinBtnType type, uint32_t bg_col, uint32_t fg_col);
void draw_settings_sidebar_glyph(Canvas& cv, int cx, int cy, int cat_idx, uint32_t col);
void draw_topbar_icons(Canvas& cv, int right_x, int cy, bool muted, uint32_t fg_col = 0xFFEAEAEFU);
void draw_android_nav_glyph(Canvas& cv, int cx, int cy, int nav_type, uint32_t col);

} // namespace cos_icons

#endif
