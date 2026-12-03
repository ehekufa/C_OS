#include "vector2d.hpp"
#include "math_util.hpp"
#include "string.h"

static inline int32_t mul_div_exact(int32_t a, int32_t b, int32_t c) {
    if (c == 0) return 0;
    int32_t q;
    __asm__ volatile (
        "imull %2\n\t"
        "idivl %3"
        : "=a"(q)
        : "a"(a), "r"(b), "r"(c)
        : "edx", "cc"
    );
    return q;
}

void VectorPath::clear() {
    edge_count = 0;
    start_x = start_y = cur_x = cur_y = 0;
    has_cur = false;
    min_x =  0x3FFFFFFF;
    min_y =  0x3FFFFFFF;
    max_x = -0x3FFFFFFF;
    max_y = -0x3FFFFFFF;
}

void VectorPath::add_edge_fp8(int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    if (x0 < min_x) min_x = x0;
    if (x1 < min_x) min_x = x1;
    if (x0 > max_x) max_x = x0;
    if (x1 > max_x) max_x = x1;
    if (y0 < min_y) min_y = y0;
    if (y1 < min_y) min_y = y1;
    if (y0 > max_y) max_y = y0;
    if (y1 > max_y) max_y = y1;

    if (y0 == y1) return; /* Horizontal segments don't cross scanlines */
    if (edge_count < MAX_EDGES) {
        edges[edge_count].x0 = x0;
        edges[edge_count].y0 = y0;
        edges[edge_count].x1 = x1;
        edges[edge_count].y1 = y1;
        edge_count++;
    }
}

void VectorPath::move_to_fp8(int32_t x, int32_t y) {
    if (has_cur && (cur_x != start_x || cur_y != start_y)) {
        add_edge_fp8(cur_x, cur_y, start_x, start_y);
    }
    start_x = cur_x = x;
    start_y = cur_y = y;
    has_cur = true;
}

void VectorPath::line_to_fp8(int32_t x, int32_t y) {
    if (!has_cur) {
        move_to_fp8(x, y);
        return;
    }
    add_edge_fp8(cur_x, cur_y, x, y);
    cur_x = x;
    cur_y = y;
}

void VectorPath::subdivide_quad(int32_t x0, int32_t y0, int32_t cx, int32_t cy, int32_t x1, int32_t y1, int depth) {
    /* Flatness test: distance of control point from midpoint of chord */
    int32_t mx = (x0 + x1) >> 1;
    int32_t my = (y0 + y1) >> 1;
    int32_t dx = cos_math::abs_i(cx - mx);
    int32_t dy = cos_math::abs_i(cy - my);

    if (depth >= 7 || (dx + dy) <= 36) { /* <= ~0.14 px flatness */
        add_edge_fp8(x0, y0, x1, y1);
        return;
    }

    int32_t x01  = (x0 + cx) >> 1;
    int32_t y01  = (y0 + cy) >> 1;
    int32_t x12  = (cx + x1) >> 1;
    int32_t y12  = (cy + y1) >> 1;
    int32_t x012 = (x01 + x12) >> 1;
    int32_t y012 = (y01 + y12) >> 1;

    subdivide_quad(x0, y0, x01, y01, x012, y012, depth + 1);
    subdivide_quad(x012, y012, x12, y12, x1, y1, depth + 1);
}

void VectorPath::quad_to_fp8(int32_t cx, int32_t cy, int32_t x, int32_t y) {
    if (!has_cur) {
        move_to_fp8(x, y);
        return;
    }
    subdivide_quad(cur_x, cur_y, cx, cy, x, y, 0);
    cur_x = x;
    cur_y = y;
}

void VectorPath::subdivide_cubic(int32_t x0, int32_t y0, int32_t c1x, int32_t c1y,
                                 int32_t c2x, int32_t c2y, int32_t x1, int32_t y1, int depth) {
    int32_t dx1 = cos_math::abs_i(c1x * 3 - x0 * 2 - x1);
    int32_t dy1 = cos_math::abs_i(c1y * 3 - y0 * 2 - y1);
    int32_t dx2 = cos_math::abs_i(c2x * 3 - x0 - x1 * 2);
    int32_t dy2 = cos_math::abs_i(c2y * 3 - y0 - y1 * 2);

    if (depth >= 7 || (dx1 + dy1 + dx2 + dy2) <= 96) {
        add_edge_fp8(x0, y0, x1, y1);
        return;
    }

    int32_t x01   = (x0 + c1x) >> 1,   y01   = (y0 + c1y) >> 1;
    int32_t x12   = (c1x + c2x) >> 1,  y12   = (c1y + c2y) >> 1;
    int32_t x23   = (c2x + x1) >> 1,   y23   = (c2y + y1) >> 1;
    int32_t x012  = (x01 + x12) >> 1,  y012  = (y01 + y12) >> 1;
    int32_t x123  = (x12 + x23) >> 1,  y123  = (y12 + y23) >> 1;
    int32_t x0123 = (x012 + x123) >> 1, y0123 = (y012 + y123) >> 1;

    subdivide_cubic(x0, y0, x01, y01, x012, y012, x0123, y0123, depth + 1);
    subdivide_cubic(x0123, y0123, x123, y123, x23, y23, x1, y1, depth + 1);
}

void VectorPath::cubic_to_fp8(int32_t c1x, int32_t c1y, int32_t c2x, int32_t c2y, int32_t x, int32_t y) {
    if (!has_cur) {
        move_to_fp8(x, y);
        return;
    }
    subdivide_cubic(cur_x, cur_y, c1x, c1y, c2x, c2y, x, y, 0);
    cur_x = x;
    cur_y = y;
}

void VectorPath::close_contour() {
    if (has_cur && (cur_x != start_x || cur_y != start_y)) {
        add_edge_fp8(cur_x, cur_y, start_x, start_y);
    }
    cur_x = start_x;
    cur_y = start_y;
}

void VectorPath::add_circle_16(int cx16, int cy16, int r16, bool ccw) {
    const int N = 32;
    for (int i = 0; i <= N; i++) {
        int ang = ccw ? (1024 - (i * 1024) / N) : ((i * 1024) / N);
        int px16 = cx16 + (cos_math::cos1024(ang) * r16) / 256;
        int py16 = cy16 + (cos_math::sin1024(ang) * r16) / 256;
        if (i == 0) move_to_16(px16, py16);
        else        line_to_16(px16, py16);
    }
    close_contour();
}

void VectorPath::add_ring_16(int cx16, int cy16, int r_outer16, int r_inner16) {
    add_circle_16(cx16, cy16, r_outer16, false);
    add_circle_16(cx16, cy16, r_inner16, true);
}

void VectorPath::add_round_rect_16(int x16, int y16, int w16, int h16, int r16) {
    if (r16 * 2 > w16) r16 = w16 / 2;
    if (r16 * 2 > h16) r16 = h16 / 2;
    if (r16 <= 0) {
        move_to_16(x16, y16);
        line_to_16(x16 + w16, y16);
        line_to_16(x16 + w16, y16 + h16);
        line_to_16(x16, y16 + h16);
        close_contour();
        return;
    }
    /* Kappa ~ 0.55228 -> 141 / 256 for cubic Bezier quarter-circles */
    int k16 = (r16 * 141) >> 8;
    move_to_16(x16 + r16, y16);
    line_to_16(x16 + w16 - r16, y16);
    cubic_to_16(x16 + w16 - r16 + k16, y16, x16 + w16, y16 + r16 - k16, x16 + w16, y16 + r16);
    line_to_16(x16 + w16, y16 + h16 - r16);
    cubic_to_16(x16 + w16, y16 + h16 - r16 + k16, x16 + w16 - r16 + k16, y16 + h16, x16 + w16 - r16, y16 + h16);
    line_to_16(x16 + r16, y16 + h16);
    cubic_to_16(x16 + r16 - k16, y16 + h16, x16, y16 + h16 - r16 + k16, x16, y16 + h16 - r16);
    line_to_16(x16, y16 + r16);
    cubic_to_16(x16, y16 + r16 - k16, x16 + r16 - k16, y16, x16 + r16, y16);
    close_contour();
}

void VectorPath::add_stroke_segment_16(int x0_16, int y0_16, int x1_16, int y1_16, int half_w16, bool round_cap) {
    int dx = x1_16 - x0_16;
    int dy = y1_16 - y0_16;
    int len = (int)cos_math::isqrt32((uint32_t)(dx * dx + dy * dy));
    if (len == 0) {
        if (round_cap) add_circle_16(x0_16, y0_16, half_w16);
        return;
    }
    int nx = (-dy * half_w16) / len;
    int ny = ( dx * half_w16) / len;

    move_to_16(x0_16 + nx, y0_16 + ny);
    line_to_16(x1_16 + nx, y1_16 + ny);
    line_to_16(x1_16 - nx, y1_16 - ny);
    line_to_16(x0_16 - nx, y0_16 - ny);
    close_contour();

    if (round_cap && half_w16 >= 8) {
        add_circle_16(x0_16, y0_16, half_w16, false);
        add_circle_16(x1_16, y1_16, half_w16, false);
    }
}

void VectorPath::add_arc_stroke_16(int cx16, int cy16, int r16, int ang0_1024, int ang1_1024, int half_w16) {
    int steps = 16;
    int ro = r16 + half_w16;
    int ri = cos_math::max_i(0, r16 - half_w16);

    for (int i = 0; i <= steps; i++) {
        int a = ang0_1024 + ((ang1_1024 - ang0_1024) * i) / steps;
        int px = cx16 + (cos_math::cos1024(a) * ro) / 256;
        int py = cy16 + (cos_math::sin1024(a) * ro) / 256;
        if (i == 0) move_to_16(px, py);
        else        line_to_16(px, py);
    }
    for (int i = steps; i >= 0; i--) {
        int a = ang0_1024 + ((ang1_1024 - ang0_1024) * i) / steps;
        int px = cx16 + (cos_math::cos1024(a) * ri) / 256;
        int py = cy16 + (cos_math::sin1024(a) * ri) / 256;
        line_to_16(px, py);
    }
    close_contour();
}

static int parse_svg_int(const char*& p) {
    while (*p == ' ' || *p == ',' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    int sign = 1;
    if (*p == '-') { sign = -1; p++; }
    else if (*p == '+') { p++; }
    int val = 0;
    while (*p >= '0' && *p <= '9') {
        val = val * 10 + (*p - '0');
        p++;
    }
    return val * sign;
}

void VectorPath::append_svg_norm1000(const char* d, int x_px, int y_px, int w_px, int h_px) {
    if (!d) return;
    const char* p = d;
    int ox256 = x_px * 256;
    int oy256 = y_px * 256;

    auto tx = [&](int nx) -> int32_t { return ox256 + (nx * w_px * 256) / 1000; };
    auto ty = [&](int ny) -> int32_t { return oy256 + (ny * h_px * 256) / 1000; };

    while (*p) {
        while (*p == ' ' || *p == ',' || *p == '\t' || *p == '\n' || *p == '\r') p++;
        if (!*p) break;
        char cmd = *p++;
        if (cmd == 'M') {
            int x = parse_svg_int(p);
            int y = parse_svg_int(p);
            move_to_fp8(tx(x), ty(y));
        } else if (cmd == 'L') {
            int x = parse_svg_int(p);
            int y = parse_svg_int(p);
            line_to_fp8(tx(x), ty(y));
        } else if (cmd == 'Q') {
            int cx = parse_svg_int(p);
            int cy = parse_svg_int(p);
            int x  = parse_svg_int(p);
            int y  = parse_svg_int(p);
            quad_to_fp8(tx(cx), ty(cy), tx(x), ty(y));
        } else if (cmd == 'C') {
            int x1 = parse_svg_int(p);
            int y1 = parse_svg_int(p);
            int x2 = parse_svg_int(p);
            int y2 = parse_svg_int(p);
            int x  = parse_svg_int(p);
            int y  = parse_svg_int(p);
            cubic_to_fp8(tx(x1), ty(y1), tx(x2), ty(y2), tx(x), ty(y));
        } else if (cmd == 'Z' || cmd == 'z') {
            close_contour();
        }
    }
}

struct ScanHit {
    int32_t x256;
    int16_t dir;
};

static void rasterize_row_8x(const VecEdge* edges, int edge_count,
                             int py, int bx0, int bw, uint16_t* row_cov, bool even_odd) {
    memset(row_cov, 0, (size_t)bw * sizeof(uint16_t));

    int32_t row_y_top = py * 256;
    int32_t row_y_bot = row_y_top + 256;

    /* Pre-filter edges overlapping this pixel row [row_y_top, row_y_bot] */
    int active_idx[256];
    int active_cnt = 0;
    for (int i = 0; i < edge_count && active_cnt < 256; i++) {
        int32_t ey0 = edges[i].y0;
        int32_t ey1 = edges[i].y1;
        int32_t emin = ey0 < ey1 ? ey0 : ey1;
        int32_t emax = ey0 > ey1 ? ey0 : ey1;
        if (emax > row_y_top && emin < row_y_bot) {
            active_idx[active_cnt++] = i;
        }
    }
    if (active_cnt == 0) return;

    ScanHit hits[128];
    int32_t base_x256 = bx0 * 256;
    int32_t max_w256  = bw * 256;

    for (int sub = 0; sub < 8; sub++) {
        int32_t sy = row_y_top + sub * 32 + 16;
        int hcnt = 0;

        for (int a = 0; a < active_cnt; a++) {
            const VecEdge& e = edges[active_idx[a]];
            bool up   = (e.y0 <= sy && e.y1 > sy);
            bool down = (e.y1 <= sy && e.y0 > sy);
            if (!up && !down) continue;

            int32_t ix = e.x0 + mul_div_exact(e.x1 - e.x0, sy - e.y0, e.y1 - e.y0);
            if (hcnt < 128) {
                hits[hcnt].x256 = ix;
                hits[hcnt].dir  = up ? 1 : -1;
                hcnt++;
            }
        }
        if (hcnt < 2) continue;

        /* Insertion sort intersections by x256 */
        for (int i = 1; i < hcnt; i++) {
            ScanHit key = hits[i];
            int j = i - 1;
            while (j >= 0 && hits[j].x256 > key.x256) {
                hits[j + 1] = hits[j];
                j--;
            }
            hits[j + 1] = key;
        }

        int winding = 0;
        int32_t span_start = 0;
        bool inside = false;

        for (int i = 0; i < hcnt; i++) {
            winding += hits[i].dir;
            bool now_in = even_odd ? ((winding & 1) != 0) : (winding != 0);
            if (!inside && now_in) {
                span_start = hits[i].x256;
                inside = true;
            } else if (inside && !now_in) {
                int32_t xl = cos_math::clamp_i(span_start - base_x256, 0, max_w256);
                int32_t xr = cos_math::clamp_i(hits[i].x256 - base_x256, 0, max_w256);
                if (xr > xl) {
                    int p0 = xl >> 8;
                    int p1 = xr >> 8;
                    if (p0 == p1) {
                        row_cov[p0] = (uint16_t)(row_cov[p0] + (xr - xl));
                    } else {
                        row_cov[p0] = (uint16_t)(row_cov[p0] + (256 - (xl & 255)));
                        for (int p = p0 + 1; p < p1; p++) {
                            row_cov[p] = (uint16_t)(row_cov[p] + 256);
                        }
                        if (p1 < bw && (xr & 255)) {
                            row_cov[p1] = (uint16_t)(row_cov[p1] + (xr & 255));
                        }
                    }
                }
                inside = false;
            }
        }
    }
}

void VectorPath::fill_to_canvas(Canvas& cv, uint32_t color, uint8_t opacity, bool even_odd) const {
    if (edge_count == 0 || opacity == 0) return;

    int bx0 = cos_math::max_i(min_x >> 8, cv.clip_x0);
    int by0 = cos_math::max_i(min_y >> 8, cv.clip_y0);
    int bx1 = cos_math::min_i((max_x >> 8) + 2, cv.clip_x1);
    int by1 = cos_math::min_i((max_y >> 8) + 2, cv.clip_y1);
    int bw  = bx1 - bx0;
    if (bw <= 0 || by0 >= by1) return;
    if (bw > 2048) bw = 2048;

    uint16_t row_cov[2048];
    for (int py = by0; py < by1; py++) {
        rasterize_row_8x(edges, edge_count, py, bx0, bw, row_cov, even_odd);
        for (int i = 0; i < bw; i++) {
            uint32_t c = row_cov[i];
            if (!c) continue;
            uint8_t a = (uint8_t)((c * 255U + 1024U) >> 11);
            if (opacity != 255) a = (uint8_t)((a * opacity) >> 8);
            cv.blend_pixel(bx0 + i, py, color, a);
        }
    }
}

void VectorPath::fill_gradient_to_canvas(Canvas& cv, uint32_t c_top, uint32_t c_mid, uint32_t c_bot,
                                         uint8_t opacity, bool even_odd) const {
    if (edge_count == 0 || opacity == 0) return;

    int raw_y0 = min_y >> 8;
    int raw_y1 = (max_y >> 8) + 1;
    int span_h = cos_math::max_i(1, raw_y1 - raw_y0);

    int bx0 = cos_math::max_i(min_x >> 8, cv.clip_x0);
    int by0 = cos_math::max_i(raw_y0, cv.clip_y0);
    int bx1 = cos_math::min_i((max_x >> 8) + 2, cv.clip_x1);
    int by1 = cos_math::min_i(raw_y1 + 1, cv.clip_y1);
    int bw  = bx1 - bx0;
    if (bw <= 0 || by0 >= by1) return;
    if (bw > 2048) bw = 2048;

    uint16_t row_cov[2048];
    for (int py = by0; py < by1; py++) {
        rasterize_row_8x(edges, edge_count, py, bx0, bw, row_cov, even_odd);
        int t512 = cos_math::clamp_i(((py - raw_y0) * 512) / span_h, 0, 512);
        uint32_t row_col = (t512 <= 256) ? lerp_color(c_top, c_mid, t512)
                                         : lerp_color(c_mid, c_bot, t512 - 256);
        for (int i = 0; i < bw; i++) {
            uint32_t c = row_cov[i];
            if (!c) continue;
            uint8_t a = (uint8_t)((c * 255U + 1024U) >> 11);
            if (opacity != 255) a = (uint8_t)((a * opacity) >> 8);
            cv.blend_pixel(bx0 + i, py, row_col, a);
        }
    }
}

void VectorPath::rasterize_alpha(uint8_t* dst_alpha, int bx, int by, int bw, int bh, bool even_odd) const {
    if (!dst_alpha || bw <= 0 || bh <= 0) return;
    memset(dst_alpha, 0, (size_t)(bw * bh));
    if (edge_count == 0 || bw > 512) return;

    uint16_t row_cov[512];
    for (int r = 0; r < bh; r++) {
        rasterize_row_8x(edges, edge_count, by + r, bx, bw, row_cov, even_odd);
        uint8_t* out = dst_alpha + r * bw;
        for (int c = 0; c < bw; c++) {
            uint32_t cov = row_cov[c];
            if (cov) {
                uint32_t a = (cov * 255U + 1024U) >> 11;
                /* Subtle gamma stem-contrast boost for crisp UI TrueType text */
                uint32_t boosted = a + ((a * (255U - a)) >> 9);
                out[c] = (uint8_t)(boosted > 255U ? 255U : boosted);
            }
        }
    }
}
