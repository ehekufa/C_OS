#ifndef COS_CANVAS_HPP
#define COS_CANVAS_HPP

#include "types.h"

static inline uint32_t rgb_col(uint8_t r, uint8_t g, uint8_t b) {
    return 0xFF000000U | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static inline uint32_t lerp_color(uint32_t c0, uint32_t c1, int t256) {
    if (t256 <= 0) return c0;
    if (t256 >= 256) return c1;
    int r0 = (c0 >> 16) & 0xFF, g0 = (c0 >> 8) & 0xFF, b0 = c0 & 0xFF;
    int r1 = (c1 >> 16) & 0xFF, g1 = (c1 >> 8) & 0xFF, b1 = c1 & 0xFF;
    int r = r0 + (((r1 - r0) * t256) >> 8);
    int g = g0 + (((g1 - g0) * t256) >> 8);
    int b = b0 + (((b1 - b0) * t256) >> 8);
    return 0xFF000000U | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

class Canvas {
public:
    uint32_t* pixels;
    int       width;
    int       height;
    int       clip_x0, clip_y0, clip_x1, clip_y1;

    Canvas() : pixels(nullptr), width(0), height(0), clip_x0(0), clip_y0(0), clip_x1(0), clip_y1(0) {}
    Canvas(uint32_t* buf, int w, int h) { init(buf, w, h); }

    void init(uint32_t* buf, int w, int h) {
        pixels  = buf;
        width   = w;
        height  = h;
        reset_clip();
    }

    void reset_clip() {
        clip_x0 = 0;
        clip_y0 = 0;
        clip_x1 = width;
        clip_y1 = height;
    }

    void set_clip(int x, int y, int w, int h);

    inline void put_pixel(int x, int y, uint32_t color) {
        if (x >= clip_x0 && x < clip_x1 && y >= clip_y0 && y < clip_y1) {
            pixels[y * width + x] = color;
        }
    }

    inline void blend_pixel(int x, int y, uint32_t color, uint8_t alpha) {
        if (alpha == 0) return;
        if (x < clip_x0 || x >= clip_x1 || y < clip_y0 || y >= clip_y1) return;
        if (alpha == 255) {
            pixels[y * width + x] = color | 0xFF000000U;
            return;
        }
        uint32_t dst = pixels[y * width + x];
        uint32_t inv = 256U - alpha;
        uint32_t a   = alpha + 1U;
        uint32_t r = (((color >> 16) & 0xFFU) * a + ((dst >> 16) & 0xFFU) * inv) >> 8;
        uint32_t g = (((color >> 8)  & 0xFFU) * a + ((dst >> 8)  & 0xFFU) * inv) >> 8;
        uint32_t b = ((color         & 0xFFU) * a + (dst         & 0xFFU) * inv) >> 8;
        pixels[y * width + x] = 0xFF000000U | (r << 16) | (g << 8) | b;
    }

    void clear(uint32_t color);
    void fill_rect(int x, int y, int w, int h, uint32_t color);
    void fill_rect_alpha(int x, int y, int w, int h, uint32_t color, uint8_t alpha);
    void stroke_rect(int x, int y, int w, int h, uint32_t color);

    /* Exact 16x Subpixel Signed-Distance-Field (SDF) Vector Primitives */
    void fill_round_rect(int x, int y, int w, int h, int radius, uint32_t color, uint8_t alpha = 255);
    void fill_top_round_rect(int x, int y, int w, int h, int radius, uint32_t color);
    void stroke_round_rect(int x, int y, int w, int h, int radius, uint32_t color, uint8_t alpha = 255);
    void stroke_round_rect_w(int x, int y, int w, int h, int radius, int width16, uint32_t color, uint8_t alpha = 255);

    /* Single-pass vector panel / button (gradient fill + anti-aliased border + smooth outer SDF) */
    void draw_vector_panel(int x, int y, int w, int h, int radius,
                           uint32_t fill_top, uint32_t fill_bot,
                           uint32_t border_col, int border_w16 = 16, uint8_t alpha = 255);
    void draw_vector_button(int x, int y, int w, int h, int radius,
                            uint32_t base_col, uint32_t border_col, bool subtle_bevel = true);
    void draw_toggle_switch(int x, int y, bool on, uint32_t accent_col, uint32_t off_col);
    void draw_md3_switch(int x, int y, bool on,
                         uint32_t primary_col, uint32_t on_primary_col,
                         uint32_t track_off_col, uint32_t outline_col);
    void fill_round_gradient_diag(int x, int y, int w, int h, int radius,
                                  uint32_t c_tl, uint32_t c_br);

    void draw_shadow(int x, int y, int w, int h, int radius, int spread, uint8_t max_alpha);

    void fill_circle(int cx, int cy, int r, uint32_t color, uint8_t alpha = 255);
    void fill_circle_f16(int cx16, int cy16, int r16, uint32_t color, uint8_t alpha = 255);
    void stroke_circle(int cx, int cy, int r, int thickness, uint32_t color, uint8_t alpha = 255);
    void stroke_circle_f16(int cx16, int cy16, int r16, int width16, uint32_t color, uint8_t alpha = 255);
    void draw_line(int x0, int y0, int x1, int y1, uint32_t color, uint8_t alpha = 255);
    void draw_thick_line(int x0, int y0, int x1, int y1, int radius, uint32_t color, uint8_t alpha = 255);
    void draw_capsule_16(int x0_16, int y0_16, int x1_16, int y1_16, int radius16, uint32_t color, uint8_t alpha = 255);

    void fill_gradient_v(int x, int y, int w, int h, uint32_t top_col, uint32_t bot_col);
    void fill_gradient_h(int x, int y, int w, int h, uint32_t left_col, uint32_t right_col);
    void blit_from(const uint32_t* src, int src_w, int src_h, int dst_x, int dst_y);
    void blit_rounded_card(const uint32_t* src, int w, int h, int dst_x, int dst_y, int radius);
};

#endif
