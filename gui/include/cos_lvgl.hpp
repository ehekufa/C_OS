#ifndef COS_LVGL_HPP
#define COS_LVGL_HPP

#include "lvgl/lvgl.h"
#include "theme.hpp"

enum AppIconId {
    ICON_MATERIAL_YOU = 0,
    ICON_BROWSER,      /* Mozilla Firefox (LVGL + PlutoVG) */
    ICON_FILES,
    ICON_MUSIC,
    ICON_EDITOR,
    ICON_APPCENTER,
    ICON_SETTINGS,
    ICON_TERMINAL,
    ICON_SYSMON
};

namespace cos_lvgl {

struct Fonts {
    lv_font_t* reg_12;
    lv_font_t* reg_14;
    lv_font_t* reg_15;
    lv_font_t* med_13;
    lv_font_t* med_15;
    lv_font_t* med_18;
    lv_font_t* med_22;
    lv_font_t* med_28;
    lv_font_t* med_34;
    lv_font_t* mono_14;
};

void             init_hal(int scr_w, int scr_h);
void             poll_scroll_wheel();
int              screen_w();
int              screen_h();
lv_display_t*    display();
lv_indev_t*      mouse_indev();
lv_indev_t*      kbd_indev();
lv_group_t*      kbd_group();
const Fonts&     fonts();
void             focus_textarea(lv_obj_t* ta);

} // namespace cos_lvgl

namespace cos_svg {

void                   init_assets(int scr_w, int scr_h);
void                   rebuild_wallpaper(int scr_w, int scr_h, int wp_idx, bool dark_mode);

const lv_image_dsc_t*  wallpaper_img();
const lv_image_dsc_t*  start_icon_24();
const lv_image_dsc_t*  cursor_img();

const lv_image_dsc_t*  android_splash_96();
const lv_image_dsc_t*  firefox_logo_76();
const lv_image_dsc_t*  firefox_logo_24();
const lv_image_dsc_t*  firefox_logo_18();

const lv_image_dsc_t*  app_icon_40(AppIconId id);
const lv_image_dsc_t*  folder_icon_44(bool home_badge);

const lv_image_dsc_t*  shield_18();
const lv_image_dsc_t*  lock_16();
const lv_image_dsc_t*  star_18(bool filled);

} // namespace cos_svg

namespace cos_apps {

void build_material_you(lv_obj_t* content_root);
void restyle_material_you();

void build_firefox(lv_obj_t* content_root);
void firefox_navigate(const char* url);
void restyle_firefox();

void build_settings(lv_obj_t* content_root);
void restyle_settings();

void build_files(lv_obj_t* content_root);
void restyle_files();

void build_terminal(lv_obj_t* content_root);
void restyle_terminal();

void build_editor(lv_obj_t* content_root);
void editor_open_file(const char* path);
void restyle_editor();

void build_sysmon(lv_obj_t* content_root);
void restyle_sysmon();

void build_appcenter(lv_obj_t* content_root);
void restyle_appcenter();

void build_music(lv_obj_t* content_root);
void restyle_music();

} // namespace cos_apps

#endif
