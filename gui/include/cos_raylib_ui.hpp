#ifndef COS_RAYLIB_UI_HPP
#define COS_RAYLIB_UI_HPP

#include "cos_gfx.hpp"
#include "cos_raylib_port.h"

/*
 * Small C_OS conveniences layered on Raylib's public 2D API. These helpers
 * retain C_OS's integer RGB/theme conventions, but every draw is submitted via
 * Raylib calls and the software rlgl framebuffer adapter.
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

inline float roundness(cos_gfx::Rect rect, int radius) {
    const int short_side = rect.w < rect.h ? rect.w : rect.h;
    if (short_side <= 0 || radius <= 0) return 0.0f;
    return (float)radius * 2.0f / (float)short_side;
}

inline void fill_round_rect(cos_gfx::Rect rect, int radius, uint32_t rgb,
                            uint8_t alpha = 255) {
    DrawRectangleRounded({(float)rect.x, (float)rect.y,
                          (float)rect.w, (float)rect.h},
                         roundness(rect, radius), 8, color(rgb, alpha));
}

inline void stroke_round_rect(cos_gfx::Rect rect, int radius, uint32_t rgb,
                              int thickness = 1, uint8_t alpha = 255) {
    DrawRectangleRoundedLinesEx({(float)rect.x, (float)rect.y,
                                 (float)rect.w, (float)rect.h},
                                roundness(rect, radius), 8, (float)thickness,
                                color(rgb, alpha));
}

inline void draw_line(int x0, int y0, int x1, int y1, uint32_t rgb,
                      int thickness = 1, uint8_t alpha = 255) {
    DrawLineEx({(float)x0, (float)y0}, {(float)x1, (float)y1},
               (float)thickness, color(rgb, alpha));
}

inline void draw_circle(int x, int y, int radius, uint32_t rgb,
                        uint8_t alpha = 255) {
    DrawCircle(x, y, (float)radius, color(rgb, alpha));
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

/* Compact labels get a stronger boost; larger text retains the existing 25% scale. */
static constexpr int SMALL_TEXT_MAX_SIZE = 12;
static constexpr int SMALL_TEXT_SCALE_NUMERATOR = 3;
static constexpr int SMALL_TEXT_SCALE_DENOMINATOR = 2;
static constexpr int TEXT_SCALE_NUMERATOR = 5;
static constexpr int TEXT_SCALE_DENOMINATOR = 4;

inline int scaled_text_size(int size) {
    if (size <= 0) return size;
    if (size <= SMALL_TEXT_MAX_SIZE) {
        return (size * SMALL_TEXT_SCALE_NUMERATOR +
                SMALL_TEXT_SCALE_DENOMINATOR / 2) / SMALL_TEXT_SCALE_DENOMINATOR;
    }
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
