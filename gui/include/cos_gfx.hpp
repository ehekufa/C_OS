#ifndef COS_GFX_HPP
#define COS_GFX_HPP

#include "types.h"

namespace cos_gfx {

struct Rect {
    int x;
    int y;
    int w;
    int h;
};

enum FontFace : uint8_t {
    FONT_REGULAR = 0,
    FONT_MEDIUM = 1,
    FONT_MONO = 2
};

enum PointerShape : uint8_t {
    POINTER_ARROW = 0,
    POINTER_HAND,
    POINTER_WAIT
};

enum IconId : uint8_t {
    ICON_START = 0,
    ICON_SHOWCASE,
    ICON_BROWSER,
    ICON_FILES,
    ICON_MUSIC,
    ICON_EDITOR,
    ICON_STORE,
    ICON_SETTINGS,
    ICON_TERMINAL,
    ICON_MONITOR,
    ICON_COUNT
};

/* Fixed 32x32 RGBA frames in gui/assets/runtime/cos_ui_sprites.rgba. */
enum SpriteId : uint8_t {
    SPRITE_CURSOR_ARROW = 0,
    SPRITE_CURSOR_HAND,
    SPRITE_CURSOR_WAIT_0,
    SPRITE_CURSOR_WAIT_7 = SPRITE_CURSOR_WAIT_0 + 7,
    SPRITE_WINDOW_CLOSE,
    SPRITE_WINDOW_MINIMIZE,
    SPRITE_WINDOW_MAXIMIZE,
    SPRITE_WINDOW_CLOSE_HOVER,
    SPRITE_WINDOW_MINIMIZE_HOVER,
    SPRITE_WINDOW_MAXIMIZE_HOVER,
    SPRITE_COUNT
};

/* Legacy C_OS compatibility API; active GUI screens submit drawing through Raylib. */
bool init(void* framebuffer, int width, int height, uint32_t pitch_bytes,
          uint32_t bits_per_pixel, bool bgr_layout);
int screen_width();
int screen_height();

void invalidate_all();
void invalidate(Rect rect);
void paint_dirty(void (*draw_scene)(void*), void* userdata);

void clear(uint32_t rgb);
void fill_rect(Rect rect, uint32_t rgb, uint8_t opacity = 255);
void fill_round_rect(Rect rect, int radius, uint32_t rgb, uint8_t opacity = 255);
void stroke_round_rect(Rect rect, int radius, uint32_t rgb, int thickness = 1,
                       uint8_t opacity = 255);
void draw_line(int x0, int y0, int x1, int y1, uint32_t rgb,
               int thickness = 1, uint8_t opacity = 255);
void draw_circle(int cx, int cy, int radius, uint32_t rgb, uint8_t opacity = 255);
void draw_rgb565(const uint16_t* pixels, int source_width, int source_height,
                 int x, int y, int width, int height, bool dither = false);
void fill_vertical_gradient(Rect rect, uint32_t top_rgb, uint32_t middle_rgb,
                            uint32_t bottom_rgb, int middle_y, bool dither = true);
void draw_text(int x, int y, const char* utf8, int pixel_size,
               uint32_t rgb, FontFace face = FONT_REGULAR);
void draw_text_rotated_cw(int x, int y, const char* utf8, int pixel_size,
                          uint32_t rgb, FontFace face = FONT_REGULAR);
int text_width(const char* utf8, int pixel_size, FontFace face = FONT_REGULAR);
int font_line_height(int pixel_size, FontFace face = FONT_REGULAR);
void draw_icon(IconId icon, int x, int y, int size);
void draw_sprite(SpriteId sprite, int x, int y, int size);
void draw_pointer(int x, int y, PointerShape shape = POINTER_ARROW,
                  uint32_t rgb = 0xFFFFFFU);

} // namespace cos_gfx

#endif
