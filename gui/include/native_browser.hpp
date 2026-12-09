#ifndef COS_NATIVE_BROWSER_HPP
#define COS_NATIVE_BROWSER_HPP

#include "keyboard.h"

namespace cos_browser {

void init();
void activate();
bool tick();
bool is_loading();
void draw(int x, int y, int width, int height);
bool mouse_down(int x, int y, int width, int height);
void key_event(const key_event_t& event);
void scroll(int delta);

} // namespace cos_browser

#endif
