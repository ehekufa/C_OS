/*
 * C_OS framebuffer/input port for the Raylib 5.5 public API.
 *
 * This is a freestanding platform adapter, not the desktop GLFW/OpenGL
 * backend. It implements the Raylib 2D drawing, in-memory texture, C_OS font,
 * frame/clock, and PS/2 input calls used by the visible interface. Unsupported
 * Raylib modules remain undefined so accidental 3D/GPU/audio use fails at link time.
 */
#include "cos_raylib_port.h"
#include "rlgl.h"

extern "C" bool cos_raylib_fb_texture_valid(unsigned int id);
extern "C" float fabsf(float value);
extern "C" float fmodf(float value, float divisor);
extern "C" float sinf(float value);
extern "C" float cosf(float value);

/* Preserve Raylib's enum values before keyboard.h defines legacy KEY_* macros. */
static constexpr int RL_KEY_UP_VALUE = KEY_UP;
static constexpr int RL_KEY_DOWN_VALUE = KEY_DOWN;
static constexpr int RL_KEY_LEFT_VALUE = KEY_LEFT;
static constexpr int RL_KEY_RIGHT_VALUE = KEY_RIGHT;
static constexpr int RL_KEY_HOME_VALUE = KEY_HOME;
static constexpr int RL_KEY_END_VALUE = KEY_END;
static constexpr int RL_KEY_DELETE_VALUE = KEY_DELETE;
static constexpr int RL_KEY_F1_VALUE = KEY_F1;
static constexpr int RL_KEY_F2_VALUE = KEY_F2;
static constexpr int RL_KEY_F3_VALUE = KEY_F3;
static constexpr int RL_KEY_F4_VALUE = KEY_F4;
static constexpr int RL_KEY_PAGE_UP_VALUE = KEY_PAGE_UP;
static constexpr int RL_KEY_PAGE_DOWN_VALUE = KEY_PAGE_DOWN;

#include "keyboard.h"
#include "mouse.h"
#include "cos_gfx.hpp"
#include "cos_raylib_ui.hpp"
#include "cos_fb_backend.hpp"
#include "vbe.h"
#include "pit.h"

namespace {

static constexpr int KEY_STATE_COUNT = 512;
static constexpr int INPUT_QUEUE_CAPACITY = 32;

static bool g_window_ready;
static bool g_drawing;
static bool g_cursor_hidden;
static int g_width;
static int g_height;
static uint32_t g_start_tick;
static uint32_t g_frame_start_tick;
static uint32_t g_last_frame_ticks;
static uint32_t g_fps_window_tick;
static uint32_t g_fps_frames;
static int g_fps;
static int g_target_fps;
static int g_exit_key = KEY_ESCAPE;

static bool g_key_down[KEY_STATE_COUNT];
static bool g_key_pressed[KEY_STATE_COUNT];
static bool g_key_released[KEY_STATE_COUNT];
static int g_key_queue[INPUT_QUEUE_CAPACITY];
static int g_key_queue_head;
static int g_key_queue_count;
static int g_char_queue[INPUT_QUEUE_CAPACITY];
static int g_char_queue_head;
static int g_char_queue_count;

static int g_mouse_x;
static int g_mouse_y;
static int g_mouse_dx;
static int g_mouse_dy;
static unsigned int g_mouse_buttons;
static unsigned int g_mouse_pressed;
static unsigned int g_mouse_released;
static int g_mouse_wheel;

static unsigned int rgb(Color color) {
    return ((unsigned int)color.r << 16) |
           ((unsigned int)color.g << 8) |
           (unsigned int)color.b;
}

static int clamp_round(float value) {
    if (value >= 0.0f) return (int)(value + 0.5f);
    return (int)(value - 0.5f);
}

static int min_i(int a, int b) { return a < b ? a : b; }

static void queue_value(int* queue, int* head, int* count, int value) {
    if (!queue || !head || !count || *count >= INPUT_QUEUE_CAPACITY) return;
    int tail = (*head + *count) % INPUT_QUEUE_CAPACITY;
    queue[tail] = value;
    ++*count;
}

static int pop_value(int* queue, int* head, int* count) {
    if (!queue || !head || !count || *count <= 0) return 0;
    int value = queue[*head];
    *head = (*head + 1) % INPUT_QUEUE_CAPACITY;
    --*count;
    return value;
}

static void set_key_state(int key, bool down, bool add_to_queue) {
    if (key <= KEY_NULL || key >= KEY_STATE_COUNT) return;
    const bool was_down = g_key_down[key];
    if (down && !was_down) {
        g_key_pressed[key] = true;
        if (add_to_queue) queue_value(g_key_queue, &g_key_queue_head,
                                      &g_key_queue_count, key);
    } else if (!down && was_down) {
        g_key_released[key] = true;
    }
    g_key_down[key] = down;
}

static int key_from_ascii(int ch) {
    if (ch >= 'a' && ch <= 'z') return ch - 'a' + 'A';
    if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) return ch;
    switch (ch) {
        case '\b': return KEY_BACKSPACE;
        case '\t': return KEY_TAB;
        case '\n': return KEY_ENTER;
        case 27: return KEY_ESCAPE;
        case '\'': return KEY_APOSTROPHE;
        case ',': return KEY_COMMA;
        case '-': return KEY_MINUS;
        case '.': return KEY_PERIOD;
        case '/': return KEY_SLASH;
        case ';': return KEY_SEMICOLON;
        case '=': return KEY_EQUAL;
        case '[': return KEY_LEFT_BRACKET;
        case '\\': return KEY_BACKSLASH;
        case ']': return KEY_RIGHT_BRACKET;
        case '`': return KEY_GRAVE;
        case ' ': return KEY_SPACE;
        case '!': return KEY_ONE;
        case '@': return KEY_TWO;
        case '#': return KEY_THREE;
        case '$': return KEY_FOUR;
        case '%': return KEY_FIVE;
        case '^': return KEY_SIX;
        case '&': return KEY_SEVEN;
        case '*': return KEY_EIGHT;
        case '(': return KEY_NINE;
        case ')': return KEY_ZERO;
        case '_': return KEY_MINUS;
        case '+': return KEY_EQUAL;
        case '{': return KEY_LEFT_BRACKET;
        case '}': return KEY_RIGHT_BRACKET;
        case '|': return KEY_BACKSLASH;
        case ':': return KEY_SEMICOLON;
        case '"': return KEY_APOSTROPHE;
        case '<': return KEY_COMMA;
        case '>': return KEY_PERIOD;
        case '?': return KEY_SLASH;
        case '~': return KEY_GRAVE;
        default: return KEY_NULL;
    }
}

static int key_from_kernel(int key, int ascii) {
    switch (key) {
        case KEY_UP: return RL_KEY_UP_VALUE;
        case KEY_DOWN: return RL_KEY_DOWN_VALUE;
        case KEY_LEFT: return RL_KEY_LEFT_VALUE;
        case KEY_RIGHT: return RL_KEY_RIGHT_VALUE;
        case KEY_HOME: return RL_KEY_HOME_VALUE;
        case KEY_END: return RL_KEY_END_VALUE;
        case KEY_PGUP: return RL_KEY_PAGE_UP_VALUE;
        case KEY_PGDN: return RL_KEY_PAGE_DOWN_VALUE;
        case KEY_DELETE: return RL_KEY_DELETE_VALUE;
        case KEY_F1: return RL_KEY_F1_VALUE;
        case KEY_F2: return RL_KEY_F2_VALUE;
        case KEY_F3: return RL_KEY_F3_VALUE;
        case KEY_F4: return RL_KEY_F4_VALUE;
        case KEY_SUPER: return KEY_LEFT_SUPER;
        default: break;
    }
    return key_from_ascii(ascii ? ascii : key);
}

static unsigned int mouse_button_mask(int button) {
    switch (button) {
        case MOUSE_BUTTON_LEFT: return 1U;
        case MOUSE_BUTTON_RIGHT: return 2U;
        case MOUSE_BUTTON_MIDDLE: return 4U;
        default: return 0U;
    }
}

static bool key_valid(int key) {
    return key > KEY_NULL && key < KEY_STATE_COUNT;
}

static cos_gfx::FontFace font_face_from_handle(Font font) {
    switch (font.texture.id) {
        case 0xC051U: return cos_gfx::FONT_MEDIUM;
        case 0xC052U: return cos_gfx::FONT_MONO;
        default: return cos_gfx::FONT_REGULAR;
    }
}

static Font font_handle_for_face(cos_gfx::FontFace face) {
    Font font = {};
    font.baseSize = 14;
    if (face > cos_gfx::FONT_MONO) face = cos_gfx::FONT_REGULAR;
    font.texture.id = 0xC050U + (unsigned int)face;
    return font;
}

} // namespace

extern "C" {

void InitWindow(int width, int height, const char* title) {
    (void)title;
    const vbe_mode_t* mode = vbe_get_mode();
    if (!mode || !mode->fb_ptr || mode->width < 1U || mode->height < 1U) {
        g_window_ready = false;
        return;
    }

    int target_width = width > 0 ? width : (int)mode->width;
    int target_height = height > 0 ? height : (int)mode->height;
    if (target_width > (int)mode->width || target_height > (int)mode->height) {
        target_width = (int)mode->width;
        target_height = (int)mode->height;
    }
    g_window_ready = cos_fb::init(mode->fb_ptr, target_width, target_height,
                                   mode->pitch, mode->bpp, mode->is_bgr);
    if (!g_window_ready) return;

    g_width = target_width;
    g_height = target_height;
    g_start_tick = pit_get_ticks();
    g_frame_start_tick = g_start_tick;
    g_last_frame_ticks = 1;
    g_fps_window_tick = g_start_tick;
    g_fps_frames = 0;
    g_fps = 0;
    g_target_fps = 0;
    g_drawing = false;
}

void CloseWindow(void) {
    /* The framebuffer is owned by the kernel/VBE driver and is not released. */
    g_drawing = false;
    g_window_ready = false;
}

bool WindowShouldClose(void) {
    return g_window_ready && g_exit_key > KEY_NULL &&
           g_exit_key < KEY_STATE_COUNT && g_key_pressed[g_exit_key];
}
bool IsWindowReady(void) { return g_window_ready; }
bool IsWindowFullscreen(void) { return true; }
bool IsWindowHidden(void) { return false; }
bool IsWindowMinimized(void) { return false; }
bool IsWindowMaximized(void) { return false; }
bool IsWindowFocused(void) { return g_window_ready; }
bool IsWindowResized(void) { return false; }
int GetScreenWidth(void) { return g_window_ready ? g_width : 0; }
int GetScreenHeight(void) { return g_window_ready ? g_height : 0; }
int GetRenderWidth(void) { return GetScreenWidth(); }
int GetRenderHeight(void) { return GetScreenHeight(); }

void BeginDrawing(void) {
    if (!g_window_ready || g_drawing) return;
    g_frame_start_tick = pit_get_ticks();
    g_drawing = true;
}

void EndDrawing(void) {
    if (!g_window_ready || !g_drawing) return;
    uint32_t now = pit_get_ticks();
    uint32_t elapsed = now - g_frame_start_tick;
    if (g_target_fps > 0) {
        uint32_t target_ticks = 1000U / (uint32_t)g_target_fps;
        if (!target_ticks) target_ticks = 1U;
        if (target_ticks > elapsed) {
            pit_sleep_ms(target_ticks - elapsed);
            now = pit_get_ticks();
            elapsed = now - g_frame_start_tick;
        }
    }
    g_last_frame_ticks = elapsed ? elapsed : 1U;
    g_drawing = false;

    ++g_fps_frames;
    if ((uint32_t)(now - g_fps_window_tick) >= 1000U) {
        uint32_t elapsed = now - g_fps_window_tick;
        g_fps = elapsed ? (int)(g_fps_frames * 1000U / elapsed) : 0;
        g_fps_frames = 0;
        g_fps_window_tick = now;
    }

    for (int i = 0; i < KEY_STATE_COUNT; ++i) {
        g_key_pressed[i] = false;
        g_key_released[i] = false;
    }
    g_key_queue_head = 0;
    g_key_queue_count = 0;
    g_char_queue_head = 0;
    g_char_queue_count = 0;
    g_mouse_pressed = 0;
    g_mouse_released = 0;
    g_mouse_wheel = 0;
    g_mouse_dx = 0;
    g_mouse_dy = 0;
}

void ClearBackground(Color color) {
    if (!g_window_ready) return;
    cos_fb::fill_rect({0, 0, g_width, g_height}, rgb(color), color.a);
}

void DrawText(const char* text, int posX, int posY, int fontSize, Color color) {
    if (!g_window_ready || !text || fontSize <= 0) return;
    cos_fb::draw_text(posX, posY, text, fontSize, rgb(color), cos_gfx::FONT_REGULAR);
}

int MeasureText(const char* text, int fontSize) {
    if (!g_window_ready || !text || fontSize <= 0) return 0;
    return cos_fb::text_width(text, fontSize, cos_gfx::FONT_REGULAR);
}

Font GetFontDefault(void) {
    return font_handle_for_face(cos_gfx::FONT_REGULAR);
}

void DrawTextEx(Font font, const char* text, Vector2 position,
                float fontSize, float spacing, Color tint) {
    (void)spacing;
    const int size = clamp_round(fontSize);
    if (!g_window_ready || !text || size <= 0) return;
    cos_fb::draw_text(clamp_round(position.x), clamp_round(position.y), text,
                      size, rgb(tint), font_face_from_handle(font));
}

void DrawTextPro(Font font, const char* text, Vector2 position, Vector2 origin,
                 float rotation, float fontSize, float spacing, Color tint) {
    const int size = clamp_round(fontSize);
    if (!g_window_ready || !text || size <= 0) return;
    if (fabsf(rotation) < 0.001f) {
        DrawTextEx(font, text, position, fontSize, spacing, tint);
    } else {
        float normalized = fmodf(rotation, 360.0f);
        if (normalized < 0.0f) normalized += 360.0f;
        if (fabsf(normalized - 90.0f) < 0.001f &&
            fabsf(origin.x) < 0.001f && fabsf(origin.y) < 0.001f) {
            cos_fb::draw_text_rotated_cw(clamp_round(position.x),
                                         clamp_round(position.y), text, size,
                                         rgb(tint), font_face_from_handle(font));
        }
    }
}

Vector2 MeasureTextEx(Font font, const char* text, float fontSize, float spacing) {
    (void)spacing;
    const int size = clamp_round(fontSize);
    const cos_gfx::FontFace face = font_face_from_handle(font);
    Vector2 result = {
        (float)cos_fb::text_width(text, size, face),
        (float)cos_fb::font_line_height(size, face)
    };
    return result;
}

Texture2D LoadTextureFromImage(Image image) {
    Texture2D texture = {};
    if (!image.data || image.width <= 0 || image.height <= 0) return texture;
    texture.id = rlLoadTexture(image.data, image.width, image.height,
                               image.format, 1);
    if (!texture.id) return {};
    texture.width = image.width;
    texture.height = image.height;
    texture.mipmaps = 1;
    texture.format = image.format;
    return texture;
}

bool IsTextureValid(Texture2D texture) {
    return texture.id != 0U && texture.width > 0 && texture.height > 0 &&
           cos_raylib_fb_texture_valid(texture.id);
}

void UnloadTexture(Texture2D texture) {
    if (texture.id > 1U) rlUnloadTexture(texture.id);
}

void UpdateTexture(Texture2D texture, const void* pixels) {
    if (IsTextureValid(texture) && pixels)
        rlUpdateTexture(texture.id, 0, 0, texture.width, texture.height,
                        texture.format, pixels);
}

void UpdateTextureRec(Texture2D texture, Rectangle rec, const void* pixels) {
    if (!IsTextureValid(texture) || !pixels || rec.width <= 0.0f || rec.height <= 0.0f)
        return;
    const int x = clamp_round(rec.x);
    const int y = clamp_round(rec.y);
    const int width = clamp_round(rec.width);
    const int height = clamp_round(rec.height);
    rlUpdateTexture(texture.id, x, y, width, height, texture.format, pixels);
}

void GenTextureMipmaps(Texture2D* texture) {
    if (texture && IsTextureValid(*texture)) texture->mipmaps = 1;
}

void SetTextureFilter(Texture2D texture, int filter) {
    (void)texture;
    (void)filter; // The framebuffer sampler currently uses point filtering.
}

void SetTextureWrap(Texture2D texture, int wrap) {
    (void)texture;
    (void)wrap; // Coordinates are clamped at the framebuffer texture sampler.
}

void DrawTexturePro(Texture2D texture, Rectangle source, Rectangle dest,
                    Vector2 origin, float rotation, Color tint) {
    if (!IsTextureValid(texture) || source.width == 0.0f || source.height == 0.0f ||
        dest.width == 0.0f || dest.height == 0.0f) return;

    const float angle = rotation * 0.01745329251994329577f;
    const float cosine = cosf(angle);
    const float sine = sinf(angle);
    const float pivot_x = dest.x + origin.x;
    const float pivot_y = dest.y + origin.y;
    const float left = -origin.x;
    const float top = -origin.y;
    const float right = dest.width - origin.x;
    const float bottom = dest.height - origin.y;
    const float local_x[4] = {left, left, right, right};
    const float local_y[4] = {top, bottom, bottom, top};
    const float tex_u[4] = {
        source.x / (float)texture.width,
        source.x / (float)texture.width,
        (source.x + source.width) / (float)texture.width,
        (source.x + source.width) / (float)texture.width
    };
    const float tex_v[4] = {
        source.y / (float)texture.height,
        (source.y + source.height) / (float)texture.height,
        (source.y + source.height) / (float)texture.height,
        source.y / (float)texture.height
    };

    rlSetTexture(texture.id);
    rlBegin(RL_QUADS);
    rlColor4ub(tint.r, tint.g, tint.b, tint.a);
    for (int i = 0; i < 4; ++i) {
        const float x = pivot_x + local_x[i] * cosine - local_y[i] * sine;
        const float y = pivot_y + local_x[i] * sine + local_y[i] * cosine;
        rlTexCoord2f(tex_u[i], tex_v[i]);
        rlVertex2f(x, y);
    }
    rlEnd();
    rlSetTexture(0);
}

void DrawTexture(Texture2D texture, int posX, int posY, Color tint) {
    DrawTexturePro(texture, {0.0f, 0.0f, (float)texture.width,
                             (float)texture.height},
                   {(float)posX, (float)posY, (float)texture.width,
                    (float)texture.height},
                   {0.0f, 0.0f}, 0.0f, tint);
}

void DrawTextureV(Texture2D texture, Vector2 position, Color tint) {
    DrawTexturePro(texture, {0.0f, 0.0f, (float)texture.width,
                             (float)texture.height},
                   {position.x, position.y, (float)texture.width,
                    (float)texture.height},
                   {0.0f, 0.0f}, 0.0f, tint);
}

void DrawTextureEx(Texture2D texture, Vector2 position, float rotation,
                   float scale, Color tint) {
    if (scale <= 0.0f) return;
    DrawTexturePro(texture, {0.0f, 0.0f, (float)texture.width,
                             (float)texture.height},
                   {position.x, position.y, (float)texture.width * scale,
                    (float)texture.height * scale},
                   {0.0f, 0.0f}, rotation, tint);
}

void DrawTextureRec(Texture2D texture, Rectangle source, Vector2 position,
                    Color tint) {
    DrawTexturePro(texture, source,
                   {position.x, position.y, fabsf(source.width),
                    fabsf(source.height)},
                   {0.0f, 0.0f}, 0.0f, tint);
}

void SetExitKey(int key) { g_exit_key = key; }

bool IsKeyPressed(int key) { return key_valid(key) && g_key_pressed[key]; }
bool IsKeyPressedRepeat(int key) { return IsKeyPressed(key); }
bool IsKeyDown(int key) { return key_valid(key) && g_key_down[key]; }
bool IsKeyReleased(int key) { return key_valid(key) && g_key_released[key]; }
bool IsKeyUp(int key) { return !IsKeyDown(key); }
int GetKeyPressed(void) { return pop_value(g_key_queue, &g_key_queue_head, &g_key_queue_count); }
int GetCharPressed(void) { return pop_value(g_char_queue, &g_char_queue_head, &g_char_queue_count); }

bool IsMouseButtonPressed(int button) {
    unsigned int mask = mouse_button_mask(button);
    return mask && (g_mouse_pressed & mask) != 0;
}
bool IsMouseButtonDown(int button) {
    unsigned int mask = mouse_button_mask(button);
    return mask && (g_mouse_buttons & mask) != 0;
}
bool IsMouseButtonReleased(int button) {
    unsigned int mask = mouse_button_mask(button);
    return mask && (g_mouse_released & mask) != 0;
}
bool IsMouseButtonUp(int button) { return !IsMouseButtonDown(button); }
int GetMouseX(void) { return g_mouse_x; }
int GetMouseY(void) { return g_mouse_y; }
Vector2 GetMousePosition(void) { return {(float)g_mouse_x, (float)g_mouse_y}; }
Vector2 GetMouseDelta(void) { return {(float)g_mouse_dx, (float)g_mouse_dy}; }
float GetMouseWheelMove(void) { return (float)g_mouse_wheel; }
Vector2 GetMouseWheelMoveV(void) { return {0.0f, (float)g_mouse_wheel}; }
bool IsCursorOnScreen(void) {
    return g_window_ready && g_mouse_x >= 0 && g_mouse_y >= 0 &&
           g_mouse_x < g_width && g_mouse_y < g_height;
}
void ShowCursor(void) { g_cursor_hidden = false; }
void HideCursor(void) { g_cursor_hidden = true; }
bool IsCursorHidden(void) { return g_cursor_hidden; }
void EnableCursor(void) { ShowCursor(); }
void DisableCursor(void) { HideCursor(); }

void SetTargetFPS(int fps) { g_target_fps = fps > 0 ? fps : 0; }
void WaitTime(double seconds) {
    if (!(seconds > 0.0)) return;
    if (seconds >= 4294967.0) {
        pit_sleep_ms(0xFFFFFFFFU);
        return;
    }
    uint32_t milliseconds = (uint32_t)(seconds * 1000.0);
    if (!milliseconds) milliseconds = 1U;
    pit_sleep_ms(milliseconds);
}
float GetFrameTime(void) {
    uint32_t ticks = g_drawing ? pit_get_ticks() - g_frame_start_tick : g_last_frame_ticks;
    return (float)ticks / 1000.0f;
}
double GetTime(void) { return (double)(uint32_t)(pit_get_ticks() - g_start_tick) / 1000.0; }
int GetFPS(void) { return g_fps; }

void cos_raylib_post_key_event(int key, int ascii, bool pressed, bool super_down) {
    const int ray_key = key_from_kernel(key, ascii);
    if (ray_key > KEY_NULL && ray_key < KEY_STATE_COUNT)
        set_key_state(ray_key, pressed, true);
    if (key == KEY_SUPER) set_key_state(KEY_LEFT_SUPER, super_down, false);

    if (pressed && ascii >= 32 && ascii <= 126)
        queue_value(g_char_queue, &g_char_queue_head, &g_char_queue_count, ascii);
}

void cos_raylib_sync_modifiers(bool shift_down, bool ctrl_down, bool alt_down) {
    set_key_state(KEY_LEFT_SHIFT, shift_down, false);
    set_key_state(KEY_LEFT_CONTROL, ctrl_down, false);
    set_key_state(KEY_LEFT_ALT, alt_down, false);
}

void cos_raylib_post_mouse_state(int x, int y, unsigned int buttons, int scroll_delta) {
    const int previous_x = g_mouse_x;
    const int previous_y = g_mouse_y;
    const unsigned int previous_buttons = g_mouse_buttons;
    unsigned int mapped = 0;
    if (buttons & 1U) mapped |= mouse_button_mask(MOUSE_BUTTON_LEFT);
    if (buttons & 2U) mapped |= mouse_button_mask(MOUSE_BUTTON_RIGHT);
    if (buttons & 4U) mapped |= mouse_button_mask(MOUSE_BUTTON_MIDDLE);
    g_mouse_x = x;
    g_mouse_y = y;
    g_mouse_dx = x - previous_x;
    g_mouse_dy = y - previous_y;
    g_mouse_buttons = mapped;
    g_mouse_pressed |= mapped & ~previous_buttons;
    g_mouse_released |= previous_buttons & ~mapped;
    g_mouse_wheel += scroll_delta;
}

} // extern "C"

namespace cos_raylib_ui {

void invalidate_all() { cos_fb::invalidate_all(); }
void invalidate(cos_gfx::Rect rect) { cos_fb::invalidate(rect); }
void paint_dirty(void (*draw_scene)(void*), void* userdata) {
    cos_fb::paint_dirty(draw_scene, userdata);
}

} // namespace cos_raylib_ui

namespace cos_gfx {
namespace {

static Color color_from_rgb(uint32_t color, uint8_t alpha = 255) {
    Color out = {
        (unsigned char)(color >> 16),
        (unsigned char)(color >> 8),
        (unsigned char)color,
        alpha
    };
    return out;
}

static float roundness_from_radius(Rect rect, int radius) {
    const int short_side = min_i(rect.w, rect.h);
    if (short_side <= 0 || radius <= 0) return 0.0f;
    return (float)radius * 2.0f / (float)short_side;
}

} // namespace

bool init(void* framebuffer, int width, int height, uint32_t pitch_bytes,
          uint32_t bits_per_pixel, bool bgr_layout) {
    return cos_fb::init(framebuffer, width, height, pitch_bytes,
                        bits_per_pixel, bgr_layout);
}

int screen_width() { return cos_fb::screen_width(); }
int screen_height() { return cos_fb::screen_height(); }
void invalidate_all() { cos_fb::invalidate_all(); }
void invalidate(Rect rect) { cos_fb::invalidate(rect); }
void paint_dirty(void (*draw_scene)(void*), void* userdata) {
    cos_fb::paint_dirty(draw_scene, userdata);
}

void clear(uint32_t color) {
    ClearBackground(color_from_rgb(color));
}

void fill_rect(Rect rect, uint32_t color, uint8_t opacity) {
    DrawRectangleRec({(float)rect.x, (float)rect.y,
                      (float)rect.w, (float)rect.h}, color_from_rgb(color, opacity));
}

void fill_round_rect(Rect rect, int radius, uint32_t color, uint8_t opacity) {
    DrawRectangleRounded({(float)rect.x, (float)rect.y,
                          (float)rect.w, (float)rect.h},
                         roundness_from_radius(rect, radius), 8,
                         color_from_rgb(color, opacity));
}

void stroke_round_rect(Rect rect, int radius, uint32_t color, int thickness,
                       uint8_t opacity) {
    DrawRectangleRoundedLinesEx({(float)rect.x, (float)rect.y,
                                 (float)rect.w, (float)rect.h},
                                roundness_from_radius(rect, radius), 8,
                                (float)thickness, color_from_rgb(color, opacity));
}

void draw_line(int x0, int y0, int x1, int y1, uint32_t color,
               int thickness, uint8_t opacity) {
    DrawLineEx({(float)x0, (float)y0}, {(float)x1, (float)y1},
               (float)thickness, color_from_rgb(color, opacity));
}

void draw_circle(int cx, int cy, int radius, uint32_t color, uint8_t opacity) {
    DrawCircle(cx, cy, (float)radius, color_from_rgb(color, opacity));
}

void draw_rgb565(const uint16_t* pixels, int source_width, int source_height,
                 int x, int y, int width, int height, bool dither) {
    (void)dither;
    if (!pixels || source_width <= 0 || source_height <= 0 ||
        width <= 0 || height <= 0) return;
    Image image = {const_cast<uint16_t*>(pixels), source_width, source_height, 1,
                   PIXELFORMAT_UNCOMPRESSED_R5G6B5};
    Texture2D texture = LoadTextureFromImage(image);
    if (!IsTextureValid(texture)) return;
    DrawTexturePro(texture, {0.0f, 0.0f, (float)source_width,
                             (float)source_height},
                   {(float)x, (float)y, (float)width, (float)height},
                   {0.0f, 0.0f}, 0.0f, WHITE);
    UnloadTexture(texture);
}

void fill_vertical_gradient(Rect rect, uint32_t top_rgb, uint32_t middle_rgb,
                            uint32_t bottom_rgb, int middle_y, bool dither) {
    cos_raylib_ui::fill_vertical_gradient(rect, top_rgb, middle_rgb, bottom_rgb,
                                          middle_y, dither);
}

void draw_text(int x, int y, const char* utf8, int pixel_size,
               uint32_t color, FontFace face) {
    DrawTextEx(font_handle_for_face(face), utf8, {(float)x, (float)y},
               (float)pixel_size, 0.0f, color_from_rgb(color));
}

void draw_text_rotated_cw(int x, int y, const char* utf8, int pixel_size,
                          uint32_t color, FontFace face) {
    DrawTextPro(font_handle_for_face(face), utf8,
                {(float)x, (float)y}, {0.0f, 0.0f}, 90.0f,
                (float)pixel_size, 0.0f, color_from_rgb(color));
}

int text_width(const char* utf8, int pixel_size, FontFace face) {
    const float measured = MeasureTextEx(font_handle_for_face(face), utf8,
                                         (float)pixel_size, 0.0f).x;
    return (int)(measured + 0.5f);
}

int font_line_height(int pixel_size, FontFace face) {
    return (int)(MeasureTextEx(font_handle_for_face(face), "Ag",
                               (float)pixel_size, 0.0f).y + 0.5f);
}

void draw_icon(IconId icon, int x, int y, int size) {
    cos_raylib_ui::draw_icon(icon, x, y, size);
}

void draw_sprite(SpriteId sprite, int x, int y, int size) {
    cos_raylib_ui::draw_sprite(sprite, x, y, size);
}

void draw_pointer(int x, int y, PointerShape shape, uint32_t color) {
    cos_raylib_ui::draw_pointer(x, y, shape, color);
}

} // namespace cos_gfx
