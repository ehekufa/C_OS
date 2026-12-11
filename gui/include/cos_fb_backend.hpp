#ifndef COS_FB_BACKEND_HPP
#define COS_FB_BACKEND_HPP

#include "cos_gfx.hpp"

/* Private software rasterizer behind the C_OS Raylib platform adapter. */
namespace cos_fb {

bool init(void* framebuffer, int width, int height, uint32_t pitch_bytes,
          uint32_t bits_per_pixel, bool bgr_layout);
int screen_width();
int screen_height();
/* True when a rectangle overlaps the current damage/content clip. */
bool clip_intersects(cos_gfx::Rect rect);
/* Stack a client-area clip; true means a matching pop_clip() is required. */
bool push_clip(cos_gfx::Rect rect);
void pop_clip();
void invalidate_all();
void invalidate(cos_gfx::Rect rect);
void paint_dirty(void (*draw_scene)(void*), void* userdata);
void fill_rect(cos_gfx::Rect rect, uint32_t rgb, uint8_t opacity);
/* Signed-distance framebuffer primitives: rounded vector edges are 4x coverage AA. */
void fill_round_rect(cos_gfx::Rect rect, int radius, uint32_t rgb,
                     uint8_t opacity);
void stroke_round_rect(cos_gfx::Rect rect, int radius, uint32_t rgb,
                       int thickness, uint8_t opacity);
void draw_line(int x0, int y0, int x1, int y1, uint32_t rgb,
               int thickness, uint8_t opacity);
void draw_circle(int cx, int cy, int radius, uint32_t rgb, uint8_t opacity);
void fill_triangle(float x0, float y0, uint32_t rgb0, uint8_t alpha0,
                   float x1, float y1, uint32_t rgb1, uint8_t alpha1,
                   float x2, float y2, uint32_t rgb2, uint8_t alpha2);
void fill_textured_triangle(const void* pixels, int texture_width, int texture_height,
                            int pixel_format,
                            float x0, float y0, float u0, float v0,
                            uint32_t tint0, uint8_t alpha0,
                            float x1, float y1, float u1, float v1,
                            uint32_t tint1, uint8_t alpha1,
                            float x2, float y2, float u2, float v2,
                            uint32_t tint2, uint8_t alpha2);
void draw_text(int x, int y, const char* utf8, int pixel_size,
               uint32_t rgb, cos_gfx::FontFace face);
void draw_text_alpha(int x, int y, const char* utf8, int pixel_size,
                     uint32_t rgb, uint8_t opacity, cos_gfx::FontFace face);
void draw_text_rotated_cw(int x, int y, const char* utf8, int pixel_size,
                          uint32_t rgb, cos_gfx::FontFace face);
int text_width(const char* utf8, int pixel_size, cos_gfx::FontFace face);
int font_line_height(int pixel_size, cos_gfx::FontFace face);

} // namespace cos_fb

#endif /* COS_FB_BACKEND_HPP */
