#include "wallpaper.hpp"
#include "vector2d.hpp"
#include "math_util.hpp"
#include "pmm.h"
#include "string.h"

namespace cos_wallpaper {

static uint32_t* desktop_buf = nullptr;
static int       desk_w = 1280;
static int       desk_h = 720;
static int       active_wp = 1; /* Default: Ubuntu 25.10 Questing Quokka Aubergine */
static uint32_t* thumbs[WALLPAPER_COUNT] = {nullptr};

struct Pt2 { int x, y; };

/* Questing Quokka silhouette polygon in normalized -1000..+1000 circle space */
static const Pt2 quokka_poly[] = {
    {-245, -245}, {-185, -305}, {-115, -345},
    {-98,  -460}, {-66,  -468}, {-48,  -372},
    {-16,  -425}, { 16,  -396}, { 12,  -328},
    { 98,  -292}, {215,  -224}, {322,  -122},
    {396,   18},  {418,   160}, {392,   292},
    {492,  394},  {592,   446}, {614,   468},
    {556,  482},  {418,   446}, {306,   386},
    {244,  408},  {208,   468}, { 64,   470},
    { 48,  444},  {144,   424}, {164,   354},
    { 92,  364},  {-16,   368}, {-28,   344},
    { 44,  322},  { 56,   232}, {-18,   146},
    {-54,   48},  {-116,   82}, {-148,  128},
    {-172, 110},  {-156,   32}, {-110,  -38},
    {-136,-126},  {-208, -176}, {-252, -214}
};
static const int QUOKKA_PTS = (int)(sizeof(quokka_poly) / sizeof(quokka_poly[0]));

/* Winding trail polyline in normalized -1000..+1000 circle space */
static const Pt2 trail_pts[] = {
    {-960, -150}, {-740, -165}, {-530, -205},
    {-330, -190}, {-280, -135}, {-215,  -35},
    {-215,  110}, {-140,  215}, { -75,  330},
    { -65,  465}, {  15,  580}, {  25,  760},
    {  20,  985}
};
static const int TRAIL_PTS = (int)(sizeof(trail_pts) / sizeof(trail_pts[0]));

static bool point_in_quokka(int nx, int ny) {
    if (nx < -270 || nx > 630 || ny < -480 || ny > 495) return false;
    bool inside = false;
    for (int i = 0, j = QUOKKA_PTS - 1; i < QUOKKA_PTS; j = i++) {
        int xi = quokka_poly[i].x, yi = quokka_poly[i].y;
        int xj = quokka_poly[j].x, yj = quokka_poly[j].y;
        bool intersect = ((yi > ny) != (yj > ny)) &&
                         (nx < (xj - xi) * (ny - yi) / ((yj - yi) != 0 ? (yj - yi) : 1) + xi);
        if (intersect) inside = !inside;
    }
    return inside;
}

/* Smooth multi-octave topographic elevation function in -1000..+1000 space */
static int topo_band(int nx, int ny) {
    int v1 = cos_math::sin1024(((nx + 600) * 520) / 1000) + cos_math::cos1024(((ny + 500) * 480) / 1000);
    int v2 = cos_math::sin1024(((nx - ny) * 820) / 1000 + 180);
    int v3 = cos_math::cos1024(((nx * 2 + ny) * 620) / 1000);
    int r2 = (nx * nx + ny * ny) / 1800;
    int elev = 2000 + v1 * 3 + v2 * 2 + v3 * 2 - (r2 / 3);
    return elev / 95;
}

static void draw_dashed_segment(Canvas& cv, int x0, int y0, int x1, int y1, uint32_t col, uint8_t alpha, int dash_len) {
    int dx = x1 - x0;
    int dy = y1 - y0;
    int dist = (int)cos_math::isqrt32((uint32_t)(dx * dx + dy * dy));
    if (dist < 1) return;
    int step = dash_len * 2;
    for (int d = 0; d < dist; d += step) {
        int d_end = cos_math::min_i(d + dash_len, dist);
        int sx = x0 + (dx * d) / dist;
        int sy = y0 + (dy * d) / dist;
        int ex = x0 + (dx * d_end) / dist;
        int ey = y0 + (dy * d_end) / dist;
        cv.draw_line(sx, sy, ex, ey, col, alpha);
    }
}

static void render_aubergine_facets(Canvas& cv, uint32_t c_tl, uint32_t c_mid, uint32_t c_br, bool split_dark = false) {
    int w = cv.width;
    int h = cv.height;
    for (int y = 0; y < h; y++) {
        int ty = (y * 256) / (h > 1 ? h - 1 : 1);
        uint32_t row_left  = lerp_color(c_tl, c_mid, ty);
        uint32_t row_right = lerp_color(c_mid, c_br, ty);
        for (int x = 0; x < w; x++) {
            if (split_dark && x >= w / 2) {
                int tx = (x * 256) / (w > 1 ? w - 1 : 1);
                cv.pixels[y * w + x] = lerp_color(0xFF232327U, 0xFF18181CU, (tx + ty) >> 1);
                continue;
            }
            int tx = (x * 256) / (w > 1 ? w - 1 : 1);
            uint32_t base = lerp_color(row_left, row_right, tx);

            /* Canonical geometric silk folds (upper-left wedge & lower-right ribbon) */
            if (x * 10 + y * 22 < w * 4) {
                base = lerp_color(base, 0xFF1A0418U, 55);
            } else if (x * 14 + y * 26 < w * 7) {
                base = lerp_color(base, 0xFF280722U, 30);
            }
            if (x * 18 - y * 10 > w * 10) {
                base = lerp_color(base, 0xFF7B2056U, 38);
            }
            cv.pixels[y * w + x] = base;
        }
    }
}

static void render_quokka_emblem(Canvas& cv, int cx, int cy, int radius,
                                 uint32_t contour_col, uint8_t contour_alpha,
                                 uint32_t quokka_fill, uint8_t fill_alpha,
                                 uint32_t outline_col, uint8_t outline_alpha,
                                 bool draw_topo) {
    if (radius < 8) return;

    if (draw_topo) {
        cv.stroke_circle(cx, cy, radius, 1, contour_col, contour_alpha);
        int r2 = radius * radius;
        int step = (radius < 60) ? 2 : 1;
        for (int dy = -radius + 1; dy < radius - 1; dy += step) {
            for (int dx = -radius + 1; dx < radius - 1; dx += step) {
                if (dx * dx + dy * dy >= r2 - radius * 2) continue;
                int nx = (dx * 1000) / radius;
                int ny = (dy * 1000) / radius;
                if (point_in_quokka(nx, ny)) continue;

                int b0 = topo_band(nx, ny);
                int b1 = topo_band(((dx + step) * 1000) / radius, ny);
                int b2 = topo_band(nx, ((dy + step) * 1000) / radius);
                if (b0 != b1 || b0 != b2) {
                    cv.blend_pixel(cx + dx, cy + dy, contour_col, contour_alpha);
                }
            }
        }
    }

    /* Smooth subpixel VectorPath silhouette fill */
    if (fill_alpha > 0) {
        VectorPath qp;
        for (int i = 0; i < QUOKKA_PTS; i++) {
            int px256 = cx * 256 + (quokka_poly[i].x * radius * 256) / 1000;
            int py256 = cy * 256 + (quokka_poly[i].y * radius * 256) / 1000;
            if (i == 0) qp.move_to_fp8(px256, py256);
            else        qp.line_to_fp8(px256, py256);
        }
        qp.close_contour();
        qp.fill_to_canvas(cv, quokka_fill, fill_alpha, false);
    }

    /* Smooth subpixel anti-aliased Quokka vector outline */
    if (outline_alpha > 0) {
        int stroke_r16 = (radius >= 100) ? 14 : 9;
        for (int i = 0; i < QUOKKA_PTS; i++) {
            int j = (i + 1) % QUOKKA_PTS;
            int x0_16 = cx * 16 + (quokka_poly[i].x * radius * 16) / 1000;
            int y0_16 = cy * 16 + (quokka_poly[i].y * radius * 16) / 1000;
            int x1_16 = cx * 16 + (quokka_poly[j].x * radius * 16) / 1000;
            int y1_16 = cy * 16 + (quokka_poly[j].y * radius * 16) / 1000;
            cv.draw_capsule_16(x0_16, y0_16, x1_16, y1_16, stroke_r16, outline_col, outline_alpha);
        }
    }

    /* Dashed trail & waypoint circle if topographic mode */
    if (draw_topo && radius >= 24) {
        int dash = cos_math::max_i(2, radius / 42);
        for (int i = 0; i < TRAIL_PTS - 1; i++) {
            int x0 = cx + (trail_pts[i].x * radius) / 1000;
            int y0 = cy + (trail_pts[i].y * radius) / 1000;
            int x1 = cx + (trail_pts[i + 1].x * radius) / 1000;
            int y1 = cy + (trail_pts[i + 1].y * radius) / 1000;
            draw_dashed_segment(cv, x0, y0, x1, y1, outline_col, outline_alpha, dash);
        }
        int wx = cx + (-530 * radius) / 1000;
        int wy = cy + (-205 * radius) / 1000;
        cv.stroke_circle(wx, wy, cos_math::max_i(2, radius / 36), 1, outline_col, outline_alpha);
    }
}

static void render_wallpaper_to(Canvas& cv, int idx) {
    int w = cv.width;
    int h = cv.height;
    int cx = w / 2;
    int cy = h / 2 + h / 36;
    int rad = (h * 34) / 100;

    switch (idx) {
        case 0: {
            /* [0] Stormy Ocean Lightning */
            int horizon = (h * 68) / 100;
            for (int y = 0; y < horizon; y++) {
                int t = (y * 256) / (horizon > 1 ? horizon : 1);
                uint32_t sky = lerp_color(0xFF0A1936U, 0xFF284B7EU, t);
                for (int x = 0; x < w; x++) {
                    int cloud = cos_math::sin1024((x * 900) / w + (y * 700) / h) +
                                cos_math::cos1024((x * 1700) / w - (y * 900) / h);
                    if (cloud > 80) sky = lerp_color(sky, 0xFF142448U, (cloud - 80) / 2);
                    cv.pixels[y * w + x] = sky;
                }
            }
            /* Horizon glow & lightning bolt */
            cv.fill_circle(cx + w / 14, horizon - h / 12, h / 5, 0xFFA8C8FFU, 65);
            for (int y = horizon; y < h; y++) {
                int t = ((y - horizon) * 256) / (h - horizon > 1 ? h - horizon : 1);
                uint32_t sea = lerp_color(0xFF1D3B6BU, 0xFF071022U, t);
                cv.fill_rect(0, y, w, 1, sea);
                /* Shimmering reflection */
                int rw = cos_math::max_i(4, (w / 14) - (t * w) / 4000);
                cv.fill_rect_alpha(cx + w / 14 - rw / 2, y, rw, 1, 0xFFDCEBFFU, (uint8_t)(160 - (t >> 1)));
            }
            int bx = cx + w / 14;
            cv.draw_thick_line(bx, horizon - h / 5, bx - w / 90, horizon - h / 10, 1, 0xFFFFFFFFU, 240);
            cv.draw_thick_line(bx - w / 90, horizon - h / 10, bx + w / 120, horizon, 1, 0xFFFFFFFFU, 255);
            break;
        }

        case 1:
        default: {
            /* [1] Default Android 15/16 Material You Pastel Violet & Lavender Silk Waves
             * Precomputed 1/16-subpixel wave heights + smooth feathering (zero stair-stepping!) */
            static int w1_16[2048];
            static int w2_16[2048];
            int max_w = cos_math::min_i(w, 2048);
            for (int x = 0; x < max_w; x++) {
                w1_16[x] = ((h * 46 * 16) / 100) + (cos_math::sin1024((x * 620) / w + 80) * h * 16) / 1500;
                w2_16[x] = ((h * 68 * 16) / 100) + (cos_math::cos1024((x * 780) / w - 120) * h * 16) / 1400;
            }
            for (int y = 0; y < h; y++) {
                int ty = (y * 256) / (h > 1 ? h - 1 : 1);
                int y16 = y * 16 + 8;
                uint32_t row_l = lerp_color(0xFF381E72U, 0xFF6750A4U, ty);
                uint32_t row_r = lerp_color(0xFF6750A4U, 0xFF9A82DBU, ty);
                for (int x = 0; x < max_w; x++) {
                    int tx = (x * 256) / (w > 1 ? w - 1 : 1);
                    uint32_t base = lerp_color(row_l, row_r, tx);

                    int dy1 = y16 - w1_16[x];
                    if (dy1 > -24) {
                        int edge_cov = cos_math::clamp_i(((dy1 + 24) * 256) / 48, 0, 256);
                        int d = cos_math::min_i(256, (cos_math::max_i(0, dy1) * 20) / (h > 1 ? h : 1) + 48);
                        base = lerp_color(base, 0xFFB69DF8U, ((d >> 1) * edge_cov) >> 8);
                    }
                    int dy2 = y16 - w2_16[x];
                    if (dy2 > -24) {
                        int edge_cov = cos_math::clamp_i(((dy2 + 24) * 256) / 48, 0, 256);
                        int d = cos_math::min_i(256, (cos_math::max_i(0, dy2) * 24) / (h > 1 ? h : 1) + 64);
                        base = lerp_color(base, 0xFF4F378BU, ((d >> 1) * edge_cov) >> 8);
                    }
                    cv.pixels[y * w + x] = base;
                }
            }
            /* Soft Material You decorative clover / organic orbs (16x subpixel smooth) */
            int orb_r = (h * 22) / 100;
            cv.fill_circle_f16((cx - orb_r / 2) * 16, (cy - orb_r / 3) * 16, orb_r * 16, 0xFFEADDFFU, 42);
            cv.fill_circle_f16((cx + orb_r / 2) * 16, (cy + orb_r / 4) * 16, ((orb_r * 4) / 5) * 16, 0xFFD0BCFFU, 48);
            cv.stroke_circle_f16((cx - orb_r / 2) * 16, (cy - orb_r / 3) * 16, orb_r * 16, 16, 0xFFFFFFFFU, 55);
            break;
        }

        case 2: {
            /* [2] Vibrant Orange-Magenta Quokka Silhouette */
            for (int y = 0; y < h; y++) {
                int ty = (y * 256) / (h > 1 ? h - 1 : 1);
                uint32_t l = lerp_color(0xFFF26722U, 0xFFD9383AU, ty);
                uint32_t r = lerp_color(0xFFD9383AU, 0xFF771766U, ty);
                cv.fill_gradient_h(0, y, w, 1, l, r);
            }
            render_quokka_emblem(cv, cx, cy, rad,
                                 0xFFFFFFFFU, 0,
                                 0xFFFBD0BCU, 145,
                                 0xFFFFE6DAU, 180,
                                 false);
            break;
        }

        case 3: {
            /* [3] Desert Dunes & Camel Caravan */
            cv.fill_gradient_v(0, 0, w, h, 0xFF19589CU, 0xFFF28B30U);
            for (int x = 0; x < w; x++) {
                int d1 = (h * 38) / 100 + (cos_math::sin1024((x * 650) / w) * h) / 2200;
                int d2 = (h * 58) / 100 + (cos_math::cos1024((x * 900) / w + 120) * h) / 1800;
                cv.fill_gradient_v(x, d1, 1, h - d1, 0xFFF57921U, 0xFFC44114U);
                cv.fill_gradient_v(x, d2, 1, h - d2, 0xFF264E86U, 0xFFE96020U);
            }
            /* Stylized camel caravan silhouettes along ridge */
            for (int c = 0; c < 6; c++) {
                int kx = (w * (24 + c * 9)) / 100;
                int ky = (h * (54 + c * 2)) / 100;
                int cr = cos_math::max_i(2, h / 55);
                cv.fill_circle(kx, ky, cr, 0xFF1D1522U, 235);
                cv.fill_rect(kx - cr, ky, cr * 2, cr * 2, 0xFF1D1522U);
                cv.fill_circle(kx - cr - cr / 2, ky - cr / 2, cos_math::max_i(1, cr / 2), 0xFF1D1522U, 235);
            }
            break;
        }

        case 4: {
            /* [4] Warm Bokeh Botanical Macro */
            cv.fill_gradient_v(0, 0, w, h, 0xFFD8D6DCU, 0xFF4A3842U);
            cv.fill_circle(w / 4, h / 3, h / 4, 0xFFF4EDE4U, 110);
            cv.fill_circle((w * 3) / 4, h / 4, h / 3, 0xFFE8C8B8U, 95);
            for (int i = 0; i < 9; i++) {
                int sx = (w * (22 + i * 7)) / 100;
                int sy = (h * (42 + (i % 3) * 11)) / 100;
                cv.draw_thick_line(sx - w / 40, h, sx, sy, cos_math::max_i(1, h / 160), 0xFF5A2228U, 220);
                cv.fill_circle(sx, sy, cos_math::max_i(3, h / 36), 0xFFC8372DU, 235);
                cv.fill_circle(sx, sy - cos_math::max_i(2, h / 60), cos_math::max_i(2, h / 64), 0xFFF6C244U, 240);
            }
            break;
        }

        case 5: {
            /* [5] Split Plum / Dark Slate Quokka */
            render_aubergine_facets(cv, 0xFF3E0B2EU, 0xFF621947U, 0xFF2B0721U, true);
            render_quokka_emblem(cv, cx, cy, rad,
                                 0xFFA87898U, 75,
                                 0xFF281828U, 90,
                                 0xFFD8C8D6U, 175,
                                 true);
            break;
        }

        case 6: {
            /* [6] Dynamic Dusk Quokka Silhouette */
            render_aubergine_facets(cv, 0xFF421034U, 0xFF722050U, 0xFF2A0822U, false);
            render_quokka_emblem(cv, cx, cy, rad,
                                 0x00000000U, 0,
                                 0xFF280620U, 210,
                                 0xFF8C3B6CU, 120,
                                 false);
            break;
        }

        case 7: {
            /* [7] Midnight Obsidian Topographic Quokka */
            render_aubergine_facets(cv, 0xFF1C1C20U, 0xFF2B2B31U, 0xFF18181CU, false);
            render_quokka_emblem(cv, cx, cy, rad,
                                 0xFF585864U, 95,
                                 0xFF202025U, 160,
                                 0xFFB0B0BCU, 195,
                                 true);
            break;
        }

        case 8: {
            /* [8] Minimalist Graphite Studio */
            render_aubergine_facets(cv, 0xFF3C3C42U, 0xFF4A4A52U, 0xFF2E2E34U, false);
            render_quokka_emblem(cv, cx, cy, rad,
                                 0xFF6E6E78U, 70,
                                 0xFF3A3A40U, 90,
                                 0xFFA0A0AAU, 145,
                                 true);
            break;
        }

        case 9: {
            /* [9] Classic Ubuntu Aubergine Aurora */
            render_aubergine_facets(cv, 0xFF2C001EU, 0xFF5E2750U, 0xFF77216FU, false);
            cv.fill_circle((w * 72) / 100, (h * 34) / 100, h / 3, 0xFFE95420U, 36);
            break;
        }

        case 10: {
            /* [10] Warm Amber & Aubergine Swirls */
            for (int y = 0; y < h; y++) {
                int ty = (y * 256) / (h > 1 ? h - 1 : 1);
                uint32_t l = lerp_color(0xFFD46A28U, 0xFF8C2D46U, ty);
                uint32_t r = lerp_color(0xFF6B1D4AU, 0xFF2B0924U, ty);
                cv.fill_gradient_h(0, y, w, 1, l, r);
            }
            cv.stroke_circle(w / 3, (h * 3) / 4, h / 2, 2, 0xFFF8B070U, 95);
            cv.stroke_circle((w * 2) / 3, h / 3, h / 3, 1, 0xFFF8B070U, 85);
            cv.fill_circle((w * 75) / 100, (h * 24) / 100, cos_math::max_i(3, h / 48), 0xFFFFBA7AU, 175);
            break;
        }
    }
}

void init(int screen_w, int screen_h) {
    desk_w = screen_w;
    desk_h = screen_h;

    if (!desktop_buf) {
        desktop_buf = (uint32_t*)kmalloc((size_t)(desk_w * desk_h) * sizeof(uint32_t));
    }

    for (int i = 0; i < WALLPAPER_COUNT; i++) {
        if (!thumbs[i]) {
            thumbs[i] = (uint32_t*)kmalloc(THUMB_W * THUMB_H * sizeof(uint32_t));
        }
        if (thumbs[i]) {
            Canvas tcv(thumbs[i], THUMB_W, THUMB_H);
            render_wallpaper_to(tcv, i);
            /* Dynamic wallpaper clock badge on thumbnail #6 (matching screenshot!) */
            if (i == 6) {
                tcv.fill_circle(12, THUMB_H - 12, 6, 0xFF1A1A1EU, 200);
                tcv.stroke_circle(12, THUMB_H - 12, 5, 1, 0xFFFFFFFFU, 230);
                tcv.draw_line(12, THUMB_H - 12, 12, THUMB_H - 15, 0xFFFFFFFFU, 240);
                tcv.draw_line(12, THUMB_H - 12, 15, THUMB_H - 12, 0xFFFFFFFFU, 240);
            }
        }
    }

    set_active(active_wp);
}

void set_active(int idx) {
    if (idx < 0 || idx >= WALLPAPER_COUNT) idx = 1;
    active_wp = idx;
    if (desktop_buf) {
        Canvas dcv(desktop_buf, desk_w, desk_h);
        render_wallpaper_to(dcv, active_wp);
    }
}

int get_active() {
    return active_wp;
}

const uint32_t* get_desktop_buffer() {
    return desktop_buf;
}

const uint32_t* get_thumbnail(int idx) {
    if (idx < 0 || idx >= WALLPAPER_COUNT) return thumbs[1];
    return thumbs[idx];
}

const char* get_name(int idx) {
    static const char* names[WALLPAPER_COUNT] = {
        "Ocean Horizon Storm",
        "Questing Quokka (Default)",
        "Quokka Sunset Gradient",
        "Sahara Caravan Dunes",
        "Crimson Macro Flora",
        "Dual-Tone Plum & Slate",
        "Quokka Dusk (Dynamic)",
        "Obsidian Topographic",
        "Studio Graphite Minimal",
        "Ubuntu Classic Aurora",
        "Warm Amber Swirls"
    };
    if (idx < 0 || idx >= WALLPAPER_COUNT) return names[1];
    return names[idx];
}

} // namespace cos_wallpaper
