#include "canvas.hpp"
#include "math_util.hpp"
#include "string.h"

void Canvas::set_clip(int x, int y, int w, int h) {
    clip_x0 = cos_math::clamp_i(x, 0, width);
    clip_y0 = cos_math::clamp_i(y, 0, height);
    clip_x1 = cos_math::clamp_i(x + w, 0, width);
    clip_y1 = cos_math::clamp_i(y + h, 0, height);
}

void Canvas::clear(uint32_t color) {
    if (!pixels) return;
    asm_memset32(pixels, color, (uint32_t)(width * height));
}

void Canvas::fill_rect(int x, int y, int w, int h, uint32_t color) {
    int x0 = cos_math::max_i(x, clip_x0);
    int y0 = cos_math::max_i(y, clip_y0);
    int x1 = cos_math::min_i(x + w, clip_x1);
    int y1 = cos_math::min_i(y + h, clip_y1);
    if (x0 >= x1 || y0 >= y1) return;

    uint32_t span = (uint32_t)(x1 - x0);
    color |= 0xFF000000U;
    for (int py = y0; py < y1; py++) {
        asm_memset32(pixels + py * width + x0, color, span);
    }
}

void Canvas::fill_rect_alpha(int x, int y, int w, int h, uint32_t color, uint8_t alpha) {
    if (alpha == 255) { fill_rect(x, y, w, h, color); return; }
    if (alpha == 0) return;
    int x0 = cos_math::max_i(x, clip_x0);
    int y0 = cos_math::max_i(y, clip_y0);
    int x1 = cos_math::min_i(x + w, clip_x1);
    int y1 = cos_math::min_i(y + h, clip_y1);
    for (int py = y0; py < y1; py++) {
        for (int px = x0; px < x1; px++) {
            blend_pixel(px, py, color, alpha);
        }
    }
}

void Canvas::stroke_rect(int x, int y, int w, int h, uint32_t color) {
    fill_rect(x, y, w, 1, color);
    fill_rect(x, y + h - 1, w, 1, color);
    fill_rect(x, y, 1, h, color);
    fill_rect(x + w - 1, y, 1, h, color);
}

void Canvas::fill_round_rect(int x, int y, int w, int h, int radius, uint32_t color, uint8_t alpha) {
    if (w <= 0 || h <= 0) return;
    if (radius <= 0) {
        fill_rect_alpha(x, y, w, h, color, alpha);
        return;
    }
    if (radius * 2 > w) radius = w / 2;
    if (radius * 2 > h) radius = h / 2;

    /* Center body */
    fill_rect_alpha(x, y + radius, w, h - 2 * radius, color, alpha);
    fill_rect_alpha(x + radius, y, w - 2 * radius, radius, color, alpha);
    fill_rect_alpha(x + radius, y + h - radius, w - 2 * radius, radius, color, alpha);

    /* Four anti-aliased corners (4x subpixel distance) */
    int r4_in  = (radius * 4 - 2) * (radius * 4 - 2);
    int r4_out = (radius * 4 + 2) * (radius * 4 + 2);
    int denom  = r4_out - r4_in;
    if (denom < 1) denom = 1;

    for (int cy = 0; cy < radius; cy++) {
        int dy4 = (radius - cy) * 4 - 2;
        for (int cx = 0; cx < radius; cx++) {
            int dx4 = (radius - cx) * 4 - 2;
            int d2  = dx4 * dx4 + dy4 * dy4;
            if (d2 >= r4_out) continue;
            uint8_t cov = 255;
            if (d2 > r4_in) {
                cov = (uint8_t)(((r4_out - d2) * 255) / denom);
            }
            uint8_t a = (alpha == 255) ? cov : (uint8_t)((cov * alpha) >> 8);
            blend_pixel(x + cx,             y + cy,             color, a);
            blend_pixel(x + w - 1 - cx,     y + cy,             color, a);
            blend_pixel(x + cx,             y + h - 1 - cy,     color, a);
            blend_pixel(x + w - 1 - cx,     y + h - 1 - cy,     color, a);
        }
    }
}

void Canvas::fill_top_round_rect(int x, int y, int w, int h, int radius, uint32_t color) {
    if (w <= 0 || h <= 0) return;
    if (radius <= 0) { fill_rect(x, y, w, h, color); return; }
    if (radius * 2 > w) radius = w / 2;
    if (radius > h) radius = h;

    fill_rect(x, y + radius, w, h - radius, color);
    fill_rect(x + radius, y, w - 2 * radius, radius, color);

    int r4_in  = (radius * 4 - 2) * (radius * 4 - 2);
    int r4_out = (radius * 4 + 2) * (radius * 4 + 2);
    int denom  = r4_out - r4_in;
    if (denom < 1) denom = 1;

    for (int cy = 0; cy < radius; cy++) {
        int dy4 = (radius - cy) * 4 - 2;
        for (int cx = 0; cx < radius; cx++) {
            int dx4 = (radius - cx) * 4 - 2;
            int d2  = dx4 * dx4 + dy4 * dy4;
            if (d2 >= r4_out) continue;
            uint8_t cov = 255;
            if (d2 > r4_in) cov = (uint8_t)(((r4_out - d2) * 255) / denom);
            blend_pixel(x + cx,         y + cy, color, cov);
            blend_pixel(x + w - 1 - cx, y + cy, color, cov);
        }
    }
}

void Canvas::stroke_round_rect(int x, int y, int w, int h, int radius, uint32_t color, uint8_t alpha) {
    if (w <= 2 || h <= 2) return;
    if (radius * 2 > w) radius = w / 2;
    if (radius * 2 > h) radius = h / 2;

    fill_rect_alpha(x + radius, y, w - 2 * radius, 1, color, alpha);
    fill_rect_alpha(x + radius, y + h - 1, w - 2 * radius, 1, color, alpha);
    fill_rect_alpha(x, y + radius, 1, h - 2 * radius, color, alpha);
    fill_rect_alpha(x + w - 1, y + radius, 1, h - 2 * radius, color, alpha);

    int r4 = radius * 4 - 2;
    for (int cy = 0; cy < radius; cy++) {
        int dy4 = (radius - cy) * 4 - 2;
        for (int cx = 0; cx < radius; cx++) {
            int dx4 = (radius - cx) * 4 - 2;
            uint32_t dist4 = cos_math::isqrt32((uint32_t)(dx4 * dx4 + dy4 * dy4));
            int diff = cos_math::abs_i((int)dist4 - r4);
            if (diff < 4) {
                uint8_t cov = (uint8_t)(((4 - diff) * 255) / 4);
                uint8_t a   = (uint8_t)((cov * alpha) >> 8);
                blend_pixel(x + cx,         y + cy,         color, a);
                blend_pixel(x + w - 1 - cx, y + cy,         color, a);
                blend_pixel(x + cx,         y + h - 1 - cy, color, a);
                blend_pixel(x + w - 1 - cx, y + h - 1 - cy, color, a);
            }
        }
    }
}

void Canvas::draw_shadow(int x, int y, int w, int h, int radius, int spread, uint8_t max_alpha) {
    for (int i = spread; i >= 1; i -= 2) {
        uint8_t a = (uint8_t)((max_alpha * (spread - i + 1)) / (spread * 3));
        if (a > 0) {
            fill_round_rect(x - i, y - i + 4, w + i * 2, h + i * 2, radius + i, 0xFF000000U, a);
        }
    }
}

void Canvas::fill_circle(int cx, int cy, int r, uint32_t color, uint8_t alpha) {
    if (r <= 0) return;
    int r4_in  = (r * 4 - 2) * (r * 4 - 2);
    int r4_out = (r * 4 + 2) * (r * 4 + 2);
    int denom  = r4_out - r4_in;
    if (denom < 1) denom = 1;

    int y0 = cos_math::max_i(cy - r - 1, clip_y0);
    int y1 = cos_math::min_i(cy + r + 2, clip_y1);
    int x0 = cos_math::max_i(cx - r - 1, clip_x0);
    int x1 = cos_math::min_i(cx + r + 2, clip_x1);

    for (int py = y0; py < y1; py++) {
        int dy4 = (py - cy) * 4;
        for (int px = x0; px < x1; px++) {
            int dx4 = (px - cx) * 4;
            int d2  = dx4 * dx4 + dy4 * dy4;
            if (d2 >= r4_out) continue;
            uint8_t cov = 255;
            if (d2 > r4_in) cov = (uint8_t)(((r4_out - d2) * 255) / denom);
            uint8_t a = (alpha == 255) ? cov : (uint8_t)((cov * alpha) >> 8);
            blend_pixel(px, py, color, a);
        }
    }
}

void Canvas::stroke_circle(int cx, int cy, int r, int thickness, uint32_t color, uint8_t alpha) {
    if (r <= 0 || thickness <= 0) return;
    int r_mid4  = r * 4;
    int half_t4 = thickness * 2;

    int pad = r + thickness + 2;
    int y0 = cos_math::max_i(cy - pad, clip_y0);
    int y1 = cos_math::min_i(cy + pad, clip_y1);
    int x0 = cos_math::max_i(cx - pad, clip_x0);
    int x1 = cos_math::min_i(cx + pad, clip_x1);

    for (int py = y0; py < y1; py++) {
        int dy4 = (py - cy) * 4;
        for (int px = x0; px < x1; px++) {
            int dx4 = (px - cx) * 4;
            uint32_t d4 = cos_math::isqrt32((uint32_t)(dx4 * dx4 + dy4 * dy4));
            int dist_edge = cos_math::abs_i((int)d4 - r_mid4);
            if (dist_edge < half_t4 + 4) {
                uint8_t cov = 255;
                if (dist_edge > half_t4) {
                    cov = (uint8_t)(((half_t4 + 4 - dist_edge) * 255) / 4);
                }
                uint8_t a = (alpha == 255) ? cov : (uint8_t)((cov * alpha) >> 8);
                blend_pixel(px, py, color, a);
            }
        }
    }
}

void Canvas::draw_line(int x0, int y0, int x1, int y1, uint32_t color, uint8_t alpha) {
    int dx = cos_math::abs_i(x1 - x0);
    int sx = x0 < x1 ? 1 : -1;
    int dy = -cos_math::abs_i(y1 - y0);
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;

    for (;;) {
        blend_pixel(x0, y0, color, alpha);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void Canvas::draw_thick_line(int x0, int y0, int x1, int y1, int radius, uint32_t color, uint8_t alpha) {
    if (radius <= 0) {
        draw_line(x0, y0, x1, y1, color, alpha);
        return;
    }
    int minx = cos_math::max_i(cos_math::min_i(x0, x1) - radius - 2, clip_x0);
    int maxx = cos_math::min_i(cos_math::max_i(x0, x1) + radius + 2, clip_x1);
    int miny = cos_math::max_i(cos_math::min_i(y0, y1) - radius - 2, clip_y0);
    int maxy = cos_math::min_i(cos_math::max_i(y0, y1) + radius + 2, clip_y1);

    int vx = x1 - x0;
    int vy = y1 - y0;
    int len2 = vx * vx + vy * vy;
    int r4 = radius * 4;

    for (int py = miny; py < maxy; py++) {
        for (int px = minx; px < maxx; px++) {
            int wx = px - x0;
            int wy = py - y0;
            int proj256 = 0;
            if (len2 > 0) {
                proj256 = ((wx * vx + wy * vy) * 256) / len2;
                proj256 = cos_math::clamp_i(proj256, 0, 256);
            }
            int cx4 = x0 * 4 + ((vx * proj256 * 4) >> 8);
            int cy4 = y0 * 4 + ((vy * proj256 * 4) >> 8);
            int dx4 = px * 4 - cx4;
            int dy4 = py * 4 - cy4;
            uint32_t d4 = cos_math::isqrt32((uint32_t)(dx4 * dx4 + dy4 * dy4));
            if ((int)d4 < r4 + 4) {
                uint8_t cov = 255;
                if ((int)d4 > r4) cov = (uint8_t)(((r4 + 4 - (int)d4) * 255) / 4);
                uint8_t a = (alpha == 255) ? cov : (uint8_t)((cov * alpha) >> 8);
                blend_pixel(px, py, color, a);
            }
        }
    }
}

void Canvas::fill_gradient_v(int x, int y, int w, int h, uint32_t top_col, uint32_t bot_col) {
    if (h <= 0 || w <= 0) return;
    for (int i = 0; i < h; i++) {
        int t = (i * 256) / (h > 1 ? h - 1 : 1);
        fill_rect(x, y + i, w, 1, lerp_color(top_col, bot_col, t));
    }
}

void Canvas::fill_gradient_h(int x, int y, int w, int h, uint32_t left_col, uint32_t right_col) {
    if (h <= 0 || w <= 0) return;
    for (int i = 0; i < w; i++) {
        int t = (i * 256) / (w > 1 ? w - 1 : 1);
        fill_rect(x + i, y, 1, h, lerp_color(left_col, right_col, t));
    }
}

void Canvas::blit_from(const uint32_t* src, int src_w, int src_h, int dst_x, int dst_y) {
    if (!src || !pixels) return;
    int x0 = cos_math::max_i(dst_x, clip_x0);
    int y0 = cos_math::max_i(dst_y, clip_y0);
    int x1 = cos_math::min_i(dst_x + src_w, clip_x1);
    int y1 = cos_math::min_i(dst_y + src_h, clip_y1);
    if (x0 >= x1 || y0 >= y1) return;

    uint32_t span = (uint32_t)(x1 - x0);
    for (int py = y0; py < y1; py++) {
        const uint32_t* srow = src + (py - dst_y) * src_w + (x0 - dst_x);
        uint32_t* drow = pixels + py * width + x0;
        asm_memcpy32(drow, srow, span);
    }
}

void Canvas::blit_rounded_card(const uint32_t* src, int w, int h, int dst_x, int dst_y, int radius) {
    if (!src || !pixels) return;
    int r4_in  = (radius * 4 - 2) * (radius * 4 - 2);
    int r4_out = (radius * 4 + 2) * (radius * 4 + 2);
    int denom  = r4_out - r4_in;
    if (denom < 1) denom = 1;

    for (int ly = 0; ly < h; ly++) {
        int py = dst_y + ly;
        if (py < clip_y0 || py >= clip_y1) continue;
        for (int lx = 0; lx < w; lx++) {
            int px = dst_x + lx;
            if (px < clip_x0 || px >= clip_x1) continue;
            uint32_t col = src[ly * w + lx];

            int cx = -1, cy = -1;
            if (lx < radius && ly < radius)           { cx = lx; cy = ly; }
            else if (lx >= w - radius && ly < radius) { cx = w - 1 - lx; cy = ly; }
            else if (lx < radius && ly >= h - radius) { cx = lx; cy = h - 1 - ly; }
            else if (lx >= w - radius && ly >= h - radius) { cx = w - 1 - lx; cy = h - 1 - ly; }

            if (cx >= 0) {
                int dx4 = (radius - cx) * 4 - 2;
                int dy4 = (radius - cy) * 4 - 2;
                int d2  = dx4 * dx4 + dy4 * dy4;
                if (d2 >= r4_out) continue;
                if (d2 > r4_in) {
                    uint8_t cov = (uint8_t)(((r4_out - d2) * 255) / denom);
                    blend_pixel(px, py, col, cov);
                    continue;
                }
            }
            pixels[py * width + px] = col;
        }
    }
}
