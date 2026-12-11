#ifndef COS_RAYLIB_UI_HPP
#define COS_RAYLIB_UI_HPP

#include "cos_gfx.hpp"
#include "cos_fb_backend.hpp"
#include "cos_raylib_port.h"

/*
 * Small C_OS conveniences for the native software UI. Rounded rectangles,
 * strokes, lines and circles use coverage-aware signed-distance rasterization;
 * axis-aligned fills and text still use Raylib's public 2D API.
 */
namespace cos_raylib_ui {

inline Color color(uint32_t rgb, uint8_t alpha = 255) {
    return {(unsigned char)(rgb >> 16), (unsigned char)(rgb >> 8),
            (unsigned char)rgb, alpha};
}

inline Font font(cos_gfx::FontFace face = cos_gfx::FONT_REGULAR) {
    Font result = GetFontDefault();
    if (face > cos_gfx::FONT_MONO) face = cos_gfx::FONT_REGULAR;
    result.texture.id = 0xC050U + (unsigned int)face;
    return result;
}

inline void clear(uint32_t rgb) {
    ClearBackground(color(rgb));
}

inline void fill_rect(cos_gfx::Rect rect, uint32_t rgb, uint8_t alpha = 255) {
    DrawRectangleRec({(float)rect.x, (float)rect.y,
                      (float)rect.w, (float)rect.h}, color(rgb, alpha));
}

inline void fill_round_rect(cos_gfx::Rect rect, int radius, uint32_t rgb,
                            uint8_t alpha = 255) {
    cos_fb::fill_round_rect(rect, radius, rgb, alpha);
}

inline void stroke_round_rect(cos_gfx::Rect rect, int radius, uint32_t rgb,
                              int thickness = 1, uint8_t alpha = 255) {
    cos_fb::stroke_round_rect(rect, radius, rgb, thickness, alpha);
}

inline void draw_line(int x0, int y0, int x1, int y1, uint32_t rgb,
                      int thickness = 1, uint8_t alpha = 255) {
    cos_fb::draw_line(x0, y0, x1, y1, rgb, thickness, alpha);
}

inline void draw_circle(int x, int y, int radius, uint32_t rgb,
                        uint8_t alpha = 255) {
    cos_fb::draw_circle(x, y, radius, rgb, alpha);
}

inline void fill_vertical_gradient(cos_gfx::Rect rect, uint32_t top_rgb,
                                   uint32_t middle_rgb, uint32_t bottom_rgb,
                                   int middle_y, bool dither = false) {
    (void)dither; // Raylib's interpolated triangles replace the legacy dither pass.
    if (rect.w <= 0 || rect.h <= 0) return;
    if (middle_y < 0) middle_y = 0;
    if (middle_y >= rect.h) middle_y = rect.h - 1;
    if (middle_y > 0) {
        DrawRectangleGradientV(rect.x, rect.y, rect.w, middle_y + 1,
                               color(top_rgb), color(middle_rgb));
    }
    if (middle_y + 1 < rect.h) {
        DrawRectangleGradientV(rect.x, rect.y + middle_y, rect.w,
                               rect.h - middle_y, color(middle_rgb),
                               color(bottom_rgb));
    }
}

/* Enlarge UI typography by 25%; keep drawing and layout measurements in sync. */
static constexpr int TEXT_SCALE_NUMERATOR = 5;
static constexpr int TEXT_SCALE_DENOMINATOR = 4;

inline int scaled_text_size(int size) {
    if (size <= 0) return size;
    return (size * TEXT_SCALE_NUMERATOR + TEXT_SCALE_DENOMINATOR / 2) /
           TEXT_SCALE_DENOMINATOR;
}

inline void draw_text(int x, int y, const char* text, int size, uint32_t rgb,
                      cos_gfx::FontFace face = cos_gfx::FONT_REGULAR) {
    if (!text || size <= 0) return;
    const int render_size = scaled_text_size(size);
    DrawTextEx(font(face), text, {(float)x, (float)y}, (float)render_size, 0.0f,
               color(rgb));
}

inline void draw_text_alpha(int x, int y, const char* text, int size,
                            uint32_t rgb, uint8_t opacity,
                            cos_gfx::FontFace face = cos_gfx::FONT_REGULAR) {
    if (opacity == 255) {
        cos_raylib_ui::draw_text(x, y, text, size, rgb, face);
        return;
    }
    if (!text || size <= 0 || opacity == 0) return;
    const int render_size = scaled_text_size(size);
    DrawTextEx(font(face), text, {(float)x, (float)y}, (float)render_size, 0.0f,
               color(rgb, opacity));
}

inline int text_width(const char* text, int size,
                      cos_gfx::FontFace face = cos_gfx::FONT_REGULAR) {
    if (!text || size <= 0) return 0;
    const int render_size = scaled_text_size(size);
    return (int)(MeasureTextEx(font(face), text, (float)render_size, 0.0f).x + 0.5f);
}

inline int font_line_height(int size,
                            cos_gfx::FontFace face = cos_gfx::FONT_REGULAR) {
    if (size <= 0) return 0;
    const int render_size = scaled_text_size(size);
    return (int)(MeasureTextEx(font(face), "Ag", (float)render_size, 0.0f).y + 0.5f);
}

/* C_OS damage tracking around Raylib calls; it does not rasterize UI content. */
void invalidate_all();
void invalidate(cos_gfx::Rect rect);
bool clip_intersects(cos_gfx::Rect rect);
inline bool push_clip(cos_gfx::Rect rect) { return cos_fb::push_clip(rect); }
inline void pop_clip() { cos_fb::pop_clip(); }
void paint_dirty(void (*draw_scene)(void*), void* userdata);

Texture2D icon_texture(cos_gfx::IconId icon);
Texture2D sprite_texture(cos_gfx::SpriteId sprite);
void draw_icon(cos_gfx::IconId icon, int x, int y, int size, Color tint = WHITE);
void draw_sprite(cos_gfx::SpriteId sprite, int x, int y, int size, Color tint = WHITE);
void draw_pointer(int x, int y, cos_gfx::PointerShape shape = cos_gfx::POINTER_ARROW,
                  uint32_t rgb = 0xFFFFFFU);
void draw_pointer(int x, int y, cos_gfx::PointerShape shape,
                  uint32_t rgb, int size);

} // namespace cos_raylib_ui

#endif /* COS_RAYLIB_UI_HPP */
