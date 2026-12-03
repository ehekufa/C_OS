#ifndef COS_VECTOR2D_HPP
#define COS_VECTOR2D_HPP

#include "canvas.hpp"

/*
 * 2D Subpixel Vector Path & Scanline Anti-Aliased Rasterizer
 * Coordinates passed to builders are in 1/16th pixel units (or float-free 24.8 fixed point internally).
 * Helper methods accept pixel*16 (sub16) or pixel*256 (fp8) coordinates.
 */

struct VecEdge {
    int32_t x0, y0;
    int32_t x1, y1;
};

class VectorPath {
public:
    static const int MAX_EDGES = 3072;
    VecEdge edges[MAX_EDGES];
    int     edge_count;

    int32_t start_x, start_y;
    int32_t cur_x, cur_y;
    bool    has_cur;

    int32_t min_x, min_y, max_x, max_y;

    VectorPath() { clear(); }

    void clear();

    /* Coordinates in 24.8 fixed-point (1 pixel = 256 units) */
    void move_to_fp8(int32_t x, int32_t y);
    void line_to_fp8(int32_t x, int32_t y);
    void quad_to_fp8(int32_t cx, int32_t cy, int32_t x, int32_t y);
    void cubic_to_fp8(int32_t c1x, int32_t c1y, int32_t c2x, int32_t c2y, int32_t x, int32_t y);
    void close_contour();

    /* Convenience pixel-space helpers (1 unit = 1/16 pixel for crisp subpixel icon design) */
    void move_to_16(int x16, int y16)  { move_to_fp8(x16 * 16, y16 * 16); }
    void line_to_16(int x16, int y16)  { line_to_fp8(x16 * 16, y16 * 16); }
    void quad_to_16(int cx16, int cy16, int x16, int y16) {
        quad_to_fp8(cx16 * 16, cy16 * 16, x16 * 16, y16 * 16);
    }
    void cubic_to_16(int c1x16, int c1y16, int c2x16, int c2y16, int x16, int y16) {
        cubic_to_fp8(c1x16 * 16, c1y16 * 16, c2x16 * 16, c2y16 * 16, x16 * 16, y16 * 16);
    }

    /* High-level vector shape builders (coords in 1/16th pixel) */
    void add_circle_16(int cx16, int cy16, int r16, bool ccw = false);
    void add_ring_16(int cx16, int cy16, int r_outer16, int r_inner16);
    void add_round_rect_16(int x16, int y16, int w16, int h16, int r16);
    void add_stroke_segment_16(int x0_16, int y0_16, int x1_16, int y1_16, int half_w16, bool round_cap = true);
    void add_arc_stroke_16(int cx16, int cy16, int r16, int ang0_1024, int ang1_1024, int half_w16);

    /* Parse normalized 0..1000 SVG Bezier path ("M x,y L x,y C x1,y1,x2,y2,x,y Q cx,cy,x,y Z") */
    void append_svg_norm1000(const char* d, int x_px, int y_px, int w_px, int h_px);

    /* Rasterize path with 8x vertical x 256x horizontal subpixel anti-aliasing */
    void fill_to_canvas(Canvas& cv, uint32_t color, uint8_t opacity = 255, bool even_odd = false) const;
    void fill_gradient_to_canvas(Canvas& cv, uint32_t c_top, uint32_t c_mid, uint32_t c_bot,
                                 uint8_t opacity = 255, bool even_odd = false) const;
    void rasterize_alpha(uint8_t* dst_alpha, int bx, int by, int bw, int bh, bool even_odd = false) const;

private:
    void add_edge_fp8(int32_t x0, int32_t y0, int32_t x1, int32_t y1);
    void subdivide_quad(int32_t x0, int32_t y0, int32_t cx, int32_t cy, int32_t x1, int32_t y1, int depth);
    void subdivide_cubic(int32_t x0, int32_t y0, int32_t c1x, int32_t c1y,
                         int32_t c2x, int32_t c2y, int32_t x1, int32_t y1, int depth);
};

#endif
