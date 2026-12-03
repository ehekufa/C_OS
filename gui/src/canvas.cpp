#include "canvas.hpp"
#include "math_util.hpp"
#include "string.h"

/*
 * Exact 16x subpixel Signed Distance to a Rounded Box:
 * Box covers [x .. x+w] x [y .. y+h], evaluated at exact pixel center (px + 0.5, py + 0.5).
 * Returns signed distance in 1/16th pixel units:
 *   dist16 < 0 : inside shape
 *   dist16 == 0: exact boundary
 *   dist16 > 0 : outside shape
 */
static inline int sdf_round_box_16(int px, int py, int cx16, int cy16, int hw16, int hh16, int r16) {
    int dx16 = cos_math::abs_i((px * 16 + 8) - cx16) - (hw16 - r16);
    int dy16 = cos_math::abs_i((py * 16 + 8) - cy16) - (hh16 - r16);
    if (dx16 > 0 && dy16 > 0) {
        return (int)cos_math::isqrt32((uint32_t)(dx16 * dx16 + dy16 * dy16)) - r16;
    }
    return cos_math::max_i(dx16, dy16) - r16;
}

/*
 * Smooth cubic Hermite (3t^2 - 2t^3) anti-aliased coverage from 1/16-px signed distance.
 * Eliminates harsh linear staircase artifacts on circles, capsules, and rounded corners.
 */
static inline uint8_t smooth_cov_16(int d16) {
    const int AA16 = 10; /* 1.25px total smooth filter kernel */
    if (d16 <= -AA16) return 255;
    if (d16 >=  AA16) return 0;
    int t256 = ((AA16 - d16) * 256) / (2 * AA16); /* 0..256 */
    int s256 = (t256 * t256 * (768 - 2 * t256)) >> 16;
    return (uint8_t)cos_math::clamp_i(s256, 0, 255);
}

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
    stroke_round_rect(x, y, w, h, 0, color, 255);
}

void Canvas::fill_round_rect(int x, int y, int w, int h, int radius, uint32_t color, uint8_t alpha) {
    if (w <= 0 || h <= 0 || alpha == 0) return;
    if (radius <= 0) {
        fill_rect_alpha(x, y, w, h, color, alpha);
        return;
    }
    draw_vector_panel(x, y, w, h, radius, color, color, 0, 0, alpha);
}

void Canvas::fill_top_round_rect(int x, int y, int w, int h, int radius, uint32_t color) {
    if (w <= 0 || h <= 0) return;
    if (radius <= 0) { fill_rect(x, y, w, h, color); return; }

    int prev_x0 = clip_x0, prev_y0 = clip_y0, prev_x1 = clip_x1, prev_y1 = clip_y1;
    set_clip(cos_math::max_i(x, prev_x0), cos_math::max_i(y, prev_y0), w, h);
    fill_round_rect(x, y, w, h + radius + 4, radius, color, 255);
    clip_x0 = prev_x0; clip_y0 = prev_y0; clip_x1 = prev_x1; clip_y1 = prev_y1;
}

void Canvas::stroke_round_rect_w(int x, int y, int w, int h, int radius, int width16, uint32_t color, uint8_t alpha) {
    if (w <= 1 || h <= 1 || width16 <= 0 || alpha == 0) return;
    int hw16 = w * 8;
    int hh16 = h * 8;
    int r16  = cos_math::clamp_i(radius * 16, 0, cos_math::min_i(hw16, hh16));
    int cx16 = x * 16 + hw16;
    int cy16 = y * 16 + hh16;

    int margin_px = ((r16 + width16) >> 4) + 3;
    int x0 = cos_math::max_i(x - 1, clip_x0);
    int x1 = cos_math::min_i(x + w + 1, clip_x1);
    int y0 = cos_math::max_i(y - 1, clip_y0);
    int y1 = cos_math::min_i(y + h + 1, clip_y1);

    int mid16  = -(width16 >> 1);
    int half16 = (width16 >> 1);

    for (int py = y0; py < y1; py++) {
        bool near_v_edge = (py < y + margin_px) || (py >= y + h - margin_px);
        if (near_v_edge) {
            for (int px = x0; px < x1; px++) {
                int d16  = sdf_round_box_16(px, py, cx16, cy16, hw16, hh16, r16);
                int ed16 = cos_math::abs_i(d16 - mid16) - half16;
                uint8_t cov = smooth_cov_16(ed16);
                if (!cov) continue;
                uint8_t a = (alpha == 255) ? cov : (uint8_t)((cov * alpha) >> 8);
                blend_pixel(px, py, color, a);
            }
        } else {
            int band = (width16 >> 4) + 3;
            int lx1 = cos_math::min_i(x + band, x1);
            for (int px = x0; px < lx1; px++) {
                int d16  = sdf_round_box_16(px, py, cx16, cy16, hw16, hh16, r16);
                int ed16 = cos_math::abs_i(d16 - mid16) - half16;
                uint8_t cov = smooth_cov_16(ed16);
                if (!cov) continue;
                uint8_t a = (alpha == 255) ? cov : (uint8_t)((cov * alpha) >> 8);
                blend_pixel(px, py, color, a);
            }
            int rx0 = cos_math::max_i(x + w - band, lx1);
            for (int px = rx0; px < x1; px++) {
                int d16  = sdf_round_box_16(px, py, cx16, cy16, hw16, hh16, r16);
                int ed16 = cos_math::abs_i(d16 - mid16) - half16;
                uint8_t cov = smooth_cov_16(ed16);
                if (!cov) continue;
                uint8_t a = (alpha == 255) ? cov : (uint8_t)((cov * alpha) >> 8);
                blend_pixel(px, py, color, a);
            }
        }
    }
}

void Canvas::stroke_round_rect(int x, int y, int w, int h, int radius, uint32_t color, uint8_t alpha) {
    stroke_round_rect_w(x, y, w, h, radius, 16, color, alpha);
}

void Canvas::draw_vector_panel(int x, int y, int w, int h, int radius,
                               uint32_t fill_top, uint32_t fill_bot,
                               uint32_t border_col, int border_w16, uint8_t alpha) {
    if (w <= 0 || h <= 0 || alpha == 0) return;
    int hw16 = w * 8;
    int hh16 = h * 8;
    int r16  = cos_math::clamp_i(radius * 16, 0, cos_math::min_i(hw16, hh16));
    int cx16 = x * 16 + hw16;
    int cy16 = y * 16 + hh16;

    int margin = ((r16 + border_w16) >> 4) + 3;
    int y0 = cos_math::max_i(y - 1, clip_y0);
    int y1 = cos_math::min_i(y + h + 1, clip_y1);
    int x0 = cos_math::max_i(x - 1, clip_x0);
    int x1 = cos_math::min_i(x + w + 1, clip_x1);

    for (int py = y0; py < y1; py++) {
        int ty = (h > 1) ? cos_math::clamp_i(((py - y) * 256) / (h - 1), 0, 256) : 0;
        uint32_t fill_col = (fill_top == fill_bot) ? fill_top : lerp_color(fill_top, fill_bot, ty);

        bool full_sdf_row = (py < y + margin) || (py >= y + h - margin) || (w <= margin * 2 + 4);
        if (full_sdf_row) {
            for (int px = x0; px < x1; px++) {
                int d16 = sdf_round_box_16(px, py, cx16, cy16, hw16, hh16, r16);
                uint8_t outer_cov = smooth_cov_16(d16);
                if (!outer_cov) continue;
                uint32_t col = fill_col;
                if (border_w16 > 0 && d16 > -(border_w16 + 10)) {
                    int bmix = 256 - smooth_cov_16(-(d16 + border_w16));
                    col = lerp_color(fill_col, border_col, bmix);
                }
                uint8_t a = (alpha == 255) ? outer_cov : (uint8_t)((outer_cov * alpha) >> 8);
                blend_pixel(px, py, col, a);
            }
        } else {
            int band = (border_w16 >> 4) + 3;
            int mid_l = cos_math::max_i(x + band, x0);
            int mid_r = cos_math::min_i(x + w - band, x1);

            for (int px = x0; px < mid_l; px++) {
                int d16 = sdf_round_box_16(px, py, cx16, cy16, hw16, hh16, r16);
                uint8_t outer_cov = smooth_cov_16(d16);
                if (!outer_cov) continue;
                uint32_t col = fill_col;
                if (border_w16 > 0 && d16 > -(border_w16 + 10)) {
                    int bmix = 256 - smooth_cov_16(-(d16 + border_w16));
                    col = lerp_color(fill_col, border_col, bmix);
                }
                uint8_t a = (alpha == 255) ? outer_cov : (uint8_t)((outer_cov * alpha) >> 8);
                blend_pixel(px, py, col, a);
            }

            if (mid_r > mid_l) {
                if (alpha == 255) {
                    asm_memset32(pixels + py * width + mid_l, fill_col | 0xFF000000U, (uint32_t)(mid_r - mid_l));
                } else {
                    for (int px = mid_l; px < mid_r; px++) blend_pixel(px, py, fill_col, alpha);
                }
            }

            for (int px = cos_math::max_i(mid_r, mid_l); px < x1; px++) {
                int d16 = sdf_round_box_16(px, py, cx16, cy16, hw16, hh16, r16);
                uint8_t outer_cov = smooth_cov_16(d16);
                if (!outer_cov) continue;
                uint32_t col = fill_col;
                if (border_w16 > 0 && d16 > -(border_w16 + 10)) {
                    int bmix = 256 - smooth_cov_16(-(d16 + border_w16));
                    col = lerp_color(fill_col, border_col, bmix);
                }
                uint8_t a = (alpha == 255) ? outer_cov : (uint8_t)((outer_cov * alpha) >> 8);
                blend_pixel(px, py, col, a);
            }
        }
    }
}

void Canvas::draw_vector_button(int x, int y, int w, int h, int radius,
                                uint32_t base_col, uint32_t border_col, bool subtle_bevel) {
    uint32_t top_c = subtle_bevel ? lerp_color(base_col, 0xFFFFFFFFU, 18) : base_col;
    uint32_t bot_c = subtle_bevel ? lerp_color(base_col, 0xFF000000U, 14) : base_col;
    draw_vector_panel(x, y, w, h, radius, top_c, bot_c, border_col, border_col ? 16 : 0, 255);
}

void Canvas::draw_toggle_switch(int x, int y, bool on, uint32_t accent_col, uint32_t off_col) {
    /* Material Design 3 compact switch (46x26) — exact subpixel concentric thumb */
    if (on) {
        draw_vector_panel(x, y, 46, 26, 13, accent_col, accent_col, accent_col, 0, 255);
        fill_circle_f16((x + 33) * 16, (y + 13) * 16, 9 * 16, 0xFFFFFFFFU, 255);
    } else {
        uint32_t outline = lerp_color(off_col, 0xFF79747EU, 150);
        draw_vector_panel(x, y, 46, 26, 13, off_col, off_col, outline, 28, 255);
        fill_circle_f16((x + 13) * 16, (y + 13) * 16, 7 * 16, outline, 255);
    }
}

void Canvas::draw_md3_switch(int x, int y, bool on,
                             uint32_t primary_col, uint32_t on_primary_col,
                             uint32_t track_off_col, uint32_t outline_col) {
    /* Exact 52x32 Material Design 3 Switch — exact subpixel concentricity! */
    if (on) {
        draw_vector_panel(x, y, 52, 32, 16, primary_col, primary_col, primary_col, 0, 255);
        fill_circle_f16((x + 36) * 16, (y + 16) * 16, 12 * 16, on_primary_col, 255);
    } else {
        draw_vector_panel(x, y, 52, 32, 16, track_off_col, track_off_col, outline_col, 32, 255);
        fill_circle_f16((x + 16) * 16, (y + 16) * 16, 8 * 16, outline_col, 255);
    }
}

void Canvas::fill_round_gradient_diag(int x, int y, int w, int h, int radius,
                                      uint32_t c_tl, uint32_t c_br) {
    if (w <= 0 || h <= 0) return;
    int hw16 = w * 8;
    int hh16 = h * 8;
    int r16  = cos_math::clamp_i(radius * 16, 0, cos_math::min_i(hw16, hh16));
    int cx16 = x * 16 + hw16;
    int cy16 = y * 16 + hh16;

    int y0 = cos_math::max_i(y - 1, clip_y0);
    int y1 = cos_math::min_i(y + h + 1, clip_y1);
    int x0 = cos_math::max_i(x - 1, clip_x0);
    int x1 = cos_math::min_i(x + w + 1, clip_x1);
    int denom = cos_math::max_i(1, w + h - 2);

    for (int py = y0; py < y1; py++) {
        for (int px = x0; px < x1; px++) {
            int d16 = sdf_round_box_16(px, py, cx16, cy16, hw16, hh16, r16);
            uint8_t cov = smooth_cov_16(d16);
            if (!cov) continue;
            int t256 = cos_math::clamp_i((((px - x) + (py - y)) * 256) / denom, 0, 256);
            uint32_t col = lerp_color(c_tl, c_br, t256);
            blend_pixel(px, py, col, cov);
        }
    }
}

void Canvas::draw_shadow(int x, int y, int w, int h, int radius, int spread, uint8_t max_alpha) {
    if (spread <= 0 || max_alpha == 0) return;
    int hw16 = w * 8;
    int hh16 = h * 8;
    int r16  = cos_math::clamp_i(radius * 16, 0, cos_math::min_i(hw16, hh16));
    int cx16 = x * 16 + hw16;
    int cy16 = (y + 3) * 16 + hh16;
    int sp16 = spread * 16;

    int x0 = cos_math::max_i(x - spread, clip_x0);
    int x1 = cos_math::min_i(x + w + spread, clip_x1);
    int y0 = cos_math::max_i(y - spread + 3, clip_y0);
    int y1 = cos_math::min_i(y + h + spread + 3, clip_y1);

    for (int py = y0; py < y1; py++) {
        bool mid_y = (py >= y + radius + 4 && py < y + h - radius);
        for (int px = x0; px < x1; px++) {
            if (mid_y && px >= x + 2 && px < x + w - 2) {
                px = x + w - 3;
                continue;
            }
            int d16 = sdf_round_box_16(px, py, cx16, cy16, hw16, hh16, r16);
            if (d16 <= -16 || d16 >= sp16) continue;
            int t = cos_math::clamp_i(((sp16 - cos_math::max_i(d16, 0)) * 256) / sp16, 0, 256);
            uint8_t a = (uint8_t)(((t * t) >> 8) * max_alpha >> 8);
            if (a > 0) blend_pixel(px, py, 0xFF000000U, a);
        }
    }
}

void Canvas::fill_circle_f16(int cx16, int cy16, int r16, uint32_t color, uint8_t alpha) {
    if (r16 <= 0 || alpha == 0) return;
    int pad_px = (r16 >> 4) + 3;
    int cx_px  = cx16 >> 4;
    int cy_px  = cy16 >> 4;

    int y0 = cos_math::max_i(cy_px - pad_px, clip_y0);
    int y1 = cos_math::min_i(cy_px + pad_px + 1, clip_y1);
    int x0 = cos_math::max_i(cx_px - pad_px, clip_x0);
    int x1 = cos_math::min_i(cx_px + pad_px + 1, clip_x1);

    for (int py = y0; py < y1; py++) {
        int dy16 = (py * 16 + 8) - cy16;
        for (int px = x0; px < x1; px++) {
            int dx16 = (px * 16 + 8) - cx16;
            int d16  = (int)cos_math::isqrt32((uint32_t)(dx16 * dx16 + dy16 * dy16)) - r16;
            uint8_t cov = smooth_cov_16(d16);
            if (!cov) continue;
            uint8_t a = (alpha == 255) ? cov : (uint8_t)((cov * alpha) >> 8);
            blend_pixel(px, py, color, a);
        }
    }
}

void Canvas::fill_circle(int cx, int cy, int r, uint32_t color, uint8_t alpha) {
    fill_circle_f16(cx * 16 + 8, cy * 16 + 8, r * 16, color, alpha);
}

void Canvas::stroke_circle_f16(int cx16, int cy16, int r16, int width16, uint32_t color, uint8_t alpha) {
    if (r16 <= 0 || width16 <= 0 || alpha == 0) return;
    int half16 = width16 >> 1;
    int pad_px = ((r16 + half16) >> 4) + 3;
    int cx_px  = cx16 >> 4;
    int cy_px  = cy16 >> 4;

    int y0 = cos_math::max_i(cy_px - pad_px, clip_y0);
    int y1 = cos_math::min_i(cy_px + pad_px + 1, clip_y1);
    int x0 = cos_math::max_i(cx_px - pad_px, clip_x0);
    int x1 = cos_math::min_i(cx_px + pad_px + 1, clip_x1);

    for (int py = y0; py < y1; py++) {
        int dy16 = (py * 16 + 8) - cy16;
        for (int px = x0; px < x1; px++) {
            int dx16 = (px * 16 + 8) - cx16;
            int d16  = (int)cos_math::isqrt32((uint32_t)(dx16 * dx16 + dy16 * dy16));
            int ed16 = cos_math::abs_i(d16 - r16) - half16;
            uint8_t cov = smooth_cov_16(ed16);
            if (!cov) continue;
            uint8_t a = (alpha == 255) ? cov : (uint8_t)((cov * alpha) >> 8);
            blend_pixel(px, py, color, a);
        }
    }
}

void Canvas::stroke_circle(int cx, int cy, int r, int thickness, uint32_t color, uint8_t alpha) {
    stroke_circle_f16(cx * 16 + 8, cy * 16 + 8, r * 16, thickness * 16, color, alpha);
}

void Canvas::draw_capsule_16(int x0_16, int y0_16, int x1_16, int y1_16, int radius16, uint32_t color, uint8_t alpha) {
    if (alpha == 0) return;
    int pad = (radius16 >> 4) + 3;
    int minx = cos_math::max_i((cos_math::min_i(x0_16, x1_16) >> 4) - pad, clip_x0);
    int maxx = cos_math::min_i((cos_math::max_i(x0_16, x1_16) >> 4) + pad, clip_x1);
    int miny = cos_math::max_i((cos_math::min_i(y0_16, y1_16) >> 4) - pad, clip_y0);
    int maxy = cos_math::min_i((cos_math::max_i(y0_16, y1_16) >> 4) + pad, clip_y1);

    int vx = x1_16 - x0_16;
    int vy = y1_16 - y0_16;
    int len2 = vx * vx + vy * vy;

    for (int py = miny; py < maxy; py++) {
        int py16 = py * 16 + 8;
        for (int px = minx; px < maxx; px++) {
            int px16 = px * 16 + 8;
            int wx = px16 - x0_16;
            int wy = py16 - y0_16;
            int proj256 = 0;
            if (len2 > 0) {
                int dot = wx * vx + wy * vy;
                if (dot <= 0) proj256 = 0;
                else if (dot >= len2) proj256 = 256;
                else proj256 = ((dot >> 4) * 256) / ((len2 >> 4) > 0 ? (len2 >> 4) : 1);
                proj256 = cos_math::clamp_i(proj256, 0, 256);
            }
            int cx16 = x0_16 + ((vx * proj256) >> 8);
            int cy16 = y0_16 + ((vy * proj256) >> 8);
            int dx16 = px16 - cx16;
            int dy16 = py16 - cy16;
            int d16  = (int)cos_math::isqrt32((uint32_t)(dx16 * dx16 + dy16 * dy16)) - radius16;
            uint8_t cov = smooth_cov_16(d16);
            if (!cov) continue;
            uint8_t a = (alpha == 255) ? cov : (uint8_t)((cov * alpha) >> 8);
            blend_pixel(px, py, color, a);
        }
    }
}

void Canvas::draw_line(int x0, int y0, int x1, int y1, uint32_t color, uint8_t alpha) {
    draw_capsule_16(x0 * 16 + 8, y0 * 16 + 8, x1 * 16 + 8, y1 * 16 + 8, 9, color, alpha);
}

void Canvas::draw_thick_line(int x0, int y0, int x1, int y1, int radius, uint32_t color, uint8_t alpha) {
    int r16 = (radius <= 0) ? 9 : (radius * 16);
    draw_capsule_16(x0 * 16 + 8, y0 * 16 + 8, x1 * 16 + 8, y1 * 16 + 8, r16, color, alpha);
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
        asm_memcpy32(pixels + py * width + x0, srow, span);
    }
}

void Canvas::blit_rounded_card(const uint32_t* src, int w, int h, int dst_x, int dst_y, int radius) {
    if (!src || !pixels || w <= 0 || h <= 0) return;
    int hw16 = w * 8;
    int hh16 = h * 8;
    int r16  = cos_math::clamp_i(radius * 16, 0, cos_math::min_i(hw16, hh16));
    int cx16 = dst_x * 16 + hw16;
    int cy16 = dst_y * 16 + hh16;
    int r_px = (r16 + 15) >> 4;

    int x0 = cos_math::max_i(dst_x, clip_x0);
    int y0 = cos_math::max_i(dst_y, clip_y0);
    int x1 = cos_math::min_i(dst_x + w, clip_x1);
    int y1 = cos_math::min_i(dst_y + h, clip_y1);

    for (int py = y0; py < y1; py++) {
        int sy = py - dst_y;
        const uint32_t* srow = src + sy * w;
        bool corner_row = (sy <= r_px + 1) || (sy >= h - r_px - 2);

        if (!corner_row) {
            int span = x1 - x0;
            if (span > 0) {
                asm_memcpy32(pixels + py * width + x0, srow + (x0 - dst_x), (uint32_t)span);
            }
        } else {
            for (int px = x0; px < x1; px++) {
                int sx = px - dst_x;
                if (sx > r_px + 1 && sx < w - r_px - 2) {
                    pixels[py * width + px] = srow[sx] | 0xFF000000U;
                } else {
                    int d16 = sdf_round_box_16(px, py, cx16, cy16, hw16, hh16, r16);
                    uint8_t cov = smooth_cov_16(d16);
                    if (cov) blend_pixel(px, py, srow[sx], cov);
                }
            }
        }
    }
}
