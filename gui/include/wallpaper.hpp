#ifndef COS_WALLPAPER_HPP
#define COS_WALLPAPER_HPP

#include "canvas.hpp"

#define WALLPAPER_COUNT 11
#define THUMB_W 118
#define THUMB_H 76

namespace cos_wallpaper {

void init(int screen_w, int screen_h);
void set_active(int idx);
int  get_active();
const uint32_t* get_desktop_buffer();
const uint32_t* get_thumbnail(int idx);
const char*     get_name(int idx);

} // namespace cos_wallpaper

#endif
