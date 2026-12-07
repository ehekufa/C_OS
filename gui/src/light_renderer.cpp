#include "cos_gfx.hpp"
#include "vbe.h"
#include "pmm.h"
#include "string.h"
#include "math.h"
#include "pit.h"

extern "C" {
extern const uint8_t cos_start_logo_32_start[];
extern const uint8_t cos_start_logo_32_end[];
extern const uint8_t font_ubuntu_regular_start[];
extern const uint8_t font_ubuntu_regular_end[];
extern const uint8_t font_ubuntu_medium_start[];
extern const uint8_t font_ubuntu_medium_end[];
extern const uint8_t font_ubuntu_mono_start[];
extern const uint8_t font_ubuntu_mono_end[];
}

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_malloc(size, userdata) ((void)(userdata), kmalloc(size))
#define STBTT_free(ptr, userdata) ((void)(userdata), kfree(ptr))
#define STBTT_assert(expr) ((void)0)
#include "stb_truetype.h"

namespace cos_gfx {
namespace {

static constexpr int DIRTY_MAX = 24;
static constexpr int ICON_SIDE = 32;
static constexpr int GLYPH_CACHE_MAX = 256;

struct FontFaceData {
    stbtt_fontinfo info;
    const uint8_t* bytes;
    size_t byte_count;
    int ascent;
    int descent;
    int line_gap;
    bool ready;
};

struct GlyphEntry {
    uint32_t codepoint;
    uint32_t stamp;
    uint16_t pixel_size;
    uint8_t face;
    uint8_t valid;
    int16_t width;
    int16_t height;
    int16_t x_offset;
    int16_t y_offset;
    int16_t advance;
    unsigned char* bitmap;
};

struct IconSurface {
    uint32_t pixel[ICON_SIDE * ICON_SIDE];
};

static uint8_t* g_fb;
static int g_width;
static int g_height;
static uint32_t g_pitch;
static uint32_t g_bpp;
static bool g_bgr;
static Rect g_dirty[DIRTY_MAX];
static int g_dirty_count;
static Rect g_clip;
static bool g_clip_enabled;
static FontFaceData g_fonts[3];
static GlyphEntry g_glyphs[GLYPH_CACHE_MAX];
static uint32_t g_glyph_stamp;
static IconSurface g_icons[ICON_COUNT];
static bool g_icons_ready;
static bool g_ready;

static int max_i(int a, int b) { return a > b ? a : b; }
static int min_i(int a, int b) { return a < b ? a : b; }

static constexpr uint8_t BAYER_8X8[8][8] = {
    { 0, 48, 12, 60,  3, 51, 15, 63},
    {32, 16, 44, 28, 35, 19, 47, 31},
    { 8, 56,  4, 52, 11, 59,  7, 55},
    {40, 24, 36, 20, 43, 27, 39, 23},
    { 2, 50, 14, 62,  1, 49, 13, 61},
    {34, 18, 46, 30, 33, 17, 45, 29},
    {10, 58,  6, 54,  9, 57,  5, 53},
    {42, 26, 38, 22, 41, 25, 37, 21}
};

static uint8_t bayer_threshold(int x, int y, int phase_x = 0, int phase_y = 0) {
    return BAYER_8X8[(y + phase_y) & 7][(x + phase_x) & 7];
}

static int ordered_dither_offset(uint8_t threshold, int quantization_step) {
    return (int)(((uint32_t)threshold * (uint32_t)quantization_step + 32U) / 64U) -
           quantization_step / 2;
}

static uint8_t clamp_u8(int value) {
    if (value < 0) return 0;
    if (value > 255) return 255;
    return (uint8_t)value;
}

struct RampChannel {
    uint32_t base;
    uint64_t remainder;
    uint32_t span;
};

static RampChannel make_ramp_channel(uint32_t from, uint32_t to,
                                     uint32_t position, uint32_t span) {
    if (span == 0) return {to, 0, 0};
    if (position > span) position = span;
    const uint64_t weighted = (uint64_t)from * (span - position) +
                              (uint64_t)to * position;
    return {(uint32_t)(weighted / span), weighted % span, span};
}

static uint32_t apply_ramp_channel(const RampChannel& channel,
                                   uint8_t threshold, bool dither) {
    uint32_t value = channel.base;
    if (dither && channel.span && value < 255U &&
        channel.remainder * 64U > (uint64_t)threshold * channel.span) {
        ++value;
    }
    return value;
}

static Rect intersect(Rect a, Rect b) {
    int x1 = max_i(a.x, b.x);
    int y1 = max_i(a.y, b.y);
    int x2 = min_i(a.x + a.w, b.x + b.w);
    int y2 = min_i(a.y + a.h, b.y + b.h);
    Rect out = {x1, y1, x2 - x1, y2 - y1};
    return out;
}

static bool touches(Rect a, Rect b) {
    return a.x <= b.x + b.w && b.x <= a.x + a.w &&
           a.y <= b.y + b.h && b.y <= a.y + a.h;
}

static Rect unite(Rect a, Rect b) {
    int x1 = min_i(a.x, b.x);
    int y1 = min_i(a.y, b.y);
    int x2 = max_i(a.x + a.w, b.x + b.w);
    int y2 = max_i(a.y + a.h, b.y + b.h);
    Rect out = {x1, y1, x2 - x1, y2 - y1};
    return out;
}

static uint64_t area(Rect rect) {
    return (uint64_t)(uint32_t)rect.w * (uint64_t)(uint32_t)rect.h;
}

static bool compact_merge(Rect a, Rect b) {
    Rect combined = unite(a, b);
    uint64_t separate_area = area(a) + area(b);
    /* Keep sparse updates (such as a window's border) as separate clips. */
    return area(combined) <= separate_area + separate_area / 4U;
}

static bool pixel_allowed(int x, int y) {
    if (x < 0 || y < 0 || x >= g_width || y >= g_height) return false;
    return !g_clip_enabled || (x >= g_clip.x && y >= g_clip.y &&
           x < g_clip.x + g_clip.w && y < g_clip.y + g_clip.h);
}

static void read_pixel(int x, int y, uint8_t* r, uint8_t* g, uint8_t* b) {
    const uint8_t* p = g_fb + (uint32_t)y * g_pitch + (uint32_t)x * (g_bpp / 8U);
    if (g_bgr) { *b = p[0]; *g = p[1]; *r = p[2]; }
    else       { *r = p[0]; *g = p[1]; *b = p[2]; }
}

static void put_pixel(int x, int y, uint32_t rgb, uint8_t opacity) {
    if (!opacity || !pixel_allowed(x, y)) return;
    uint8_t sr = (uint8_t)(rgb >> 16);
    uint8_t sg = (uint8_t)(rgb >> 8);
    uint8_t sb = (uint8_t)rgb;
    uint8_t* p = g_fb + (uint32_t)y * g_pitch + (uint32_t)x * (g_bpp / 8U);

    if (opacity != 255) {
        uint8_t dr, dg, db;
        read_pixel(x, y, &dr, &dg, &db);
        uint32_t a = opacity;
        uint32_t inv = 255U - a;
        sr = (uint8_t)((sr * a + dr * inv + 127U) / 255U);
        sg = (uint8_t)((sg * a + dg * inv + 127U) / 255U);
        sb = (uint8_t)((sb * a + db * inv + 127U) / 255U);
    }

    if (g_bgr) {
        p[0] = sb; p[1] = sg; p[2] = sr;
    } else {
        p[0] = sr; p[1] = sg; p[2] = sb;
    }
    if (g_bpp == 32U) p[3] = 0;
}

/* sRGB code values decoded to linear-light Q16 for crisp glyph coverage blends. */
static constexpr uint16_t SRGB_TO_LINEAR_Q16[256] = {
    0U, 20U, 40U, 60U, 80U, 99U, 119U, 139U,
    159U, 179U, 199U, 219U, 241U, 264U, 288U, 313U,
    340U, 367U, 396U, 427U, 458U, 491U, 526U, 562U,
    599U, 637U, 677U, 718U, 761U, 805U, 851U, 898U,
    947U, 997U, 1048U, 1101U, 1156U, 1212U, 1270U, 1330U,
    1391U, 1453U, 1517U, 1583U, 1651U, 1720U, 1790U, 1863U,
    1937U, 2013U, 2090U, 2170U, 2250U, 2333U, 2418U, 2504U,
    2592U, 2681U, 2773U, 2866U, 2961U, 3058U, 3157U, 3258U,
    3360U, 3464U, 3570U, 3678U, 3788U, 3900U, 4014U, 4129U,
    4247U, 4366U, 4488U, 4611U, 4736U, 4864U, 4993U, 5124U,
    5257U, 5392U, 5530U, 5669U, 5810U, 5953U, 6099U, 6246U,
    6395U, 6547U, 6700U, 6856U, 7014U, 7174U, 7335U, 7500U,
    7666U, 7834U, 8004U, 8177U, 8352U, 8528U, 8708U, 8889U,
    9072U, 9258U, 9445U, 9635U, 9828U, 10022U, 10219U, 10417U,
    10619U, 10822U, 11028U, 11235U, 11446U, 11658U, 11873U, 12090U,
    12309U, 12530U, 12754U, 12980U, 13209U, 13440U, 13673U, 13909U,
    14146U, 14387U, 14629U, 14874U, 15122U, 15371U, 15623U, 15878U,
    16135U, 16394U, 16656U, 16920U, 17187U, 17456U, 17727U, 18001U,
    18277U, 18556U, 18837U, 19121U, 19407U, 19696U, 19987U, 20281U,
    20577U, 20876U, 21177U, 21481U, 21787U, 22096U, 22407U, 22721U,
    23038U, 23357U, 23678U, 24002U, 24329U, 24658U, 24990U, 25325U,
    25662U, 26001U, 26344U, 26688U, 27036U, 27386U, 27739U, 28094U,
    28452U, 28813U, 29176U, 29542U, 29911U, 30282U, 30656U, 31033U,
    31412U, 31794U, 32179U, 32567U, 32957U, 33350U, 33745U, 34143U,
    34544U, 34948U, 35355U, 35764U, 36176U, 36591U, 37008U, 37429U,
    37852U, 38278U, 38706U, 39138U, 39572U, 40009U, 40449U, 40891U,
    41337U, 41785U, 42236U, 42690U, 43147U, 43606U, 44069U, 44534U,
    45002U, 45473U, 45947U, 46423U, 46903U, 47385U, 47871U, 48359U,
    48850U, 49344U, 49841U, 50341U, 50844U, 51349U, 51858U, 52369U,
    52884U, 53401U, 53921U, 54445U, 54971U, 55500U, 56032U, 56567U,
    57105U, 57646U, 58190U, 58737U, 59287U, 59840U, 60396U, 60955U,
    61517U, 62082U, 62650U, 63221U, 63795U, 64372U, 64952U, 65535U
};

static uint8_t linear_q16_to_srgb(uint32_t linear) {
    uint32_t low = 0;
    uint32_t high = 255;
    while (low < high) {
        uint32_t middle = (low + high) / 2U;
        if (SRGB_TO_LINEAR_Q16[middle] < linear) low = middle + 1U;
        else high = middle;
    }
    if (low == 0) return 0;
    uint32_t upper = SRGB_TO_LINEAR_Q16[low];
    uint32_t lower = SRGB_TO_LINEAR_Q16[low - 1U];
    return (uint8_t)(linear - lower <= upper - linear ? low - 1U : low);
}

static uint8_t blend_srgb_coverage(uint8_t source, uint8_t destination,
                                   uint8_t coverage) {
    const uint32_t inverse = 255U - coverage;
    const uint32_t linear =
        ((uint32_t)SRGB_TO_LINEAR_Q16[source] * coverage +
         (uint32_t)SRGB_TO_LINEAR_Q16[destination] * inverse + 127U) / 255U;
    return linear_q16_to_srgb(linear);
}

static void put_text_pixel(int x, int y, uint32_t rgb, uint8_t coverage) {
    if (coverage == 255U) {
        put_pixel(x, y, rgb, 255U);
        return;
    }
    if (!coverage || !pixel_allowed(x, y)) return;

    uint8_t dr, dg, db;
    read_pixel(x, y, &dr, &dg, &db);
    const uint8_t sr = (uint8_t)(rgb >> 16);
    const uint8_t sg = (uint8_t)(rgb >> 8);
    const uint8_t sb = (uint8_t)rgb;
    const uint8_t out_r = blend_srgb_coverage(sr, dr, coverage);
    const uint8_t out_g = blend_srgb_coverage(sg, dg, coverage);
    const uint8_t out_b = blend_srgb_coverage(sb, db, coverage);
    uint8_t* pixel = g_fb + (uint32_t)y * g_pitch + (uint32_t)x * (g_bpp / 8U);
    if (g_bgr) {
        pixel[0] = out_b; pixel[1] = out_g; pixel[2] = out_r;
    } else {
        pixel[0] = out_r; pixel[1] = out_g; pixel[2] = out_b;
    }
    if (g_bpp == 32U) pixel[3] = 0;
}

static void raw_clear(uint32_t rgb) {
    uint8_t r = (uint8_t)(rgb >> 16);
    uint8_t g = (uint8_t)(rgb >> 8);
    uint8_t b = (uint8_t)rgb;
    for (int y = 0; y < g_height; ++y) {
        uint8_t* row = g_fb + (uint32_t)y * g_pitch;
        if (g_bpp == 32U && g_bgr) {
            uint32_t px = (rgb & 0x00FFFFFFU);
            uint32_t* out = (uint32_t*)row;
            for (int x = 0; x < g_width; ++x) out[x] = px;
        } else {
            for (int x = 0; x < g_width; ++x) {
                uint8_t* p = row + (uint32_t)x * (g_bpp / 8U);
                if (g_bgr) { p[0] = b; p[1] = g; p[2] = r; }
                else       { p[0] = r; p[1] = g; p[2] = b; }
                if (g_bpp == 32U) p[3] = 0;
            }
        }
    }
}

static uint32_t icon_rgba(uint32_t rgb, uint8_t alpha = 255) {
    return ((uint32_t)alpha << 24) | (rgb & 0x00FFFFFFU);
}

static void icon_pixel(IconSurface* s, int x, int y, uint32_t color) {
    if (x < 0 || y < 0 || x >= ICON_SIDE || y >= ICON_SIDE) return;
    s->pixel[y * ICON_SIDE + x] = color;
}

static void icon_circle(IconSurface* s, int cx, int cy, int radius, uint32_t color) {
    int rr = radius * radius;
    for (int y = max_i(0, cy - radius); y <= min_i(ICON_SIDE - 1, cy + radius); ++y) {
        for (int x = max_i(0, cx - radius); x <= min_i(ICON_SIDE - 1, cx + radius); ++x) {
            int dx = x - cx, dy = y - cy;
            if (dx * dx + dy * dy <= rr) icon_pixel(s, x, y, color);
        }
    }
}

static void icon_ring(IconSurface* s, int cx, int cy, int radius, int thickness, uint32_t color) {
    int outer = radius * radius;
    int inner_radius = radius - thickness;
    int inner = inner_radius > 0 ? inner_radius * inner_radius : 0;
    for (int y = max_i(0, cy - radius); y <= min_i(ICON_SIDE - 1, cy + radius); ++y) {
        for (int x = max_i(0, cx - radius); x <= min_i(ICON_SIDE - 1, cx + radius); ++x) {
            int dx = x - cx, dy = y - cy;
            int d = dx * dx + dy * dy;
            if (d <= outer && d >= inner) icon_pixel(s, x, y, color);
        }
    }
}

static void icon_line(IconSurface* s, int x0, int y0, int x1, int y1,
                      uint32_t color, int thickness = 2) {
    int dx = x1 >= x0 ? x1 - x0 : x0 - x1;
    int sx = x0 < x1 ? 1 : -1;
    int dy = y1 >= y0 ? y0 - y1 : y1 - y0;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    while (true) {
        icon_circle(s, x0, y0, thickness / 2, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = err * 2;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void icon_round_box(IconSurface* s, int x, int y, int w, int h,
                           int radius, uint32_t color) {
    for (int py = max_i(0, y); py < min_i(ICON_SIDE, y + h); ++py) {
        for (int px = max_i(0, x); px < min_i(ICON_SIDE, x + w); ++px) {
            int cx = px < x + radius ? x + radius :
                     (px >= x + w - radius ? x + w - radius - 1 : px);
            int cy = py < y + radius ? y + radius :
                     (py >= y + h - radius ? y + h - radius - 1 : py);
            int dx = px - cx, dy = py - cy;
            if ((px >= x + radius && px < x + w - radius) ||
                (py >= y + radius && py < y + h - radius) ||
                dx * dx + dy * dy <= radius * radius) {
                icon_pixel(s, px, py, color);
            }
        }
    }
}

static bool load_start_logo(IconSurface* surface) {
    if (!surface || (size_t)(cos_start_logo_32_end - cos_start_logo_32_start) !=
                    ICON_SIDE * ICON_SIDE * 4U) return false;
    for (int i = 0; i < ICON_SIDE * ICON_SIDE; ++i) {
        const uint8_t* px = cos_start_logo_32_start + i * 4;
        surface->pixel[i] = ((uint32_t)px[3] << 24) | ((uint32_t)px[0] << 16) |
                            ((uint32_t)px[1] << 8) | px[2];
    }
    return true;
}

static void build_icon_cache() {
    static const uint32_t tile[ICON_COUNT] = {
        0x38204DU, 0x643A8AU, 0x2F6FADU, 0x386AC2U, 0x63357DU,
        0x8C376FU, 0x42579FU, 0x655481U, 0x29253EU, 0x3D66A5U
    };
    for (int i = 0; i < ICON_COUNT; ++i) {
        IconSurface* s = &g_icons[i];
        for (int p = 0; p < ICON_SIDE * ICON_SIDE; ++p) s->pixel[p] = 0;
        if (i == ICON_START && load_start_logo(s)) continue;
        /* Use a single flat vector family for application icons. */
        icon_circle(s, 16, 16, 15, icon_rgba(tile[i]));
        uint32_t white = icon_rgba(0xFFF7FFU);
        uint32_t dark = icon_rgba(0x1B1830U);
        switch ((IconId)i) {
            case ICON_START:
                /* C_OS orbit mark: a violet ring with cyan and rose satellites. */
                icon_circle(s, 16, 16, 11, icon_rgba(0xD18CFFU));
                icon_circle(s, 16, 16, 7, icon_rgba(tile[i]));
                icon_round_box(s, 18, 9, 14, 15, 5, icon_rgba(tile[i]));
                icon_circle(s, 22, 16, 3, icon_rgba(0x64D5F2U));
                icon_circle(s, 13, 16, 2, white);
                icon_circle(s, 10, 8, 2, icon_rgba(0xFF91D7U));
                break;
            case ICON_SHOWCASE:
                icon_circle(s, 16, 16, 10, icon_rgba(0x75D7F0U));
                icon_circle(s, 16, 16, 7, icon_rgba(tile[i]));
                icon_ring(s, 16, 16, 5, 1, white);
                icon_line(s, 16, 8, 16, 24, white, 2);
                icon_circle(s, 23, 10, 2, icon_rgba(0xFF91D7U));
                break;
            case ICON_BROWSER:
                icon_circle(s, 16, 16, 11, icon_rgba(0xEAF9FFU));
                icon_ring(s, 16, 16, 9, 2, icon_rgba(0x3954AEU));
                icon_line(s, 7, 16, 25, 16, icon_rgba(0x3954AEU), 2);
                icon_line(s, 11, 8, 21, 24, icon_rgba(0xE46BC1U), 3);
                break;
            case ICON_FILES:
                icon_round_box(s, 6, 11, 21, 15, 3, icon_rgba(0x9BE9FFU));
                icon_round_box(s, 7, 8, 10, 6, 2, icon_rgba(0xD4F7FFU));
                icon_line(s, 9, 17, 24, 17, icon_rgba(0x29528AU), 1);
                break;
            case ICON_MUSIC:
                icon_line(s, 13, 7, 23, 5, white, 2);
                icon_line(s, 23, 5, 23, 21, white, 2);
                icon_line(s, 13, 9, 13, 24, white, 2);
                icon_circle(s, 10, 24, 4, white);
                icon_circle(s, 20, 21, 4, white);
                icon_circle(s, 10, 24, 2, icon_rgba(0x6E4AA6U));
                icon_circle(s, 20, 21, 2, icon_rgba(0x6E4AA6U));
                break;
            case ICON_EDITOR:
                icon_round_box(s, 8, 5, 17, 22, 3, white);
                icon_line(s, 11, 11, 21, 11, icon_rgba(0x7650B5U), 1);
                icon_line(s, 11, 16, 21, 16, icon_rgba(0x7650B5U), 1);
                icon_line(s, 11, 21, 19, 21, icon_rgba(0x7650B5U), 1);
                break;
            case ICON_STORE:
                icon_round_box(s, 7, 12, 19, 15, 3, white);
                icon_line(s, 11, 14, 11, 9, icon_rgba(0xA5E8F6U), 2);
                icon_line(s, 22, 14, 22, 9, icon_rgba(0xA5E8F6U), 2);
                icon_line(s, 11, 9, 22, 9, icon_rgba(0xA5E8F6U), 2);
                break;
            case ICON_SETTINGS:
                icon_circle(s, 16, 16, 10, icon_rgba(0xDDD4F3U));
                icon_circle(s, 16, 16, 4, icon_rgba(tile[i]));
                for (int k = 0; k < 8; ++k) {
                    int ax = 16, ay = 16;
                    int bx = 16, by = 4;
                    switch (k) {
                        case 0: bx = 16; by = 3; break;
                        case 1: bx = 25; by = 7; break;
                        case 2: bx = 29; by = 16; break;
                        case 3: bx = 25; by = 25; break;
                        case 4: bx = 16; by = 29; break;
                        case 5: bx = 7; by = 25; break;
                        case 6: bx = 3; by = 16; break;
                        default: bx = 7; by = 7; break;
                    }
                    icon_line(s, ax, ay, bx, by, white, 3);
                }
                icon_circle(s, 16, 16, 4, icon_rgba(tile[i]));
                break;
            case ICON_TERMINAL:
                icon_round_box(s, 5, 7, 22, 18, 3, dark);
                icon_line(s, 9, 12, 13, 16, white, 2);
                icon_line(s, 13, 16, 9, 20, white, 2);
                icon_line(s, 16, 20, 22, 20, icon_rgba(0x75D7F0U), 2);
                break;
            case ICON_MONITOR:
                icon_round_box(s, 5, 6, 22, 16, 3, icon_rgba(0xEFF8FFU));
                icon_line(s, 9, 18, 13, 14, icon_rgba(0x3477C7U), 2);
                icon_line(s, 13, 14, 17, 17, icon_rgba(0x3477C7U), 2);
                icon_line(s, 17, 17, 23, 10, icon_rgba(0x3477C7U), 2);
                icon_line(s, 16, 22, 16, 27, white, 2);
                icon_line(s, 10, 27, 22, 27, white, 2);
                break;
            default: break;
        }
    }
    g_icons_ready = true;
}

static uint32_t utf8_next(const char*& p) {
    const uint8_t* s = (const uint8_t*)p;
    if (*s < 0x80U) { ++p; return *s; }
    if ((*s & 0xE0U) == 0xC0U && s[1]) {
        uint32_t cp = ((uint32_t)(s[0] & 0x1FU) << 6) | (s[1] & 0x3FU);
        p += 2;
        return cp >= 0x80U ? cp : (uint32_t)'?';
    }
    if ((*s & 0xF0U) == 0xE0U && s[1] && s[2]) {
        uint32_t cp = ((uint32_t)(s[0] & 0x0FU) << 12) |
                      ((uint32_t)(s[1] & 0x3FU) << 6) | (s[2] & 0x3FU);
        p += 3;
        return cp >= 0x800U && !(cp >= 0xD800U && cp <= 0xDFFFU) ? cp : (uint32_t)'?';
    }
    if ((*s & 0xF8U) == 0xF0U && s[1] && s[2] && s[3]) {
        uint32_t cp = ((uint32_t)(s[0] & 0x07U) << 18) |
                      ((uint32_t)(s[1] & 0x3FU) << 12) |
                      ((uint32_t)(s[2] & 0x3FU) << 6) | (s[3] & 0x3FU);
        p += 4;
        return cp <= 0x10FFFFU && cp >= 0x10000U ? cp : (uint32_t)'?';
    }
    ++p;
    return (uint32_t)'?';
}

static bool font_init(FontFaceData* f, const uint8_t* data, size_t bytes) {
    if (!f || !data || bytes < 64) return false;
    memset(f, 0, sizeof(*f));
    f->bytes = data;
    f->byte_count = bytes;
    int offset = stbtt_GetFontOffsetForIndex(data, 0);
    if (offset < 0 || !stbtt_InitFont(&f->info, data, offset)) return false;
    stbtt_GetFontVMetrics(&f->info, &f->ascent, &f->descent, &f->line_gap);
    f->ready = true;
    return true;
}

static GlyphEntry* glyph_get(FontFace face, int pixel_size, uint32_t codepoint) {
    if (face > FONT_MONO) face = FONT_REGULAR;
    if (pixel_size < 6) pixel_size = 6;
    if (pixel_size > 64) pixel_size = 64;
    FontFaceData* f = &g_fonts[(int)face];
    if (!f->ready) return nullptr;
    if (stbtt_FindGlyphIndex(&f->info, (int)codepoint) == 0 && codepoint != 0x20U) {
        codepoint = '?';
    }

    for (int i = 0; i < GLYPH_CACHE_MAX; ++i) {
        GlyphEntry* e = &g_glyphs[i];
        if (e->valid && e->face == (uint8_t)face && e->pixel_size == (uint16_t)pixel_size &&
            e->codepoint == codepoint) {
            e->stamp = ++g_glyph_stamp;
            return e;
        }
    }

    int slot = -1;
    uint32_t oldest = 0xFFFFFFFFU;
    for (int i = 0; i < GLYPH_CACHE_MAX; ++i) {
        if (!g_glyphs[i].valid) { slot = i; break; }
        if (g_glyphs[i].stamp < oldest) { oldest = g_glyphs[i].stamp; slot = i; }
    }
    if (slot < 0) return nullptr;

    GlyphEntry* e = &g_glyphs[slot];
    if (e->bitmap) kfree(e->bitmap);
    memset(e, 0, sizeof(*e));
    e->face = (uint8_t)face;
    e->pixel_size = (uint16_t)pixel_size;
    e->codepoint = codepoint;
    e->stamp = ++g_glyph_stamp;
    e->valid = 1;

    float scale = stbtt_ScaleForPixelHeight(&f->info, (float)pixel_size);
    int advance = 0, bearing = 0;
    stbtt_GetCodepointHMetrics(&f->info, (int)codepoint, &advance, &bearing);
    (void)bearing;
    e->advance = (int16_t)(scale * advance + 0.5f);
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    stbtt_GetCodepointBitmapBox(&f->info, (int)codepoint, scale, scale, &x0, &y0, &x1, &y1);
    int w = x1 - x0;
    int h = y1 - y0;
    if (w > 0 && h > 0 && w <= 128 && h <= 96) {
        int out_w = 0, out_h = 0, xoff = 0, yoff = 0;
        unsigned char* bitmap = stbtt_GetCodepointBitmap(&f->info, scale, scale,
                                                          (int)codepoint, &out_w, &out_h,
                                                          &xoff, &yoff);
        if (bitmap) {
            e->bitmap = bitmap;
            e->width = (int16_t)out_w;
            e->height = (int16_t)out_h;
            e->x_offset = (int16_t)xoff;
            e->y_offset = (int16_t)yoff;
        }
    }
    return e;
}

static float kerning(FontFace face, int pixel_size, uint32_t left, uint32_t right) {
    if (face > FONT_MONO || !left || !right) return 0.0f;
    FontFaceData* f = &g_fonts[(int)face];
    if (!f->ready) return 0.0f;
    float scale = stbtt_ScaleForPixelHeight(&f->info, (float)pixel_size);
    return scale * (float)stbtt_GetCodepointKernAdvance(&f->info, (int)left, (int)right);
}

static void draw_wallpaper_icon_pixel(int x, int y, uint32_t rgba) {
    uint8_t alpha = (uint8_t)(rgba >> 24);
    put_pixel(x, y, rgba & 0x00FFFFFFU, alpha);
}

static uint32_t icon_lerp_q16(uint32_t a, uint32_t b, uint32_t t) {
    const uint32_t inverse = 65536U - t;
    return (a * inverse + b * t + 32768U) >> 16;
}

static uint32_t icon_premultiply(uint32_t channel, uint32_t alpha) {
    return (channel * alpha + 127U) / 255U;
}

static uint32_t sample_icon_bilinear(const IconSurface* surface,
                                     uint32_t x_q16, uint32_t y_q16) {
    const int x0 = (int)(x_q16 >> 16);
    const int y0 = (int)(y_q16 >> 16);
    const int x1 = min_i(ICON_SIDE - 1, x0 + 1);
    const int y1 = min_i(ICON_SIDE - 1, y0 + 1);
    const uint32_t fx = x_q16 & 0xFFFFU;
    const uint32_t fy = y_q16 & 0xFFFFU;
    const uint32_t p00 = surface->pixel[y0 * ICON_SIDE + x0];
    const uint32_t p10 = surface->pixel[y0 * ICON_SIDE + x1];
    const uint32_t p01 = surface->pixel[y1 * ICON_SIDE + x0];
    const uint32_t p11 = surface->pixel[y1 * ICON_SIDE + x1];

    const uint32_t a00 = p00 >> 24, a10 = p10 >> 24;
    const uint32_t a01 = p01 >> 24, a11 = p11 >> 24;
    const uint32_t alpha_top = icon_lerp_q16(a00, a10, fx);
    const uint32_t alpha_bottom = icon_lerp_q16(a01, a11, fx);
    const uint32_t alpha = icon_lerp_q16(alpha_top, alpha_bottom, fy);
    if (!alpha) return 0;

    const uint32_t r_top = icon_lerp_q16(
        icon_premultiply((p00 >> 16) & 255U, a00),
        icon_premultiply((p10 >> 16) & 255U, a10), fx);
    const uint32_t r_bottom = icon_lerp_q16(
        icon_premultiply((p01 >> 16) & 255U, a01),
        icon_premultiply((p11 >> 16) & 255U, a11), fx);
    const uint32_t g_top = icon_lerp_q16(
        icon_premultiply((p00 >> 8) & 255U, a00),
        icon_premultiply((p10 >> 8) & 255U, a10), fx);
    const uint32_t g_bottom = icon_lerp_q16(
        icon_premultiply((p01 >> 8) & 255U, a01),
        icon_premultiply((p11 >> 8) & 255U, a11), fx);
    const uint32_t b_top = icon_lerp_q16(
        icon_premultiply(p00 & 255U, a00),
        icon_premultiply(p10 & 255U, a10), fx);
    const uint32_t b_bottom = icon_lerp_q16(
        icon_premultiply(p01 & 255U, a01),
        icon_premultiply(p11 & 255U, a11), fx);

    const uint32_t red_premultiplied = icon_lerp_q16(r_top, r_bottom, fy);
    const uint32_t green_premultiplied = icon_lerp_q16(g_top, g_bottom, fy);
    const uint32_t blue_premultiplied = icon_lerp_q16(b_top, b_bottom, fy);
    const uint32_t red = min_i(255, (int)((red_premultiplied * 255U + alpha / 2U) / alpha));
    const uint32_t green = min_i(255, (int)((green_premultiplied * 255U + alpha / 2U) / alpha));
    const uint32_t blue = min_i(255, (int)((blue_premultiplied * 255U + alpha / 2U) / alpha));
    return (alpha << 24) | (red << 16) | (green << 8) | blue;
}

} // namespace

bool init(void* framebuffer, int width, int height, uint32_t pitch_bytes,
          uint32_t bits_per_pixel, bool bgr_layout) {
    if (g_ready && framebuffer == g_fb && width == g_width && height == g_height &&
        pitch_bytes == g_pitch && bits_per_pixel == g_bpp && bgr_layout == g_bgr) {
        return true;
    }
    if (!framebuffer || width < 320 || height < 200 ||
        (bits_per_pixel != 24U && bits_per_pixel != 32U) ||
        pitch_bytes < (uint32_t)width * (bits_per_pixel / 8U)) {
        return false;
    }
    if (g_ready) {
        for (int i = 0; i < GLYPH_CACHE_MAX; ++i) {
            if (g_glyphs[i].bitmap) kfree(g_glyphs[i].bitmap);
        }
    }
    g_fb = (uint8_t*)framebuffer;
    g_width = width;
    g_height = height;
    g_pitch = pitch_bytes;
    g_bpp = bits_per_pixel;
    g_bgr = bgr_layout;
    g_dirty_count = 0;
    g_clip_enabled = false;
    memset(g_fonts, 0, sizeof(g_fonts));
    memset(g_glyphs, 0, sizeof(g_glyphs));
    g_glyph_stamp = 0;
    g_icons_ready = false;

    size_t regular_size = (size_t)(font_ubuntu_regular_end - font_ubuntu_regular_start);
    size_t medium_size = (size_t)(font_ubuntu_medium_end - font_ubuntu_medium_start);
    size_t mono_size = (size_t)(font_ubuntu_mono_end - font_ubuntu_mono_start);
    bool fonts_ok = font_init(&g_fonts[FONT_REGULAR], font_ubuntu_regular_start, regular_size) &&
                    font_init(&g_fonts[FONT_MEDIUM], font_ubuntu_medium_start, medium_size) &&
                    font_init(&g_fonts[FONT_MONO], font_ubuntu_mono_start, mono_size);
    if (!fonts_ok) return false;

    build_icon_cache();
    raw_clear(0x08172BU);
    g_ready = true;
    invalidate_all();
    return true;
}

int screen_width() { return g_width; }
int screen_height() { return g_height; }

void invalidate_all() {
    if (g_width <= 0 || g_height <= 0) return;
    g_dirty[0] = {0, 0, g_width, g_height};
    g_dirty_count = 1;
}

void invalidate(Rect rect) {
    if (g_width <= 0 || g_height <= 0) return;
    rect = intersect(rect, {0, 0, g_width, g_height});
    if (rect.w <= 0 || rect.h <= 0) return;
    if (g_dirty_count == 1 && g_dirty[0].x == 0 && g_dirty[0].y == 0 &&
        g_dirty[0].w == g_width && g_dirty[0].h == g_height) return;

    for (int i = 0; i < g_dirty_count; ++i) {
        if (touches(g_dirty[i], rect) && compact_merge(g_dirty[i], rect)) {
            g_dirty[i] = unite(g_dirty[i], rect);
            for (int j = 0; j < g_dirty_count; ++j) {
                if (j != i && touches(g_dirty[i], g_dirty[j]) &&
                    compact_merge(g_dirty[i], g_dirty[j])) {
                    g_dirty[i] = unite(g_dirty[i], g_dirty[j]);
                    for (int k = j; k + 1 < g_dirty_count; ++k) g_dirty[k] = g_dirty[k + 1];
                    --g_dirty_count;
                    j = -1;
                }
            }
            return;
        }
    }

    if (g_dirty_count >= DIRTY_MAX) {
        invalidate_all();
        return;
    }
    g_dirty[g_dirty_count++] = rect;
}

void paint_dirty(void (*draw_scene)(void*), void* userdata) {
    if (!draw_scene || g_dirty_count == 0) return;
    Rect pending[DIRTY_MAX];
    int count = g_dirty_count;
    for (int i = 0; i < count; ++i) pending[i] = g_dirty[i];
    g_dirty_count = 0;

    for (int i = 0; i < count; ++i) {
        Rect clip = intersect(pending[i], {0, 0, g_width, g_height});
        if (clip.w <= 0 || clip.h <= 0) continue;
        g_clip = clip;
        g_clip_enabled = true;
        draw_scene(userdata);
    }
    g_clip_enabled = false;
}

void clear(uint32_t rgb) {
    if (!g_fb) return;
    if (g_clip_enabled) {
        fill_rect({0, 0, g_width, g_height}, rgb);
        return;
    }
    raw_clear(rgb);
}

void fill_rect(Rect rect, uint32_t rgb, uint8_t opacity) {
    if (!g_fb || rect.w <= 0 || rect.h <= 0 || opacity == 0) return;
    Rect screen = {0, 0, g_width, g_height};
    rect = intersect(rect, screen);
    if (g_clip_enabled) rect = intersect(rect, g_clip);
    if (rect.w <= 0 || rect.h <= 0) return;

    if (opacity == 255 && g_bpp == 32U && g_bgr) {
        for (int y = rect.y; y < rect.y + rect.h; ++y) {
            uint32_t* row = (uint32_t*)(g_fb + (uint32_t)y * g_pitch) + rect.x;
            for (int x = 0; x < rect.w; ++x) row[x] = rgb & 0x00FFFFFFU;
        }
        return;
    }
    for (int y = rect.y; y < rect.y + rect.h; ++y)
        for (int x = rect.x; x < rect.x + rect.w; ++x)
            put_pixel(x, y, rgb, opacity);
}

void fill_round_rect(Rect rect, int radius, uint32_t rgb, uint8_t opacity) {
    if (!g_fb || rect.w <= 0 || rect.h <= 0 || opacity == 0) return;
    int max_radius = min_i(rect.w, rect.h) / 2;
    if (radius < 0) radius = 0;
    if (radius > max_radius) radius = max_radius;
    Rect area = intersect(rect, {0, 0, g_width, g_height});
    if (g_clip_enabled) area = intersect(area, g_clip);
    if (area.w <= 0 || area.h <= 0) return;
    if (radius == 0) { fill_rect(area, rgb, opacity); return; }
    int rr = radius * radius;

    for (int y = area.y; y < area.y + area.h; ++y) {
        int cy = y < rect.y + radius ? rect.y + radius :
                 (y >= rect.y + rect.h - radius ? rect.y + rect.h - radius - 1 : y);
        for (int x = area.x; x < area.x + area.w; ++x) {
            int cx = x < rect.x + radius ? rect.x + radius :
                     (x >= rect.x + rect.w - radius ? rect.x + rect.w - radius - 1 : x);
            int dx = x - cx, dy = y - cy;
            if ((x >= rect.x + radius && x < rect.x + rect.w - radius) ||
                (y >= rect.y + radius && y < rect.y + rect.h - radius) ||
                dx * dx + dy * dy <= rr) {
                put_pixel(x, y, rgb, opacity);
            }
        }
    }
}

void stroke_round_rect(Rect rect, int radius, uint32_t rgb, int thickness, uint8_t opacity) {
    if (!g_fb || rect.w <= 0 || rect.h <= 0 || thickness <= 0 || opacity == 0) return;
    int max_radius = min_i(rect.w, rect.h) / 2;
    if (radius < 0) radius = 0;
    if (radius > max_radius) radius = max_radius;
    if (thickness * 2 >= min_i(rect.w, rect.h)) {
        fill_round_rect(rect, radius, rgb, opacity);
        return;
    }

    Rect area = intersect(rect, {0, 0, g_width, g_height});
    if (g_clip_enabled) area = intersect(area, g_clip);
    Rect inner = {rect.x + thickness, rect.y + thickness,
                  rect.w - thickness * 2, rect.h - thickness * 2};
    int inner_radius = max_i(0, radius - thickness);
    int ro = radius * radius;
    int ri = inner_radius * inner_radius;
    for (int y = area.y; y < area.y + area.h; ++y) {
        int oc_y = y < rect.y + radius ? rect.y + radius :
                   (y >= rect.y + rect.h - radius ? rect.y + rect.h - radius - 1 : y);
        int ic_y = y < inner.y + inner_radius ? inner.y + inner_radius :
                   (y >= inner.y + inner.h - inner_radius ? inner.y + inner.h - inner_radius - 1 : y);
        for (int x = area.x; x < area.x + area.w; ++x) {
            bool outer_ok = true;
            if (radius && (x < rect.x + radius || x >= rect.x + rect.w - radius) &&
                (y < rect.y + radius || y >= rect.y + rect.h - radius)) {
                int oc_x = x < rect.x + radius ? rect.x + radius : rect.x + rect.w - radius - 1;
                int dx = x - oc_x, dy = y - oc_y;
                outer_ok = dx * dx + dy * dy <= ro;
            }
            if (!outer_ok) continue;
            bool inner_ok = x >= inner.x && y >= inner.y &&
                            x < inner.x + inner.w && y < inner.y + inner.h;
            if (inner_ok && inner_radius &&
                (x < inner.x + inner_radius || x >= inner.x + inner.w - inner_radius) &&
                (y < inner.y + inner_radius || y >= inner.y + inner.h - inner_radius)) {
                int ic_x = x < inner.x + inner_radius ? inner.x + inner_radius : inner.x + inner.w - inner_radius - 1;
                int dx = x - ic_x, dy = y - ic_y;
                inner_ok = dx * dx + dy * dy <= ri;
            }
            if (!inner_ok) put_pixel(x, y, rgb, opacity);
        }
    }
}

void draw_line(int x0, int y0, int x1, int y1, uint32_t rgb, int thickness, uint8_t opacity) {
    if (thickness < 1) thickness = 1;
    int dx = x1 >= x0 ? x1 - x0 : x0 - x1;
    int sx = x0 < x1 ? 1 : -1;
    int dy = y1 >= y0 ? y0 - y1 : y1 - y0;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    int radius = (thickness - 1) / 2;
    while (true) {
        fill_rect({x0 - radius, y0 - radius, thickness, thickness}, rgb, opacity);
        if (x0 == x1 && y0 == y1) break;
        int e2 = err * 2;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void draw_circle(int cx, int cy, int radius, uint32_t rgb, uint8_t opacity) {
    if (radius < 0) return;
    Rect area = {cx - radius, cy - radius, radius * 2 + 1, radius * 2 + 1};
    area = intersect(area, {0, 0, g_width, g_height});
    if (g_clip_enabled) area = intersect(area, g_clip);
    int rr = radius * radius;
    for (int y = area.y; y < area.y + area.h; ++y) {
        int dy = y - cy;
        for (int x = area.x; x < area.x + area.w; ++x) {
            int dx = x - cx;
            if (dx * dx + dy * dy <= rr) put_pixel(x, y, rgb, opacity);
        }
    }
}

void draw_rgb565(const uint16_t* pixels, int source_width, int source_height,
                 int x, int y, int width, int height, bool dither) {
    if (!g_fb || !pixels || source_width <= 0 || source_height <= 0 ||
        width <= 0 || height <= 0) return;
    Rect area = intersect({x, y, width, height}, {0, 0, g_width, g_height});
    if (g_clip_enabled) area = intersect(area, g_clip);
    if (area.w <= 0 || area.h <= 0) return;

    for (int py = area.y; py < area.y + area.h; ++py) {
        uint32_t sy = (uint32_t)(((uint64_t)(py - y) * (uint32_t)source_height) /
                                 (uint32_t)height);
        const uint16_t* source_row = pixels + (size_t)sy * (size_t)source_width;
        for (int px = area.x; px < area.x + area.w; ++px) {
            uint32_t sx = (uint32_t)(((uint64_t)(px - x) * (uint32_t)source_width) /
                                     (uint32_t)width);
            const uint16_t pixel = source_row[sx];
            int red = (int)(((uint32_t)((pixel >> 11) & 0x1FU) * 255U + 15U) / 31U);
            int green = (int)(((uint32_t)((pixel >> 5) & 0x3FU) * 255U + 31U) / 63U);
            int blue = (int)(((uint32_t)(pixel & 0x1FU) * 255U + 15U) / 31U);
            if (dither) {
                red += ordered_dither_offset(bayer_threshold(px, py), 8);
                green += ordered_dither_offset(bayer_threshold(px, py, 5, 3), 4);
                blue += ordered_dither_offset(bayer_threshold(px, py, 2, 5), 8);
            }
            const uint32_t color = ((uint32_t)clamp_u8(red) << 16) |
                                   ((uint32_t)clamp_u8(green) << 8) |
                                   (uint32_t)clamp_u8(blue);
            put_pixel(px, py, color, 255);
        }
    }
}

void fill_vertical_gradient(Rect rect, uint32_t top_rgb, uint32_t middle_rgb,
                            uint32_t bottom_rgb, int middle_y, bool dither) {
    if (!g_fb || rect.w <= 0 || rect.h <= 0) return;
    Rect area = intersect(rect, {0, 0, g_width, g_height});
    if (g_clip_enabled) area = intersect(area, g_clip);
    if (area.w <= 0 || area.h <= 0) return;

    if (middle_y < 0) middle_y = 0;
    if (middle_y >= rect.h) middle_y = rect.h - 1;
    const uint32_t top_span = middle_y > 0 ? (uint32_t)middle_y : 1U;
    const uint32_t bottom_span = rect.h - 1 > middle_y
        ? (uint32_t)(rect.h - 1 - middle_y) : 1U;

    for (int py = area.y; py < area.y + area.h; ++py) {
        const int local_y = py - rect.y;
        uint32_t from, to, position, span;
        if (local_y < middle_y) {
            from = top_rgb;
            to = middle_rgb;
            position = (uint32_t)local_y;
            span = top_span;
        } else {
            from = middle_rgb;
            to = bottom_rgb;
            position = (uint32_t)(local_y - middle_y);
            span = bottom_span;
        }
        const RampChannel red = make_ramp_channel((from >> 16) & 255U,
                                                   (to >> 16) & 255U,
                                                   position, span);
        const RampChannel green = make_ramp_channel((from >> 8) & 255U,
                                                     (to >> 8) & 255U,
                                                     position, span);
        const RampChannel blue = make_ramp_channel(from & 255U, to & 255U,
                                                    position, span);
        for (int px = area.x; px < area.x + area.w; ++px) {
            const uint32_t color =
                (apply_ramp_channel(red, bayer_threshold(px, py), dither) << 16) |
                (apply_ramp_channel(green, bayer_threshold(px, py, 5, 3), dither) << 8) |
                apply_ramp_channel(blue, bayer_threshold(px, py, 2, 5), dither);
            put_pixel(px, py, color, 255);
        }
    }
}

int font_line_height(int pixel_size, FontFace face) {
    if (face > FONT_MONO) face = FONT_REGULAR;
    if (pixel_size < 6) pixel_size = 6;
    FontFaceData* f = &g_fonts[(int)face];
    if (!f->ready) return pixel_size + 2;
    float scale = stbtt_ScaleForPixelHeight(&f->info, (float)pixel_size);
    return (int)(scale * (float)(f->ascent - f->descent + f->line_gap) + 0.5f);
}

int text_width(const char* utf8, int pixel_size, FontFace face) {
    if (!utf8 || face > FONT_MONO) return 0;
    const char* p = utf8;
    uint32_t previous = 0;
    float pen = 0.0f;
    float max_width = 0.0f;
    while (*p) {
        uint32_t cp = utf8_next(p);
        if (cp == '\n') { if (pen > max_width) max_width = pen; pen = 0.0f; previous = 0; continue; }
        GlyphEntry* glyph = glyph_get(face, pixel_size, cp);
        if (!glyph) continue;
        if (previous) pen += kerning(face, pixel_size, previous, cp);
        pen += glyph->advance;
        previous = cp;
    }
    if (pen > max_width) max_width = pen;
    return (int)(max_width + 0.5f);
}

void draw_text(int x, int y, const char* utf8, int pixel_size, uint32_t rgb, FontFace face) {
    if (!g_fb || !utf8 || face > FONT_MONO) return;
    if (pixel_size < 6) pixel_size = 6;
    if (pixel_size > 64) pixel_size = 64;
    FontFaceData* f = &g_fonts[(int)face];
    if (!f->ready) return;
    float scale = stbtt_ScaleForPixelHeight(&f->info, (float)pixel_size);
    int baseline = y + (int)(scale * f->ascent + 0.5f);
    int line_height = font_line_height(pixel_size, face);
    float pen = (float)x;
    uint32_t previous = 0;
    const char* p = utf8;
    while (*p) {
        uint32_t cp = utf8_next(p);
        if (cp == '\n') {
            baseline += line_height;
            pen = (float)x;
            previous = 0;
            continue;
        }
        GlyphEntry* glyph = glyph_get(face, pixel_size, cp);
        if (!glyph) continue;
        if (previous) pen += kerning(face, pixel_size, previous, cp);
        int gx = (int)(pen + 0.5f) + glyph->x_offset;
        int gy = baseline + glyph->y_offset;
        if (glyph->bitmap && glyph->width > 0 && glyph->height > 0) {
            for (int row = 0; row < glyph->height; ++row) {
                for (int col = 0; col < glyph->width; ++col) {
                    uint8_t alpha = glyph->bitmap[row * glyph->width + col];
                    if (alpha) put_text_pixel(gx + col, gy + row, rgb, alpha);
                }
            }
        }
        pen += glyph->advance;
        previous = cp;
    }
}

void draw_text_rotated_cw(int x, int y, const char* utf8, int pixel_size,
                          uint32_t rgb, FontFace face) {
    if (!g_fb || !utf8 || face > FONT_MONO) return;
    if (pixel_size < 6) pixel_size = 6;
    if (pixel_size > 64) pixel_size = 64;
    FontFaceData* f = &g_fonts[(int)face];
    if (!f->ready) return;
    float scale = stbtt_ScaleForPixelHeight(&f->info, (float)pixel_size);
    int baseline_offset = (int)(scale * f->ascent + 0.5f);
    int line_height = font_line_height(pixel_size, face);
    float pen = 0.0f;
    uint32_t previous = 0;
    const char* p = utf8;
    while (*p) {
        uint32_t cp = utf8_next(p);
        if (cp == '\n') {
            pen = 0.0f;
            previous = 0;
            continue;
        }
        GlyphEntry* glyph = glyph_get(face, pixel_size, cp);
        if (!glyph) continue;
        if (previous) pen += kerning(face, pixel_size, previous, cp);
        int glyph_x = (int)(pen + 0.5f) + glyph->x_offset;
        int glyph_y = baseline_offset + glyph->y_offset;
        if (glyph->bitmap && glyph->width > 0 && glyph->height > 0) {
            for (int row = 0; row < glyph->height; ++row) {
                for (int col = 0; col < glyph->width; ++col) {
                    uint8_t alpha = glyph->bitmap[row * glyph->width + col];
                    if (!alpha) continue;
                    int rotated_x = x + line_height - 1 - (glyph_y + row);
                    int rotated_y = y + glyph_x + col;
                    put_text_pixel(rotated_x, rotated_y, rgb, alpha);
                }
            }
        }
        pen += glyph->advance;
        previous = cp;
    }
}

void draw_icon(IconId icon, int x, int y, int size) {
    if (!g_icons_ready || icon >= ICON_COUNT || size <= 0) return;
    const IconSurface* surface = &g_icons[(int)icon];
    const uint32_t source_max_q16 = (ICON_SIDE - 1U) << 16;
    const uint32_t source_center_q16 = source_max_q16 / 2U;
    const uint32_t step_q16 = size > 1
        ? source_max_q16 / (uint32_t)(size - 1) : 0U;
    for (int dy = 0; dy < size; ++dy) {
        const uint32_t sy_q16 = size == 1 ? source_center_q16 :
            (dy == size - 1 ? source_max_q16 : (uint32_t)dy * step_q16);
        uint32_t sx_q16 = size == 1 ? source_center_q16 : 0U;
        for (int dx = 0; dx < size; ++dx) {
            if (size > 1 && dx == size - 1) sx_q16 = source_max_q16;
            const uint32_t pixel = sample_icon_bilinear(surface, sx_q16, sy_q16);
            if (pixel >> 24) draw_wallpaper_icon_pixel(x + dx, y + dy, pixel);
            sx_q16 += step_q16;
        }
    }
}

static bool hand_pixel(const uint16_t* rows, int row_count, int x, int y) {
    return rows && x >= 0 && x < 16 && y >= 0 && y < row_count &&
           (rows[y] & (1U << x)) != 0;
}

static void draw_arrow_pointer(int x, int y, uint32_t color) {
    const int points[13][2] = {
        {0,0},{0,17},{4,13},{8,21},{11,20},{7,12},{14,12},{0,0},
        {1,2},{1,14},{4,10},{7,18},{9,17}
    };
    for (int i = 0; i < 7; ++i) draw_line(x + points[i][0], y + points[i][1],
                                          x + points[i + 1][0], y + points[i + 1][1],
                                          0x0B1522U, 3, 255);
    for (int i = 8; i < 12; ++i) draw_line(x + points[i][0], y + points[i][1],
                                           x + points[i + 1][0], y + points[i + 1][1],
                                           color, 2, 255);
    draw_line(x + 0, y + 0, x + 0, y + 17, color, 1, 255);
    draw_line(x + 0, y + 17, x + 4, y + 13, color, 1, 255);
}

static void draw_hand_pointer(int x, int y, uint32_t color) {
    static const uint16_t hand_rows[22] = {
        0x01C0, 0x01C0, 0x01C0, 0x01C0, 0x01C0, 0x01C0,
        0x01C0, 0x01C0, 0x01C0, 0x01C0, 0x03E0, 0x07F0,
        0x0FFE, 0x0FFF, 0x1FFF, 0x1FFF, 0x1FFE, 0x0FFC,
        0x07F8, 0x03F0, 0x01E0, 0x00C0
    };
    for (int row = 0; row < 22; ++row) {
        for (int col = 0; col < 16; ++col) {
            if (!hand_pixel(hand_rows, 22, col, row)) continue;
            bool edge = !hand_pixel(hand_rows, 22, col - 1, row) ||
                        !hand_pixel(hand_rows, 22, col + 1, row) ||
                        !hand_pixel(hand_rows, 22, col, row - 1) ||
                        !hand_pixel(hand_rows, 22, col, row + 1);
            fill_rect({x + col, y + row, 1, 1}, edge ? 0x11101AU : color);
        }
    }
}

static void draw_wait_pointer(int x, int y, uint32_t color) {
    static const int dx[8] = {0, 6, 9, 6, 0, -6, -9, -6};
    static const int dy[8] = {-9, -6, 0, 6, 9, 6, 0, -6};
    const int phase = (int)((pit_get_ticks() / 80U) & 7U);
    for (int i = 0; i < 8; ++i) {
        int age = (i - phase + 8) & 7;
        uint8_t opacity = (uint8_t)(64 + age * 27);
        int cx = x + 10 + dx[i];
        int cy = y + 10 + dy[i];
        draw_circle(cx, cy, 3, 0x14111CU, opacity);
        draw_circle(cx, cy, 2, color, opacity);
    }
}

void draw_pointer(int x, int y, PointerShape shape, uint32_t color) {
    if (x < 0 || y < 0) return;
    switch (shape) {
        case POINTER_HAND: draw_hand_pointer(x, y, color); break;
        case POINTER_WAIT: draw_wait_pointer(x, y, color); break;
        case POINTER_ARROW:
        default: draw_arrow_pointer(x, y, color); break;
    }
}

} // namespace cos_gfx
