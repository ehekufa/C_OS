#ifndef COS_NATIVE_APPS_HPP
#define COS_NATIVE_APPS_HPP

#include "desktop.hpp"
#include "keyboard.h"

namespace cos_apps {

void init();
void draw(AppIconId app, int x, int y, int width, int height);
bool mouse_down(AppIconId app, int x, int y, int width, int height);
void key_event(AppIconId app, const key_event_t& event);
void scroll(AppIconId app, int delta);
void tick();
void editor_open_file(const char* path);

} // namespace cos_apps

#endif
