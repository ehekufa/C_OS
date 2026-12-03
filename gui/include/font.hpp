#ifndef COS_FONT_HPP
#define COS_FONT_HPP

#include "canvas.hpp"

/*
 * C_OS TrueType (.ttf) Vector Font Engine
 * Parses genuine OpenType/TrueType tables (cmap, head, hhea, hmtx, loca, glyf, kern)
 * and rasterizes quadratic Bezier outlines with 256-level subpixel anti-aliasing + glyph cache.
 */
namespace cos_font {

void init();

int  text_width(const char* str, bool mono = false, int size_px = 0);
int  text_width_bold(const char* str, int size_px = 0);

void draw_text(Canvas& cv, int x, int y, const char* str, uint32_t color,
               bool bold = false, bool mono = false, int size_px = 0);

void draw_text_centered(Canvas& cv, int cx, int y, const char* str, uint32_t color,
                        bool bold = false, int size_px = 0);

void draw_text_clipped(Canvas& cv, int x, int y, int max_w, const char* str, uint32_t color,
                       bool bold = false, int size_px = 0);

} // namespace cos_font

#endif
