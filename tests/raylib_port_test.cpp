#include <assert.h>
#include <stdint.h>
#include <stddef.h>

#include "cos_raylib_port.h"
#include "cos_gfx.hpp"
#include "cos_raylib_ui.hpp"
#include "cos_fb_backend.hpp"
#include "pit.h"
#include "vbe.h"

extern "C" void* malloc(size_t size);
extern "C" void free(void* pointer);

static uint32_t framebuffer[320 * 200];
static vbe_mode_t mode = {
    framebuffer, 0xE0000000U, 320, 200, 320U * 4U, 32, true
};
static uint32_t ticks = 100;

static bool string_equals(const char* left, const char* right) {
    if (!left || !right) return left == right;
    while (*left && *right && *left == *right) { ++left; ++right; }
    return *left == *right;
}

static bool renderer_initialized;
static void* initialized_fb;
static int initialized_width;
static int initialized_height;
static uint32_t initialized_pitch;
static uint32_t initialized_bpp;
static bool initialized_bgr;
static cos_gfx::Rect last_rect;
static uint32_t last_rgb;
static uint8_t last_opacity;
static int last_radius;
static int last_thickness;
static int last_x0, last_y0, last_x1, last_y1;
static int triangle_calls;
static float triangle_min_x, triangle_min_y, triangle_max_x, triangle_max_y;
static int textured_triangle_calls;
static int textured_width, textured_height, textured_format;
static const void* textured_pixels;
static float textured_u0, textured_v0;
static const char* last_text;
static int last_text_size;
static cos_gfx::FontFace last_font;

static void reset_triangle_capture(void) {
    triangle_calls = 0;
    triangle_min_x = 1000000.0f;
    triangle_min_y = 1000000.0f;
    triangle_max_x = -1000000.0f;
    triangle_max_y = -1000000.0f;
}

static void reset_textured_capture(void) {
    textured_triangle_calls = 0;
    textured_width = 0;
    textured_height = 0;
    textured_format = 0;
    textured_pixels = nullptr;
    textured_u0 = 0.0f;
    textured_v0 = 0.0f;
}

extern "C" const vbe_mode_t* vbe_get_mode(void) { return &mode; }
extern "C" uint32_t pit_get_ticks(void) { return ticks; }
extern "C" void pit_sleep_ms(uint32_t milliseconds) { ticks += milliseconds; }
extern "C" void* kmalloc(size_t size) { return malloc(size); }
extern "C" void kfree(void* pointer) { free(pointer); }

namespace cos_fb {
using namespace cos_gfx;

bool init(void* framebuffer_ptr, int width, int height, uint32_t pitch_bytes,
          uint32_t bits_per_pixel, bool bgr_layout) {
    renderer_initialized = true;
    initialized_fb = framebuffer_ptr;
    initialized_width = width;
    initialized_height = height;
    initialized_pitch = pitch_bytes;
    initialized_bpp = bits_per_pixel;
    initialized_bgr = bgr_layout;
    return true;
}

int screen_width() { return initialized_width; }
int screen_height() { return initialized_height; }
bool clip_intersects(Rect rect) { return rect.w > 0 && rect.h > 0; }
void invalidate_all() {}
void invalidate(Rect) {}
void paint_dirty(void (*)(void*), void*) {}
void clear(uint32_t) {}

void fill_rect(Rect rect, uint32_t rgb, uint8_t opacity) {
    last_rect = rect;
    last_rgb = rgb;
    last_opacity = opacity;
}

void fill_round_rect(Rect rect, int radius, uint32_t rgb, uint8_t opacity) {
    last_rect = rect;
    last_radius = radius;
    last_rgb = rgb;
    last_opacity = opacity;
}

void stroke_round_rect(Rect rect, int radius, uint32_t rgb, int thickness,
                       uint8_t opacity) {
    last_rect = rect;
    last_radius = radius;
    last_thickness = thickness;
    last_rgb = rgb;
    last_opacity = opacity;
}

void draw_line(int x0, int y0, int x1, int y1, uint32_t rgb,
               int thickness, uint8_t opacity) {
    last_x0 = x0;
    last_y0 = y0;
    last_x1 = x1;
    last_y1 = y1;
    last_thickness = thickness;
    last_rgb = rgb;
    last_opacity = opacity;
}

void fill_triangle(float x0, float y0, uint32_t rgb0, uint8_t alpha0,
                   float x1, float y1, uint32_t rgb1, uint8_t alpha1,
                   float x2, float y2, uint32_t rgb2, uint8_t alpha2) {
    (void)rgb1;
    (void)alpha1;
    (void)rgb2;
    (void)alpha2;
    ++triangle_calls;
    const float xs[3] = {x0, x1, x2};
    const float ys[3] = {y0, y1, y2};
    for (int i = 0; i < 3; ++i) {
        if (xs[i] < triangle_min_x) triangle_min_x = xs[i];
        if (xs[i] > triangle_max_x) triangle_max_x = xs[i];
        if (ys[i] < triangle_min_y) triangle_min_y = ys[i];
        if (ys[i] > triangle_max_y) triangle_max_y = ys[i];
    }
    last_rgb = rgb0;
    last_opacity = alpha0;
}

void fill_textured_triangle(const void* pixels, int texture_width,
                            int texture_height, int pixel_format,
                            float x0, float y0, float u0, float v0,
                            uint32_t tint0, uint8_t alpha0,
                            float x1, float y1, float u1, float v1,
                            uint32_t tint1, uint8_t alpha1,
                            float x2, float y2, float u2, float v2,
                            uint32_t tint2, uint8_t alpha2) {
    (void)x0; (void)y0; (void)x1; (void)y1; (void)u1; (void)v1;
    (void)x2; (void)y2; (void)u2; (void)v2; (void)tint1; (void)alpha1;
    (void)tint2; (void)alpha2;
    ++textured_triangle_calls;
    textured_pixels = pixels;
    textured_width = texture_width;
    textured_height = texture_height;
    textured_format = pixel_format;
    textured_u0 = u0;
    textured_v0 = v0;
    last_rgb = tint0;
    last_opacity = alpha0;
}

void draw_circle(int cx, int cy, int radius, uint32_t rgb, uint8_t opacity) {
    last_x0 = cx;
    last_y0 = cy;
    last_radius = radius;
    last_rgb = rgb;
    last_opacity = opacity;
}

void fill_vertical_gradient(Rect rect, uint32_t top_rgb, uint32_t middle_rgb,
                            uint32_t bottom_rgb, int middle_y, bool dither) {
    (void)dither;
    last_rect = rect;
    last_radius = middle_y;
    last_rgb = top_rgb;
    last_opacity = (uint8_t)(middle_rgb ^ bottom_rgb);
}

void draw_text(int x, int y, const char* utf8, int pixel_size, uint32_t rgb,
               FontFace face) {
    last_x0 = x;
    last_y0 = y;
    last_text = utf8;
    last_text_size = pixel_size;
    last_rgb = rgb;
    last_opacity = 255;
    last_font = face;
}

void draw_text_alpha(int x, int y, const char* utf8, int pixel_size,
                     uint32_t rgb, uint8_t opacity, FontFace face) {
    cos_fb::draw_text(x, y, utf8, pixel_size, rgb, face);
    last_opacity = opacity;
}

int text_width(const char* utf8, int pixel_size, FontFace face) {
    (void)utf8;
    (void)pixel_size;
    (void)face;
    return 42;
}

void draw_rgb565(const uint16_t*, int, int, int, int, int, int, bool) {}
void draw_text_rotated_cw(int x, int y, const char* text, int size,
                          uint32_t rgb, FontFace face) {
    cos_fb::draw_text(x, y, text, size, rgb, face);
}
int font_line_height(int pixel_size, FontFace face) {
    (void)pixel_size;
    (void)face;
    return 22;
}
void draw_icon(IconId, int, int, int) {}
void draw_sprite(SpriteId, int, int, int) {}
void draw_pointer(int, int, PointerShape, uint32_t) {}

} // namespace cos_fb

namespace cos_raylib_ui {
void draw_icon(cos_gfx::IconId, int, int, int, Color) {}
void draw_sprite(cos_gfx::SpriteId, int, int, int, Color) {}
void draw_pointer(int, int, cos_gfx::PointerShape, uint32_t) {}
} // namespace cos_raylib_ui

static void test_window_and_shapes(void) {
    InitWindow(320, 200, "C_OS Raylib port test");
    assert(IsWindowReady());
    assert(!WindowShouldClose());
    assert(GetScreenWidth() == 320 && GetScreenHeight() == 200);
    assert(GetRenderWidth() == 320 && GetRenderHeight() == 200);
    assert(renderer_initialized);
    assert(initialized_fb == framebuffer);
    assert(initialized_width == 320 && initialized_height == 200);
    assert(initialized_pitch == 1280 && initialized_bpp == 32 && initialized_bgr);

    Color translucent = {10, 20, 30, 128};
    reset_triangle_capture();
    DrawRectangle(3, 4, 40, 20, translucent);
    assert(triangle_calls == 0);
    assert(last_rect.x == 3 && last_rect.y == 4);
    assert(last_rect.w == 40 && last_rect.h == 20);
    assert(last_rgb == 0x0A141EU && last_opacity == 128);

    reset_triangle_capture();
    DrawRectanglePro({10.0f, 20.0f, 30.0f, 12.0f}, {0.0f, 0.0f},
                     35.0f, translucent);
    assert(triangle_calls == 2);
    assert(last_rgb == 0x0A141EU && last_opacity == 128);

    Color rounded = {1, 2, 3, 255};
    reset_triangle_capture();
    DrawRectangleRounded({4.0f, 5.0f, 30.0f, 10.0f}, 0.4f, 8, rounded);
    assert(triangle_calls > 0);
    assert(triangle_min_x >= 3.9f && triangle_min_x <= 4.1f);
    assert(triangle_max_x >= 33.9f && triangle_max_x <= 34.1f);
    assert(last_rgb == 0x010203U && last_opacity == 255);

    reset_triangle_capture();
    DrawLineEx({1.4f, 2.6f}, {7.4f, 9.6f}, 3.0f, translucent);
    assert(triangle_calls > 0);
    assert(triangle_min_x < 1.4f && triangle_max_x > 7.4f);
    assert(triangle_min_y < 2.6f && triangle_max_y > 9.6f);
    assert(last_rgb == 0x0A141EU && last_opacity == 128);

    DrawText("Raylib", 11, 12, 18, rounded);
    assert(last_x0 == 11 && last_y0 == 12);
    assert(string_equals(last_text, "Raylib"));
    assert(last_text_size == 18 && last_font == cos_gfx::FONT_REGULAR);
    assert(last_opacity == 255);
    Color translucent_text = {40, 50, 60, 128};
    DrawText("Alpha", 13, 14, 16, translucent_text);
    assert(string_equals(last_text, "Alpha") && last_opacity == 128);
    assert(MeasureText("width", 12) == 42);
    Vector2 measured = MeasureTextEx(GetFontDefault(), "height", 12.0f, 1.0f);
    assert(measured.x == 42.0f && measured.y == 22.0f);
}

static void test_legacy_facade_calls_raylib(void) {
    cos_gfx::clear(0x123456U);
    assert(last_rect.x == 0 && last_rect.y == 0);
    assert(last_rect.w == 320 && last_rect.h == 200);
    assert(last_rgb == 0x123456U && last_opacity == 255);

    reset_triangle_capture();
    cos_gfx::fill_rect({2, 3, 12, 13}, 0xABCDEFU, 200);
    assert(triangle_calls == 0);
    assert(last_rect.x == 2 && last_rect.y == 3);
    assert(last_rect.w == 12 && last_rect.h == 13);
    assert(last_rgb == 0xABCDEFU && last_opacity == 200);

    cos_gfx::draw_text(7, 8, "facade", 15, 0x654321U, cos_gfx::FONT_MEDIUM);
    assert(last_x0 == 7 && last_y0 == 8);
    assert(string_equals(last_text, "facade"));
    assert(last_text_size == 15 && last_font == cos_gfx::FONT_MEDIUM);
    assert(last_rgb == 0x654321U);

    cos_gfx::fill_round_rect({4, 5, 36, 24}, 7, 0x112233U, 210);
    assert(last_rect.x == 4 && last_rect.y == 5 &&
           last_rect.w == 36 && last_rect.h == 24);
    assert(last_radius == 7 && last_rgb == 0x112233U && last_opacity == 210);
    cos_gfx::stroke_round_rect({8, 9, 30, 20}, 6, 0xABCDEFU, 2, 180);
    assert(last_radius == 6 && last_thickness == 2 &&
           last_rgb == 0xABCDEFU && last_opacity == 180);
    cos_gfx::draw_line(1, 2, 13, 14, 0x102030U, 3, 170);
    assert(last_x0 == 1 && last_y0 == 2 && last_x1 == 13 && last_y1 == 14);
    assert(last_thickness == 3 && last_rgb == 0x102030U && last_opacity == 170);
    cos_gfx::draw_circle(19, 21, 8, 0x456789U, 160);
    assert(last_x0 == 19 && last_y0 == 21 && last_radius == 8);
    assert(last_rgb == 0x456789U && last_opacity == 160);
}

static void test_raylib_textures(void) {
    unsigned char pixels[16] = {
        255, 10, 20, 255, 30, 40, 50, 255,
        60, 70, 80, 255, 90, 100, 110, 255
    };
    Image image = {pixels, 2, 2, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    Texture2D texture = LoadTextureFromImage(image);
    assert(IsTextureValid(texture));
    assert(texture.width == 2 && texture.height == 2);
    assert(texture.format == PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    assert(texture.id > 1U);

    pixels[0] = 0; // The framebuffer texture owns an independent copy.
    reset_textured_capture();
    DrawTexturePro(texture, {0.0f, 0.0f, 2.0f, 2.0f},
                   {20.0f, 30.0f, 4.0f, 6.0f}, {0.0f, 0.0f}, 0.0f, WHITE);
    assert(textured_triangle_calls == 2);
    assert(textured_width == 2 && textured_height == 2);
    assert(textured_format == PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    assert(textured_pixels != pixels);
    assert(((const unsigned char*)textured_pixels)[0] == 255);
    assert(textured_u0 == 0.0f && textured_v0 == 0.0f);

    const unsigned char replacement[4] = {1, 2, 3, 4};
    UpdateTextureRec(texture, {1.0f, 1.0f, 1.0f, 1.0f}, replacement);
    assert(((const unsigned char*)textured_pixels)[12] == 1);
    assert(((const unsigned char*)textured_pixels)[15] == 4);

    UnloadTexture(texture);
    assert(!IsTextureValid(texture));
}

static void test_raylib_ui_helpers(void) {
    assert(cos_raylib_ui::scaled_text_size(8) == 10);
    assert(cos_raylib_ui::scaled_text_size(13) == 16);

    reset_triangle_capture();
    cos_raylib_ui::fill_rect({2, 4, 10, 8}, 0x112233U, 128);
    assert(triangle_calls == 0);
    assert(last_rect.x == 2 && last_rect.y == 4);
    assert(last_rect.w == 10 && last_rect.h == 8);
    assert(last_rgb == 0x112233U && last_opacity == 128);

    reset_triangle_capture();
    cos_raylib_ui::fill_round_rect({5, 6, 24, 16}, 4, 0x445566U, 230);
    assert(triangle_calls == 0);
    assert(last_rect.x == 5 && last_rect.y == 6 &&
           last_rect.w == 24 && last_rect.h == 16);
    assert(last_radius == 4 && last_rgb == 0x445566U && last_opacity == 230);

    cos_raylib_ui::stroke_round_rect({7, 8, 20, 14}, 5, 0x778899U, 2, 210);
    assert(last_rect.x == 7 && last_rect.y == 8);
    assert(last_radius == 5 && last_thickness == 2);
    assert(last_rgb == 0x778899U && last_opacity == 210);

    cos_raylib_ui::draw_line(2, 3, 9, 11, 0xCCAA88U, 2, 190);
    assert(last_x0 == 2 && last_y0 == 3 && last_x1 == 9 && last_y1 == 11);
    assert(last_thickness == 2 && last_rgb == 0xCCAA88U && last_opacity == 190);
    cos_raylib_ui::draw_circle(14, 15, 6, 0xAABBCCU, 180);
    assert(last_x0 == 14 && last_y0 == 15 && last_radius == 6);
    assert(last_rgb == 0xAABBCCU && last_opacity == 180);

    cos_raylib_ui::draw_text(9, 10, "Raylib UI", 16, 0xAABBCCU,
                             cos_gfx::FONT_MONO);
    assert(last_x0 == 9 && last_y0 == 10);
    assert(string_equals(last_text, "Raylib UI"));
    assert(last_text_size == 20 && last_font == cos_gfx::FONT_MONO);
    assert(last_rgb == 0xAABBCCU && last_opacity == 255);

    cos_raylib_ui::draw_text_alpha(9, 10, "Faded UI", 16, 0xAABBCCU, 96,
                                   cos_gfx::FONT_MONO);
    assert(string_equals(last_text, "Faded UI"));
    assert(last_rgb == 0xAABBCCU && last_opacity == 96);
}

static void test_keyboard_edges_and_queue(void) {
    BeginDrawing();
    cos_raylib_post_key_event('a', 'a', true, false);
    assert(IsKeyPressed(KEY_A));
    assert(IsKeyDown(KEY_A));
    assert(GetKeyPressed() == KEY_A);
    assert(GetCharPressed() == 'a');

    cos_raylib_post_key_event('a', 'a', false, false);
    assert(IsKeyReleased(KEY_A));
    assert(IsKeyUp(KEY_A));

    cos_raylib_post_key_event(0x101, 0, true, false);
    assert(IsKeyPressed(KEY_UP));
    assert(GetKeyPressed() == KEY_UP);
    cos_raylib_post_key_event(0x101, 0, false, false);
    assert(IsKeyReleased(KEY_UP));

    cos_raylib_post_key_event(0x109, 0, true, false);
    assert(IsKeyPressed(KEY_DELETE));
    assert(GetKeyPressed() == KEY_DELETE);
    cos_raylib_post_key_event(0x109, 0, false, false);
    assert(IsKeyReleased(KEY_DELETE));

    cos_raylib_post_key_event(0x110, 0, true, false);
    assert(IsKeyPressed(KEY_F1));
    cos_raylib_post_key_event(0x110, 0, false, false);

    SetExitKey(KEY_ESCAPE);
    cos_raylib_post_key_event(27, 27, true, false);
    assert(WindowShouldClose());
    cos_raylib_post_key_event(27, 27, false, false);

    cos_raylib_sync_modifiers(true, true, false);
    assert(IsKeyDown(KEY_LEFT_SHIFT));
    assert(IsKeyDown(KEY_LEFT_CONTROL));
    assert(IsKeyUp(KEY_LEFT_ALT));
    cos_raylib_sync_modifiers(false, false, false);
    assert(IsKeyReleased(KEY_LEFT_SHIFT));
    assert(IsKeyReleased(KEY_LEFT_CONTROL));

    EndDrawing();
    assert(!IsKeyPressed(KEY_A) && !IsKeyReleased(KEY_A));
    assert(GetKeyPressed() == 0 && GetCharPressed() == 0);
}

static void test_frame_pacing_and_wait(void) {
    ticks = 200;
    SetTargetFPS(100);
    BeginDrawing();
    ticks += 3;
    EndDrawing();
    assert(ticks == 210);
    const float paced_frame_error = GetFrameTime() - 0.010f;
    assert(paced_frame_error > -0.0001f && paced_frame_error < 0.0001f);

    WaitTime(0.005);
    assert(ticks == 215);
    WaitTime(-1.0);
    assert(ticks == 215);
    SetTargetFPS(0);
}

static void test_mouse_edges_and_frame_clock(void) {
    ticks = 100;
    BeginDrawing();
    cos_raylib_post_mouse_state(10, 20, 1U, 2);
    assert(GetMouseX() == 10 && GetMouseY() == 20);
    Vector2 position = GetMousePosition();
    Vector2 delta = GetMouseDelta();
    assert(position.x == 10.0f && position.y == 20.0f);
    assert(delta.x == 10.0f && delta.y == 20.0f);
    assert(IsMouseButtonPressed(MOUSE_BUTTON_LEFT));
    assert(IsMouseButtonDown(MOUSE_BUTTON_LEFT));
    assert(IsMouseButtonUp(MOUSE_BUTTON_RIGHT));
    assert(GetMouseWheelMove() == 2.0f);

    ticks = 106;
    const float frame_time_error = GetFrameTime() - 0.006f;
    const double time_error = GetTime() - 0.006;
    assert(frame_time_error > -0.0001f && frame_time_error < 0.0001f);
    assert(time_error > -0.0001 && time_error < 0.0001);
    EndDrawing();
    assert(!IsMouseButtonPressed(MOUSE_BUTTON_LEFT));
    assert(GetMouseWheelMove() == 0.0f);

    BeginDrawing();
    cos_raylib_post_mouse_state(11, 22, 1U, 0);
    delta = GetMouseDelta();
    assert(delta.x == 1.0f && delta.y == 2.0f);
    assert(IsMouseButtonDown(MOUSE_BUTTON_LEFT));
    assert(!IsMouseButtonPressed(MOUSE_BUTTON_LEFT));
    cos_raylib_post_mouse_state(11, 22, 0U, 0);
    assert(IsMouseButtonReleased(MOUSE_BUTTON_LEFT));
    assert(IsMouseButtonUp(MOUSE_BUTTON_LEFT));
    EndDrawing();
}

int main(void) {
    test_window_and_shapes();
    test_raylib_textures();
    test_legacy_facade_calls_raylib();
    test_raylib_ui_helpers();
    test_keyboard_edges_and_queue();
    test_frame_pacing_and_wait();
    test_mouse_edges_and_frame_clock();
    return 0;
}
