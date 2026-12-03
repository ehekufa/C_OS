#ifndef COS_FONT_HPP
#define COS_FONT_HPP

#include "canvas.hpp"

namespace cos_font {

int  text_width(const char* str, bool mono = false);
void draw_text(Canvas& cv, int x, int y, const char* str, uint32_t color, bool bold = false, bool mono = false);
void draw_text_centered(Canvas& cv, int cx, int y, const char* str, uint32_t color, bool bold = false);
void draw_text_clipped(Canvas& cv, int x, int y, int max_w, const char* str, uint32_t color, bool bold = false);

} // namespace cos_font

#endif
