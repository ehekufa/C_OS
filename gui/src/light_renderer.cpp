#include "cos_gfx.hpp"
#include "cos_raylib_ui.hpp"
#include "vbe.h"
#include "pmm.h"
#include "string.h"
#include "math.h"
#include "pit.h"

extern "C" {
extern const uint8_t cos_start_logo_32_start[];
extern const uint8_t cos_start_logo_32_end[];
extern const uint8_t cos_app_icons_rgba_start[];
extern const uint8_t cos_app_icons_rgba_end[];
extern const uint8_t cos_ui_sprites_rgba_start[];
extern const uint8_t cos_ui_sprites_rgba_end[];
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

namespace cos_fb {
using namespace cos_gfx;
namespace {

static constexpr int DIRTY_MAX = 24;
static constexpr int CLIP_STACK_MAX = 8;
static constexpr int GLYPH_CACHE_MAX = 256;
static constexpr int GLYPH_HASH_BUCKETS = 512;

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
    uint16_t hash_next;
    unsigned char* bitmap;
};

static uint8_t* g_fb;
static int g_width;
static int g_height;
static uint32_t g_pitch;
static uint32_t g_bpp;
static bool g_bgr;
struct ClipFrame {
    Rect rect;
    bool enabled;
};

static Rect g_dirty[DIRTY_MAX];
static int g_dirty_count;
static Rect g_clip;
static bool g_clip_enabled;
static ClipFrame g_clip_stack[CLIP_STACK_MAX];
static int g_clip_depth;
static FontFaceData g_fonts[3];
static GlyphEntry g_glyphs[GLYPH_CACHE_MAX];
static uint16_t g_glyph_buckets[GLYPH_HASH_BUCKETS];
static uint32_t g_glyph_stamp;
static bool g_ready;

static int max_i(int a, int b) { return a > b ? a : b; }
static int min_i(int a, int b) { return a < b ? a : b; }

static Rect intersect(Rect a, Rect b) {
    int x1 = max_i(a.x, b.x);
    int y1 = max_i(a.y, b.y);
    int x2 = min_i(a.x + a.w, b.x + b.w);
    int y2 = min_i(a.y + a.h, b.y + b.h);
    Rect out = {x1, y1, x2 - x1, y2 - y1};
    return out;
}

static bool intersects_visible(Rect rect) {
    if (!g_fb || rect.w <= 0 || rect.h <= 0) return false;
    rect = intersect(rect, {0, 0, g_width, g_height});
    if (g_clip_enabled) rect = intersect(rect, g_clip);
    return rect.w > 0 && rect.h > 0;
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

static constexpr uint32_t LINEAR_TO_SRGB_Q14_SIZE = 16384U;
static uint8_t LINEAR_Q16_TO_SRGB_Q14[LINEAR_TO_SRGB_Q14_SIZE];
static bool g_linear_to_srgb_ready;

static void init_linear_to_srgb_lut() {
    uint32_t upper_index = 0;
    for (uint32_t index = 0; index < LINEAR_TO_SRGB_Q14_SIZE; ++index) {
        const uint32_t linear = index << 2;
        while (upper_index < 255U && SRGB_TO_LINEAR_Q16[upper_index] < linear)
            ++upper_index;
        if (upper_index == 0) {
            LINEAR_Q16_TO_SRGB_Q14[index] = 0;
            continue;
        }
        const uint32_t upper = SRGB_TO_LINEAR_Q16[upper_index];
        const uint32_t lower = SRGB_TO_LINEAR_Q16[upper_index - 1U];
        LINEAR_Q16_TO_SRGB_Q14[index] = (uint8_t)(
            linear - lower <= upper - linear ? upper_index - 1U : upper_index);
    }
    g_linear_to_srgb_ready = true;
}

static uint8_t linear_q16_to_srgb(uint32_t linear) {
    uint32_t index = (linear + 2U) >> 2;
    if (index >= LINEAR_TO_SRGB_Q14_SIZE)
        index = LINEAR_TO_SRGB_Q14_SIZE - 1U;
    return LINEAR_Q16_TO_SRGB_Q14[index];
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

static int glyph_hash_bucket(FontFace face, int pixel_size, uint32_t codepoint) {
    uint32_t hash = codepoint ^ ((uint32_t)face + 1U) * 0x9E3779B9U ^
                    (uint32_t)pixel_size * 0x85EBCA6BU;
    hash ^= hash >> 16;
    hash *= 0x7FEB352DU;
    hash ^= hash >> 15;
    hash *= 0x846CA68BU;
    hash ^= hash >> 16;
    return (int)(hash & (GLYPH_HASH_BUCKETS - 1));
}

static GlyphEntry* glyph_lookup(FontFace face, int pixel_size, uint32_t codepoint) {
    const int bucket = glyph_hash_bucket(face, pixel_size, codepoint);
    uint16_t link = g_glyph_buckets[bucket];
    while (link) {
        GlyphEntry* entry = &g_glyphs[link - 1U];
        if (entry->valid && entry->face == (uint8_t)face &&
            entry->pixel_size == (uint16_t)pixel_size &&
            entry->codepoint == codepoint)
            return entry;
        link = entry->hash_next;
    }
    return nullptr;
}

static void glyph_hash_remove(int slot, const GlyphEntry* entry) {
    const int bucket = glyph_hash_bucket((FontFace)entry->face,
                                         (int)entry->pixel_size,
                                         entry->codepoint);
    uint16_t* link = &g_glyph_buckets[bucket];
    while (*link) {
        const int linked_slot = (int)*link - 1;
        if (linked_slot == slot) {
            *link = g_glyphs[linked_slot].hash_next;
            return;
        }
        link = &g_glyphs[linked_slot].hash_next;
    }
}

static void glyph_hash_insert(int slot, GlyphEntry* entry) {
    const int bucket = glyph_hash_bucket((FontFace)entry->face,
                                         (int)entry->pixel_size,
                                         entry->codepoint);
    entry->hash_next = g_glyph_buckets[bucket];
    g_glyph_buckets[bucket] = (uint16_t)(slot + 1);
}

static GlyphEntry* glyph_get(FontFace face, int pixel_size, uint32_t codepoint) {
    if (face > FONT_MONO) face = FONT_REGULAR;
    if (pixel_size < 6) pixel_size = 6;
    if (pixel_size > 64) pixel_size = 64;
    FontFaceData* f = &g_fonts[(int)face];
    if (!f->ready) return nullptr;

    GlyphEntry* cached = glyph_lookup(face, pixel_size, codepoint);
    if (cached) {
        cached->stamp = ++g_glyph_stamp;
        return cached;
    }
    if (stbtt_FindGlyphIndex(&f->info, (int)codepoint) == 0 && codepoint != 0x20U) {
        codepoint = '?';
        cached = glyph_lookup(face, pixel_size, codepoint);
        if (cached) {
            cached->stamp = ++g_glyph_stamp;
            return cached;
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
    if (e->valid) glyph_hash_remove(slot, e);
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
    glyph_hash_insert(slot, e);
    return e;
}

static float kerning(FontFace face, int pixel_size, uint32_t left, uint32_t right) {
    if (face > FONT_MONO || !left || !right) return 0.0f;
    FontFaceData* f = &g_fonts[(int)face];
    if (!f->ready) return 0.0f;
    float scale = stbtt_ScaleForPixelHeight(&f->info, (float)pixel_size);
    return scale * (float)stbtt_GetCodepointKernAdvance(&f->info, (int)left, (int)right);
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
    g_clip_depth = 0;
    memset(g_fonts, 0, sizeof(g_fonts));
    memset(g_glyphs, 0, sizeof(g_glyphs));
    memset(g_glyph_buckets, 0, sizeof(g_glyph_buckets));
    g_glyph_stamp = 0;

    size_t regular_size = (size_t)(font_ubuntu_regular_end - font_ubuntu_regular_start);
    size_t medium_size = (size_t)(font_ubuntu_medium_end - font_ubuntu_medium_start);
    size_t mono_size = (size_t)(font_ubuntu_mono_end - font_ubuntu_mono_start);
    bool fonts_ok = font_init(&g_fonts[FONT_REGULAR], font_ubuntu_regular_start, regular_size) &&
                    font_init(&g_fonts[FONT_MEDIUM], font_ubuntu_medium_start, medium_size) &&
                    font_init(&g_fonts[FONT_MONO], font_ubuntu_mono_start, mono_size);
    if (!fonts_ok) return false;
    if (!g_linear_to_srgb_ready) init_linear_to_srgb_lut();

    raw_clear(0x08172BU);
    g_ready = true;
    invalidate_all();
    return true;
}

int screen_width() { return g_width; }
int screen_height() { return g_height; }
bool clip_intersects(Rect rect) { return intersects_visible(rect); }

bool push_clip(Rect rect) {
    if (!g_fb || g_clip_depth >= CLIP_STACK_MAX) return false;
    g_clip_stack[g_clip_depth++] = {g_clip, g_clip_enabled};
    rect = intersect(rect, {0, 0, g_width, g_height});
    if (g_clip_enabled) rect = intersect(rect, g_clip);
    g_clip = rect;
    g_clip_enabled = true;
    return true;
}

void pop_clip() {
    if (g_clip_depth <= 0) return;
    const ClipFrame previous = g_clip_stack[--g_clip_depth];
    g_clip = previous.rect;
    g_clip_enabled = previous.enabled;
}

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
    g_clip_depth = 0;

    for (int i = 0; i < count; ++i) {
        Rect clip = intersect(pending[i], {0, 0, g_width, g_height});
        if (clip.w <= 0 || clip.h <= 0) continue;
        g_clip = clip;
        g_clip_enabled = true;
        draw_scene(userdata);
    }
    g_clip_depth = 0;
    g_clip_enabled = false;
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

namespace {

static constexpr float SHAPE_EDGE_SOFTNESS = 0.75f;
static constexpr int SHAPE_AA_SAMPLES = 4;

static uint8_t circle_coverage(int x, int y, int cx, int cy, float radius) {
    const float center_x = (float)x + 0.5f;
    const float center_y = (float)y + 0.5f;
    const float dx = center_x - (float)cx;
    const float dy = center_y - (float)cy;
    const float center_distance = sqrtf(dx * dx + dy * dy) - radius;
    if (center_distance <= -SHAPE_EDGE_SOFTNESS) return 255U;
    if (center_distance >= SHAPE_EDGE_SOFTNESS) return 0U;

    unsigned int covered = 0U;
    for (int sy = 0; sy < SHAPE_AA_SAMPLES; ++sy) {
        const float py = (float)y + ((float)sy + 0.5f) / SHAPE_AA_SAMPLES;
        for (int sx = 0; sx < SHAPE_AA_SAMPLES; ++sx) {
            const float px = (float)x + ((float)sx + 0.5f) / SHAPE_AA_SAMPLES;
            const float sample_dx = px - (float)cx;
            const float sample_dy = py - (float)cy;
            if (sample_dx * sample_dx + sample_dy * sample_dy <= radius * radius)
                ++covered;
        }
    }
    return (uint8_t)((covered * 255U +
                      (SHAPE_AA_SAMPLES * SHAPE_AA_SAMPLES) / 2U) /
                     (SHAPE_AA_SAMPLES * SHAPE_AA_SAMPLES));
}

static float line_distance(float px, float py, int x0, int y0, int x1, int y1) {
    const float vx = (float)(x1 - x0);
    const float vy = (float)(y1 - y0);
    const float length_sq = vx * vx + vy * vy;
    float t = 0.0f;
    if (length_sq > 0.0f) {
        t = (((px - (float)x0) * vx) + ((py - (float)y0) * vy)) / length_sq;
        if (t < 0.0f) t = 0.0f;
        else if (t > 1.0f) t = 1.0f;
    }
    const float dx = px - ((float)x0 + t * vx);
    const float dy = py - ((float)y0 + t * vy);
    return sqrtf(dx * dx + dy * dy);
}

static uint8_t line_coverage(int x, int y, int x0, int y0, int x1, int y1,
                             float radius) {
    const float center_distance = line_distance((float)x + 0.5f,
                                                 (float)y + 0.5f,
                                                 x0, y0, x1, y1) - radius;
    if (center_distance <= -SHAPE_EDGE_SOFTNESS) return 255U;
    if (center_distance >= SHAPE_EDGE_SOFTNESS) return 0U;

    unsigned int covered = 0U;
    for (int sy = 0; sy < SHAPE_AA_SAMPLES; ++sy) {
        const float py = (float)y + ((float)sy + 0.5f) / SHAPE_AA_SAMPLES;
        for (int sx = 0; sx < SHAPE_AA_SAMPLES; ++sx) {
            const float px = (float)x + ((float)sx + 0.5f) / SHAPE_AA_SAMPLES;
            if (line_distance(px, py, x0, y0, x1, y1) <= radius) ++covered;
        }
    }
    return (uint8_t)((covered * 255U +
                      (SHAPE_AA_SAMPLES * SHAPE_AA_SAMPLES) / 2U) /
                     (SHAPE_AA_SAMPLES * SHAPE_AA_SAMPLES));
}

static uint8_t stroke_coverage(float distance, float half_width) {
    const float absolute_distance = fabsf(distance);
    if (absolute_distance <= half_width - SHAPE_EDGE_SOFTNESS) return 255U;
    if (absolute_distance >= half_width + SHAPE_EDGE_SOFTNESS) return 0U;
    return 0U; /* The caller performs subpixel samples for this boundary band. */
}

static void put_shape_pixel(int x, int y, uint32_t rgb, uint8_t opacity,
                            uint8_t coverage);
static Rect clipped_shape_bounds(Rect bounds);

static void draw_stroke_segment(int x0, int y0, int x1, int y1,
                                int thickness, uint32_t rgb, uint8_t opacity) {
    const float half_width = (float)thickness * 0.5f;
    const int pad = thickness / 2 + 2;
    const bool horizontal = y0 == y1;
    const int start = horizontal ? min_i(x0, x1) : min_i(y0, y1);
    const int end = horizontal ? max_i(x0, x1) : max_i(y0, y1);
    if (end <= start) return;

    Rect bounds = horizontal ?
        Rect{start, y0 - pad, end - start, pad * 2 + 1} :
        Rect{x0 - pad, start, pad * 2 + 1, end - start};
    Rect area = clipped_shape_bounds(bounds);
    for (int y = area.y; y < area.y + area.h; ++y) {
        for (int x = area.x; x < area.x + area.w; ++x) {
            const float center_x = (float)x + 0.5f;
            const float center_y = (float)y + 0.5f;
            const float center_distance = horizontal ?
                fabsf(center_y - (float)y0) : fabsf(center_x - (float)x0);
            const uint8_t fast_coverage = stroke_coverage(center_distance, half_width);
            if (fast_coverage == 255U) {
                put_shape_pixel(x, y, rgb, opacity, 255U);
                continue;
            }
            if (center_distance >= half_width + SHAPE_EDGE_SOFTNESS) continue;

            unsigned int covered = 0U;
            for (int sy = 0; sy < SHAPE_AA_SAMPLES; ++sy) {
                const float py = (float)y + ((float)sy + 0.5f) / SHAPE_AA_SAMPLES;
                for (int sx = 0; sx < SHAPE_AA_SAMPLES; ++sx) {
                    const float px = (float)x + ((float)sx + 0.5f) / SHAPE_AA_SAMPLES;
                    const float distance = horizontal ?
                        fabsf(py - (float)y0) : fabsf(px - (float)x0);
                    if (distance <= half_width) ++covered;
                }
            }
            const uint8_t coverage = (uint8_t)((covered * 255U + 8U) / 16U);
            put_shape_pixel(x, y, rgb, opacity, coverage);
        }
    }
}

static void put_shape_pixel(int x, int y, uint32_t rgb, uint8_t opacity,
                            uint8_t coverage) {
    if (!coverage || !opacity) return;
    if (coverage == 255U) {
        put_pixel(x, y, rgb, opacity);
        return;
    }
    const uint8_t combined = (uint8_t)(((unsigned int)coverage * opacity + 127U) / 255U);
    put_text_pixel(x, y, rgb, combined);
}

static Rect clipped_shape_bounds(Rect bounds) {
    bounds = intersect(bounds, {0, 0, g_width, g_height});
    if (g_clip_enabled) bounds = intersect(bounds, g_clip);
    return bounds;
}

static void fill_corner_circle(int cx, int cy, int radius,
                               bool right_side, bool bottom_side,
                               uint32_t rgb, uint8_t opacity) {
    const int left = right_side ? cx : cx - radius - 1;
    const int top = bottom_side ? cy : cy - radius - 1;
    const int right = right_side ? cx + radius + 1 : cx;
    const int bottom = bottom_side ? cy + radius + 1 : cy;
    Rect area = clipped_shape_bounds({left, top, right - left, bottom - top});
    for (int y = area.y; y < area.y + area.h; ++y) {
        const float py = (float)y + 0.5f;
        if (bottom_side ? py < (float)cy : py > (float)cy) continue;
        for (int x = area.x; x < area.x + area.w; ++x) {
            const float px = (float)x + 0.5f;
            if (right_side ? px < (float)cx : px > (float)cx) continue;
            put_shape_pixel(x, y, rgb, opacity,
                            circle_coverage(x, y, cx, cy, (float)radius));
        }
    }
}

static void stroke_corner_arc(int cx, int cy, int radius, bool left_side,
                              bool top_side, int thickness, uint32_t rgb,
                              uint8_t opacity) {
    const float half_width = (float)thickness * 0.5f;
    const int pad = thickness / 2 + 2;
    const int x0 = left_side ? cx - radius - pad : cx;
    const int x1 = left_side ? cx : cx + radius + pad + 1;
    const int y0 = top_side ? cy - radius - pad : cy;
    const int y1 = top_side ? cy : cy + radius + pad + 1;
    Rect area = clipped_shape_bounds({x0, y0, x1 - x0, y1 - y0});

    for (int y = area.y; y < area.y + area.h; ++y) {
        const float py = (float)y + 0.5f;
        if (top_side ? py > (float)cy : py < (float)cy) continue;
        for (int x = area.x; x < area.x + area.w; ++x) {
            const float px = (float)x + 0.5f;
            if (left_side ? px > (float)cx : px < (float)cx) continue;
            const float dx = px - (float)cx;
            const float dy = py - (float)cy;
            const float center_distance = sqrtf(dx * dx + dy * dy) - (float)radius;
            const uint8_t fast_coverage = stroke_coverage(center_distance, half_width);
            if (fast_coverage == 255U) {
                put_shape_pixel(x, y, rgb, opacity, 255U);
                continue;
            }
            if (fabsf(center_distance) >= half_width + SHAPE_EDGE_SOFTNESS) continue;

            unsigned int covered = 0U;
            for (int sy = 0; sy < SHAPE_AA_SAMPLES; ++sy) {
                const float sample_y = (float)y + ((float)sy + 0.5f) / SHAPE_AA_SAMPLES;
                for (int sx = 0; sx < SHAPE_AA_SAMPLES; ++sx) {
                    const float sample_x = (float)x + ((float)sx + 0.5f) / SHAPE_AA_SAMPLES;
                    const float sample_dx = sample_x - (float)cx;
                    const float sample_dy = sample_y - (float)cy;
                    const float distance = sqrtf(sample_dx * sample_dx +
                                                 sample_dy * sample_dy) - (float)radius;
                    if (fabsf(distance) <= half_width) ++covered;
                }
            }
            const uint8_t coverage = (uint8_t)((covered * 255U + 8U) / 16U);
            put_shape_pixel(x, y, rgb, opacity, coverage);
        }
    }
}

} // namespace

void fill_round_rect(Rect rect, int radius, uint32_t rgb, uint8_t opacity) {
    if (!g_fb || rect.w <= 0 || rect.h <= 0 || opacity == 0) return;
    if (radius <= 0) {
        cos_fb::fill_rect(rect, rgb, opacity);
        return;
    }

    const int corner_radius = min_i(radius, min_i(rect.w, rect.h) / 2);
    if (corner_radius <= 0) {
        cos_fb::fill_rect(rect, rgb, opacity);
        return;
    }
    const int middle_height = rect.h - corner_radius * 2;
    const int middle_width = rect.w - corner_radius * 2;
    if (middle_height > 0)
        cos_fb::fill_rect({rect.x, rect.y + corner_radius,
                           rect.w, middle_height}, rgb, opacity);
    if (middle_width > 0) {
        cos_fb::fill_rect({rect.x + corner_radius, rect.y,
                           middle_width, corner_radius}, rgb, opacity);
        cos_fb::fill_rect({rect.x + corner_radius,
                           rect.y + rect.h - corner_radius,
                           middle_width, corner_radius}, rgb, opacity);
    }

    const int left_center = rect.x + corner_radius;
    const int right_center = rect.x + rect.w - corner_radius;
    const int top_center = rect.y + corner_radius;
    const int bottom_center = rect.y + rect.h - corner_radius;
    fill_corner_circle(left_center, top_center, corner_radius, false, false,
                       rgb, opacity);
    fill_corner_circle(right_center, top_center, corner_radius, true, false,
                       rgb, opacity);
    fill_corner_circle(right_center, bottom_center, corner_radius, true, true,
                       rgb, opacity);
    fill_corner_circle(left_center, bottom_center, corner_radius, false, true,
                       rgb, opacity);
}

void stroke_round_rect(Rect rect, int radius, uint32_t rgb, int thickness,
                       uint8_t opacity) {
    if (!g_fb || rect.w <= 0 || rect.h <= 0 || opacity == 0 || thickness <= 0) return;
    if (thickness > 64) thickness = 64;
    const int corner_radius = radius <= 0 ? 0 :
        min_i(radius, min_i(rect.w, rect.h) / 2);
    const int left_center = rect.x + corner_radius;
    const int right_center = rect.x + rect.w - corner_radius;
    const int top_center = rect.y + corner_radius;
    const int bottom_center = rect.y + rect.h - corner_radius;

    /* Butt-ended edges meet their quarter-circle arcs without double-blending. */
    if (corner_radius <= 0) {
        draw_line(rect.x, rect.y, rect.x + rect.w, rect.y, rgb, thickness, opacity);
        draw_line(rect.x, rect.y + rect.h, rect.x + rect.w,
                  rect.y + rect.h, rgb, thickness, opacity);
        draw_line(rect.x, rect.y, rect.x, rect.y + rect.h, rgb, thickness, opacity);
        draw_line(rect.x + rect.w, rect.y, rect.x + rect.w,
                  rect.y + rect.h, rgb, thickness, opacity);
        return;
    }
    if (right_center > left_center) {
        draw_stroke_segment(left_center, rect.y, right_center, rect.y,
                            thickness, rgb, opacity);
        draw_stroke_segment(left_center, rect.y + rect.h, right_center,
                            rect.y + rect.h, thickness, rgb, opacity);
    }
    if (bottom_center > top_center) {
        draw_stroke_segment(rect.x, top_center, rect.x, bottom_center,
                            thickness, rgb, opacity);
        draw_stroke_segment(rect.x + rect.w, top_center, rect.x + rect.w,
                            bottom_center, thickness, rgb, opacity);
    }

    stroke_corner_arc(left_center, top_center, corner_radius, true, true,
                      thickness, rgb, opacity);
    stroke_corner_arc(right_center, top_center, corner_radius, false, true,
                      thickness, rgb, opacity);
    stroke_corner_arc(right_center, bottom_center, corner_radius, false, false,
                      thickness, rgb, opacity);
    stroke_corner_arc(left_center, bottom_center, corner_radius, true, false,
                      thickness, rgb, opacity);
}

void draw_line(int x0, int y0, int x1, int y1, uint32_t rgb,
               int thickness, uint8_t opacity) {
    if (!g_fb || opacity == 0) return;
    if (thickness < 1) thickness = 1;
    if (thickness > 64) thickness = 64;
    const float radius = (float)thickness * 0.5f;
    const int pad = thickness / 2 + 2;
    const int left = min_i(x0, x1) - pad;
    const int top = min_i(y0, y1) - pad;
    const int right = max_i(x0, x1) + pad + 1;
    const int bottom = max_i(y0, y1) + pad + 1;
    Rect area = clipped_shape_bounds({left, top, right - left, bottom - top});

    for (int y = area.y; y < area.y + area.h; ++y) {
        for (int x = area.x; x < area.x + area.w; ++x) {
            const uint8_t coverage = line_coverage(x, y, x0, y0, x1, y1, radius);
            put_shape_pixel(x, y, rgb, opacity, coverage);
        }
    }
}

void draw_circle(int cx, int cy, int radius, uint32_t rgb, uint8_t opacity) {
    if (!g_fb || radius <= 0 || opacity == 0) return;
    if (radius > 100000) return;
    Rect area = clipped_shape_bounds({cx - radius - 1, cy - radius - 1,
                                      radius * 2 + 2, radius * 2 + 2});
    for (int y = area.y; y < area.y + area.h; ++y) {
        for (int x = area.x; x < area.x + area.w; ++x) {
            const uint8_t coverage = circle_coverage(x, y, cx, cy, (float)radius);
            put_shape_pixel(x, y, rgb, opacity, coverage);
        }
    }
}

static int floor_pixel(float value) {
    int result = (int)value;
    return (float)result > value ? result - 1 : result;
}

static int ceil_pixel(float value) {
    int result = (int)value;
    return (float)result < value ? result + 1 : result;
}

static uint8_t interpolate_channel(uint8_t c0, uint8_t c1, uint8_t c2,
                                   float w0, float w1, float w2) {
    float value = (float)c0 * w0 + (float)c1 * w1 + (float)c2 * w2;
    if (value < 0.0f) value = 0.0f;
    if (value > 255.0f) value = 255.0f;
    return (uint8_t)(value + 0.5f);
}

void fill_triangle(float x0, float y0, uint32_t rgb0, uint8_t alpha0,
                   float x1, float y1, uint32_t rgb1, uint8_t alpha1,
                   float x2, float y2, uint32_t rgb2, uint8_t alpha2) {
    if (!g_fb) return;
    const float min_xf = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
    const float max_xf = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    const float min_yf = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2);
    const float max_yf = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    if (min_xf < -1000000.0f || max_xf > 1000000.0f ||
        min_yf < -1000000.0f || max_yf > 1000000.0f) return;

    Rect area = {floor_pixel(min_xf), floor_pixel(min_yf),
                 ceil_pixel(max_xf) - floor_pixel(min_xf),
                 ceil_pixel(max_yf) - floor_pixel(min_yf)};
    area = intersect(area, {0, 0, g_width, g_height});
    if (g_clip_enabled) area = intersect(area, g_clip);
    if (area.w <= 0 || area.h <= 0) return;

    const float signed_area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (signed_area == 0.0f) return;
    const uint8_t r0 = (uint8_t)(rgb0 >> 16), g0 = (uint8_t)(rgb0 >> 8), b0 = (uint8_t)rgb0;
    const uint8_t r1 = (uint8_t)(rgb1 >> 16), g1 = (uint8_t)(rgb1 >> 8), b1 = (uint8_t)rgb1;
    const uint8_t r2 = (uint8_t)(rgb2 >> 16), g2 = (uint8_t)(rgb2 >> 8), b2 = (uint8_t)rgb2;

    for (int y = area.y; y < area.y + area.h; ++y) {
        const float py = (float)y + 0.5f;
        for (int x = area.x; x < area.x + area.w; ++x) {
            const float px = (float)x + 0.5f;
            const float w0 = ((x1 - px) * (y2 - py) - (y1 - py) * (x2 - px)) / signed_area;
            const float w1 = ((x2 - px) * (y0 - py) - (y2 - py) * (x0 - px)) / signed_area;
            const float w2 = 1.0f - w0 - w1;
            if (w0 < -0.0001f || w1 < -0.0001f || w2 < -0.0001f) continue;
            const uint32_t color =
                ((uint32_t)interpolate_channel(r0, r1, r2, w0, w1, w2) << 16) |
                ((uint32_t)interpolate_channel(g0, g1, g2, w0, w1, w2) << 8) |
                (uint32_t)interpolate_channel(b0, b1, b2, w0, w1, w2);
            const uint8_t alpha = interpolate_channel(alpha0, alpha1, alpha2,
                                                       w0, w1, w2);
            put_pixel(x, y, color, alpha);
        }
    }
}

static bool read_texture_pixel(const uint8_t* pixels, int width, int height,
                               int pixel_format, int x, int y,
                               uint8_t* red, uint8_t* green,
                               uint8_t* blue, uint8_t* alpha) {
    if (!pixels || width <= 0 || height <= 0 || x < 0 || y < 0 ||
        x >= width || y >= height) return false;
    const size_t index = (size_t)y * (size_t)width + (size_t)x;
    if (pixel_format == 1) { /* Raylib grayscale */
        const uint8_t value = pixels[index];
        *red = value; *green = value; *blue = value; *alpha = 255;
        return true;
    }
    if (pixel_format == 2) { /* Raylib gray + alpha */
        const uint8_t* sample = pixels + index * 2U;
        *red = sample[0]; *green = sample[0]; *blue = sample[0]; *alpha = sample[1];
        return true;
    }
    if (pixel_format == 3) { /* Raylib PIXELFORMAT_UNCOMPRESSED_R5G6B5 */
        const uint8_t* sample = pixels + index * 2U;
        const uint16_t value = (uint16_t)sample[0] | ((uint16_t)sample[1] << 8);
        *red = (uint8_t)(((uint32_t)((value >> 11) & 0x1FU) * 255U + 15U) / 31U);
        *green = (uint8_t)(((uint32_t)((value >> 5) & 0x3FU) * 255U + 31U) / 63U);
        *blue = (uint8_t)(((uint32_t)(value & 0x1FU) * 255U + 15U) / 31U);
        *alpha = 255;
        return true;
    }
    if (pixel_format == 4) { /* Raylib PIXELFORMAT_UNCOMPRESSED_R8G8B8 */
        const uint8_t* sample = pixels + index * 3U;
        *red = sample[0]; *green = sample[1]; *blue = sample[2]; *alpha = 255;
        return true;
    }
    if (pixel_format == 5) { /* Raylib PIXELFORMAT_UNCOMPRESSED_R5G5B5A1 */
        const uint8_t* sample = pixels + index * 2U;
        const uint16_t value = (uint16_t)sample[0] | ((uint16_t)sample[1] << 8);
        *red = (uint8_t)(((uint32_t)((value >> 11) & 0x1FU) * 255U + 15U) / 31U);
        *green = (uint8_t)(((uint32_t)((value >> 6) & 0x1FU) * 255U + 15U) / 31U);
        *blue = (uint8_t)(((uint32_t)((value >> 1) & 0x1FU) * 255U + 15U) / 31U);
        *alpha = (value & 1U) ? 255U : 0U;
        return true;
    }
    if (pixel_format == 6) { /* Raylib PIXELFORMAT_UNCOMPRESSED_R4G4B4A4 */
        const uint8_t* sample = pixels + index * 2U;
        const uint16_t value = (uint16_t)sample[0] | ((uint16_t)sample[1] << 8);
        *red = (uint8_t)(((value >> 12) & 0x0FU) * 17U);
        *green = (uint8_t)(((value >> 8) & 0x0FU) * 17U);
        *blue = (uint8_t)(((value >> 4) & 0x0FU) * 17U);
        *alpha = (uint8_t)((value & 0x0FU) * 17U);
        return true;
    }
    if (pixel_format == 7) { /* Raylib PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 */
        const uint8_t* sample = pixels + index * 4U;
        *red = sample[0]; *green = sample[1]; *blue = sample[2]; *alpha = sample[3];
        return true;
    }
    return false;
}

void fill_textured_triangle(const void* texture_pixels,
                            int texture_width, int texture_height,
                            int pixel_format,
                            float x0, float y0, float u0, float v0,
                            uint32_t tint0, uint8_t alpha0,
                            float x1, float y1, float u1, float v1,
                            uint32_t tint1, uint8_t alpha1,
                            float x2, float y2, float u2, float v2,
                            uint32_t tint2, uint8_t alpha2) {
    const uint8_t* pixels = (const uint8_t*)texture_pixels;
    if (!g_fb || !pixels || texture_width <= 0 || texture_height <= 0) return;
    const float min_xf = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
    const float max_xf = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    const float min_yf = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2);
    const float max_yf = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    if (min_xf < -1000000.0f || max_xf > 1000000.0f ||
        min_yf < -1000000.0f || max_yf > 1000000.0f) return;

    const int left = floor_pixel(min_xf);
    const int top = floor_pixel(min_yf);
    Rect area = {left, top, ceil_pixel(max_xf) - left, ceil_pixel(max_yf) - top};
    area = intersect(area, {0, 0, g_width, g_height});
    if (g_clip_enabled) area = intersect(area, g_clip);
    if (area.w <= 0 || area.h <= 0) return;

    const float signed_area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (signed_area == 0.0f) return;
    const uint8_t tint0_r = (uint8_t)(tint0 >> 16), tint0_g = (uint8_t)(tint0 >> 8), tint0_b = (uint8_t)tint0;
    const uint8_t tint1_r = (uint8_t)(tint1 >> 16), tint1_g = (uint8_t)(tint1 >> 8), tint1_b = (uint8_t)tint1;
    const uint8_t tint2_r = (uint8_t)(tint2 >> 16), tint2_g = (uint8_t)(tint2 >> 8), tint2_b = (uint8_t)tint2;

    for (int y = area.y; y < area.y + area.h; ++y) {
        const float py = (float)y + 0.5f;
        for (int x = area.x; x < area.x + area.w; ++x) {
            const float px = (float)x + 0.5f;
            const float w0 = ((x1 - px) * (y2 - py) - (y1 - py) * (x2 - px)) / signed_area;
            const float w1 = ((x2 - px) * (y0 - py) - (y2 - py) * (x0 - px)) / signed_area;
            const float w2 = 1.0f - w0 - w1;
            if (w0 < -0.0001f || w1 < -0.0001f || w2 < -0.0001f) continue;

            float u = u0 * w0 + u1 * w1 + u2 * w2;
            float v = v0 * w0 + v1 * w1 + v2 * w2;
            int sx = (int)(u * (float)texture_width);
            int sy = (int)(v * (float)texture_height);
            if (sx < 0) sx = 0;
            else if (sx >= texture_width) sx = texture_width - 1;
            if (sy < 0) sy = 0;
            else if (sy >= texture_height) sy = texture_height - 1;

            uint8_t tex_r, tex_g, tex_b, tex_a;
            if (!read_texture_pixel(pixels, texture_width, texture_height,
                                    pixel_format, sx, sy,
                                    &tex_r, &tex_g, &tex_b, &tex_a)) return;
            const uint8_t tint_r = interpolate_channel(tint0_r, tint1_r, tint2_r, w0, w1, w2);
            const uint8_t tint_g = interpolate_channel(tint0_g, tint1_g, tint2_g, w0, w1, w2);
            const uint8_t tint_b = interpolate_channel(tint0_b, tint1_b, tint2_b, w0, w1, w2);
            const uint8_t tint_a = interpolate_channel(alpha0, alpha1, alpha2, w0, w1, w2);
            const uint32_t color = ((uint32_t)(tex_r * tint_r / 255U) << 16) |
                                   ((uint32_t)(tex_g * tint_g / 255U) << 8) |
                                   (uint32_t)(tex_b * tint_b / 255U);
            const uint8_t opacity = (uint8_t)(tex_a * tint_a / 255U);
            put_pixel(x, y, color, opacity);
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

template<bool APPLY_OPACITY>
static void draw_text_impl(int x, int y, const char* utf8, int pixel_size,
                           uint32_t rgb, uint8_t opacity, FontFace face) {
    if (!g_fb || !utf8 || face > FONT_MONO || (APPLY_OPACITY && opacity == 0)) return;
    if (pixel_size < 6) pixel_size = 6;
    if (pixel_size > 64) pixel_size = 64;
    FontFaceData* f = &g_fonts[(int)face];
    if (!f->ready) return;
    float scale = stbtt_ScaleForPixelHeight(&f->info, (float)pixel_size);
    int baseline = y + (int)(scale * f->ascent + 0.5f);
    int line_height = cos_fb::font_line_height(pixel_size, face);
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
        if (glyph->bitmap && glyph->width > 0 && glyph->height > 0 &&
            intersects_visible({gx, gy, glyph->width, glyph->height})) {
            for (int row = 0; row < glyph->height; ++row) {
                for (int col = 0; col < glyph->width; ++col) {
                    uint8_t alpha = glyph->bitmap[row * glyph->width + col];
                    if constexpr (APPLY_OPACITY)
                        alpha = (uint8_t)(((uint16_t)alpha * opacity + 127U) / 255U);
                    if (alpha) put_text_pixel(gx + col, gy + row, rgb, alpha);
                }
            }
        }
        pen += glyph->advance;
        previous = cp;
    }
}

void draw_text(int x, int y, const char* utf8, int pixel_size, uint32_t rgb, FontFace face) {
    draw_text_impl<false>(x, y, utf8, pixel_size, rgb, 255U, face);
}

void draw_text_alpha(int x, int y, const char* utf8, int pixel_size,
                     uint32_t rgb, uint8_t opacity, FontFace face) {
    if (opacity == 255U) {
        cos_fb::draw_text(x, y, utf8, pixel_size, rgb, face);
        return;
    }
    draw_text_impl<true>(x, y, utf8, pixel_size, rgb, opacity, face);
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
    int line_height = cos_fb::font_line_height(pixel_size, face);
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
        const int rotated_x = x + line_height - 1 - (glyph_y + glyph->height - 1);
        const int rotated_y = y + glyph_x;
        if (glyph->bitmap && glyph->width > 0 && glyph->height > 0 &&
            intersects_visible({rotated_x, rotated_y, glyph->height, glyph->width})) {
            for (int row = 0; row < glyph->height; ++row) {
                for (int col = 0; col < glyph->width; ++col) {
                    uint8_t alpha = glyph->bitmap[row * glyph->width + col];
                    if (!alpha) continue;
                    int pixel_x = x + line_height - 1 - (glyph_y + row);
                    int pixel_y = y + glyph_x + col;
                    put_text_pixel(pixel_x, pixel_y, rgb, alpha);
                }
            }
        }
        pen += glyph->advance;
        previous = cp;
    }
}

} // namespace cos_fb

namespace cos_raylib_ui {
namespace {

static Texture2D g_icon_textures[cos_gfx::ICON_COUNT];
static Texture2D g_sprite_textures[cos_gfx::SPRITE_COUNT];
static const size_t RGBA_FRAME_BYTES = 32U * 32U * 4U;

static Texture2D load_rgba_texture(const uint8_t* pixels) {
    if (!pixels) return {};
    Image image = {const_cast<uint8_t*>(pixels), 32, 32, 1,
                   PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    return LoadTextureFromImage(image);
}

struct VectorIconPalette {
    uint32_t background;
    uint32_t border;
    uint32_t primary;
    uint32_t secondary;
    uint32_t inset;
};

static const VectorIconPalette VECTOR_ICON_PALETTES[cos_gfx::ICON_COUNT] = {
    {0x2E2622U, 0xD9C3AEU, 0xF8EEE1U, 0xD98974U, 0x4B3B34U}, /* start */
    {0x352722U, 0xE3C6AFU, 0xFFF1E3U, 0xD78870U, 0x503B32U}, /* showcase */
    {0x322823U, 0xD6C0ABU, 0xF4E6D7U, 0xC98570U, 0x4A3932U}, /* browser */
    {0x342923U, 0xD8C2AEU, 0xFBF0E3U, 0xB98560U, 0x514138U}, /* files */
    {0x362725U, 0xE7C7B6U, 0xFFF0E2U, 0xD9897AU, 0x523A32U}, /* music */
    {0x302823U, 0xDCC7B4U, 0xFFF3E6U, 0xC8806AU, 0x4B3D35U}, /* editor */
    {0x342922U, 0xDDC4AAU, 0xFFF3E5U, 0xD98870U, 0x514034U}, /* app center */
    {0x302722U, 0xD9BFA7U, 0xF8E9D6U, 0xD58670U, 0x4E3A31U}, /* settings */
    {0x302723U, 0xD8C0A9U, 0xF7EADEU, 0xD3856CU, 0x4B3A32U}, /* terminal */
    {0x2D2824U, 0xD8C3AEU, 0xF6EBDDU, 0xD2846AU, 0x4A3D35U}  /* monitor */
};

static int icon_coord(int origin, int size, float design_units) {
    const float scaled = design_units * (float)size / 40.0f;
    return origin + (int)(scaled + 0.5f);
}

static int icon_length(int size, float design_units) {
    const float scaled = design_units * (float)size / 40.0f;
    const int length = (int)(scaled + 0.5f);
    return length > 0 ? length : 1;
}

static void icon_line(int x, int y, int size, float x0, float y0,
                      float x1, float y1, uint32_t rgb, float width = 2.0f) {
    draw_line(icon_coord(x, size, x0), icon_coord(y, size, y0),
              icon_coord(x, size, x1), icon_coord(y, size, y1), rgb,
              icon_length(size, width));
}

static void icon_circle(int x, int y, int size, float cx, float cy,
                        float radius, uint32_t rgb) {
    draw_circle(icon_coord(x, size, cx), icon_coord(y, size, cy),
                icon_length(size, radius), rgb);
}

static void icon_ring(int x, int y, int size, float cx, float cy,
                      float radius, float inner_radius,
                      uint32_t outer, uint32_t inner) {
    icon_circle(x, y, size, cx, cy, radius, outer);
    icon_circle(x, y, size, cx, cy, inner_radius, inner);
}

static void draw_vector_icon(cos_gfx::IconId icon, int x, int y, int size) {
    if (icon >= cos_gfx::ICON_COUNT) return;
    const VectorIconPalette& palette = VECTOR_ICON_PALETTES[(int)icon];
    const int cx = icon_coord(x, size, 20.0f);
    const int cy = icon_coord(y, size, 20.0f);
    const int stroke = icon_length(size, 2.0f);

    if (icon == cos_gfx::ICON_START) {
        /* A clean C_OS orbit mark, drawn at the requested size rather than enlarged from PNG. */
        icon_ring(x, y, size, 20.0f, 20.0f, 13.0f, 10.0f,
                  palette.border, palette.background);
        icon_line(x, y, size, 9.0f, 27.0f, 27.0f, 10.0f,
                  palette.secondary, 1.8f);
        icon_circle(x, y, size, 20.0f, 20.0f, 3.0f, palette.primary);
        icon_circle(x, y, size, 29.0f, 9.0f, 2.0f, palette.secondary);
        icon_circle(x, y, size, 9.0f, 29.0f, 1.5f, palette.border);
        return;
    }

    const int inset = icon_length(size, 2.0f);
    const int radius = icon_length(size, 9.5f);
    const cos_gfx::Rect tile = {x + inset, y + inset,
                                size - inset * 2, size - inset * 2};
    cos_raylib_ui::fill_round_rect(tile, radius, palette.background);
    cos_raylib_ui::stroke_round_rect(tile, radius, palette.border,
                                     icon_length(size, 0.9f), 220);

    switch (icon) {
        case cos_gfx::ICON_SHOWCASE:
            icon_ring(x, y, size, 20.0f, 20.0f, 10.0f, 7.7f,
                      palette.primary, palette.background);
            icon_line(x, y, size, 10.0f, 24.0f, 28.0f, 13.0f,
                      palette.secondary, 1.5f);
            icon_line(x, y, size, 11.0f, 20.0f, 29.0f, 20.0f,
                      palette.border, 1.0f);
            icon_circle(x, y, size, 20.0f, 20.0f, 2.2f, palette.primary);
            icon_circle(x, y, size, 29.0f, 10.0f, 1.6f, palette.secondary);
            break;

        case cos_gfx::ICON_BROWSER:
            icon_ring(x, y, size, 20.0f, 20.0f, 11.0f, 8.8f,
                      palette.primary, palette.background);
            icon_line(x, y, size, 9.0f, 20.0f, 31.0f, 20.0f,
                      palette.secondary, 1.5f);
            icon_line(x, y, size, 20.0f, 9.0f, 20.0f, 31.0f,
                      palette.secondary, 1.5f);
            icon_line(x, y, size, 12.0f, 14.0f, 28.0f, 14.0f,
                      palette.primary, 1.0f);
            icon_line(x, y, size, 12.0f, 26.0f, 28.0f, 26.0f,
                      palette.primary, 1.0f);
            break;

        case cos_gfx::ICON_FILES:
            cos_raylib_ui::fill_round_rect({icon_coord(x, size, 9.0f), icon_coord(y, size, 14.0f),
                             icon_length(size, 12.0f), icon_length(size, 6.0f)},
                            icon_length(size, 2.0f), palette.secondary);
            cos_raylib_ui::fill_round_rect({icon_coord(x, size, 9.0f), icon_coord(y, size, 16.0f),
                             icon_length(size, 22.0f), icon_length(size, 14.0f)},
                            icon_length(size, 3.5f), palette.inset);
            cos_raylib_ui::stroke_round_rect({icon_coord(x, size, 9.0f), icon_coord(y, size, 16.0f),
                               icon_length(size, 22.0f), icon_length(size, 14.0f)},
                              icon_length(size, 3.5f), palette.primary, stroke);
            icon_line(x, y, size, 12.0f, 19.0f, 28.0f, 19.0f,
                      palette.primary, 1.0f);
            break;

        case cos_gfx::ICON_MUSIC:
            icon_line(x, y, size, 23.0f, 12.0f, 23.0f, 26.0f,
                      palette.primary, 2.2f);
            icon_line(x, y, size, 23.0f, 12.0f, 31.0f, 10.0f,
                      palette.primary, 2.2f);
            icon_line(x, y, size, 31.0f, 10.0f, 31.0f, 23.0f,
                      palette.primary, 2.2f);
            icon_circle(x, y, size, 19.0f, 27.0f, 3.2f, palette.secondary);
            icon_circle(x, y, size, 27.0f, 24.0f, 3.2f, palette.secondary);
            break;

        case cos_gfx::ICON_EDITOR:
            cos_raylib_ui::stroke_round_rect({icon_coord(x, size, 11.0f), icon_coord(y, size, 8.0f),
                               icon_length(size, 18.0f), icon_length(size, 25.0f)},
                              icon_length(size, 3.0f), palette.primary, stroke);
            icon_line(x, y, size, 15.0f, 16.0f, 25.0f, 16.0f,
                      palette.secondary, 1.5f);
            icon_line(x, y, size, 15.0f, 21.0f, 25.0f, 21.0f,
                      palette.primary, 1.2f);
            icon_line(x, y, size, 15.0f, 26.0f, 23.0f, 26.0f,
                      palette.primary, 1.2f);
            break;

        case cos_gfx::ICON_STORE:
            cos_raylib_ui::fill_round_rect({icon_coord(x, size, 10.0f), icon_coord(y, size, 15.0f),
                             icon_length(size, 20.0f), icon_length(size, 17.0f)},
                            icon_length(size, 3.0f), palette.inset);
            cos_raylib_ui::stroke_round_rect({icon_coord(x, size, 10.0f), icon_coord(y, size, 15.0f),
                               icon_length(size, 20.0f), icon_length(size, 17.0f)},
                              icon_length(size, 3.0f), palette.primary, stroke);
            icon_line(x, y, size, 15.0f, 15.0f, 15.0f, 12.0f,
                      palette.primary, 1.7f);
            icon_line(x, y, size, 15.0f, 12.0f, 25.0f, 12.0f,
                      palette.primary, 1.7f);
            icon_line(x, y, size, 25.0f, 12.0f, 25.0f, 15.0f,
                      palette.primary, 1.7f);
            icon_line(x, y, size, 20.0f, 19.0f, 20.0f, 27.0f,
                      palette.secondary, 1.6f);
            icon_line(x, y, size, 16.0f, 23.0f, 24.0f, 23.0f,
                      palette.secondary, 1.6f);
            break;

        case cos_gfx::ICON_SETTINGS:
            icon_circle(x, y, size, 20.0f, 20.0f, 8.3f, palette.primary);
            icon_line(x, y, size, 20.0f, 7.0f, 20.0f, 12.0f,
                      palette.primary, 3.0f);
            icon_line(x, y, size, 20.0f, 28.0f, 20.0f, 33.0f,
                      palette.primary, 3.0f);
            icon_line(x, y, size, 7.0f, 20.0f, 12.0f, 20.0f,
                      palette.primary, 3.0f);
            icon_line(x, y, size, 28.0f, 20.0f, 33.0f, 20.0f,
                      palette.primary, 3.0f);
            icon_line(x, y, size, 10.5f, 10.5f, 14.0f, 14.0f,
                      palette.primary, 2.8f);
            icon_line(x, y, size, 26.0f, 26.0f, 29.5f, 29.5f,
                      palette.primary, 2.8f);
            icon_line(x, y, size, 10.5f, 29.5f, 14.0f, 26.0f,
                      palette.primary, 2.8f);
            icon_line(x, y, size, 26.0f, 14.0f, 29.5f, 10.5f,
                      palette.primary, 2.8f);
            icon_circle(x, y, size, 20.0f, 20.0f, 3.2f, palette.background);
            icon_circle(x, y, size, 20.0f, 20.0f, 1.4f, palette.secondary);
            break;

        case cos_gfx::ICON_TERMINAL:
            icon_line(x, y, size, 11.0f, 14.0f, 18.0f, 20.0f,
                      palette.primary, 2.0f);
            icon_line(x, y, size, 18.0f, 20.0f, 11.0f, 26.0f,
                      palette.primary, 2.0f);
            icon_line(x, y, size, 21.0f, 27.0f, 29.0f, 27.0f,
                      palette.secondary, 2.0f);
            break;

        case cos_gfx::ICON_MONITOR:
            cos_raylib_ui::stroke_round_rect({icon_coord(x, size, 8.0f), icon_coord(y, size, 10.0f),
                               icon_length(size, 24.0f), icon_length(size, 17.0f)},
                              icon_length(size, 3.0f), palette.primary, stroke);
            icon_line(x, y, size, 13.0f, 23.0f, 17.0f, 19.0f,
                      palette.secondary, 1.5f);
            icon_line(x, y, size, 17.0f, 19.0f, 21.0f, 22.0f,
                      palette.secondary, 1.5f);
            icon_line(x, y, size, 21.0f, 22.0f, 27.0f, 15.0f,
                      palette.secondary, 1.5f);
            icon_line(x, y, size, 20.0f, 27.0f, 20.0f, 30.0f,
                      palette.primary, 1.5f);
            icon_line(x, y, size, 15.0f, 31.0f, 25.0f, 31.0f,
                      palette.primary, 1.5f);
            break;

        default:
            /* Keep unknown icons legible without falling back to a scaled bitmap. */
            icon_ring(x, y, size, 20.0f, 20.0f, 10.0f, 7.0f,
                      palette.primary, palette.background);
            icon_circle(x, y, size, 20.0f, 20.0f, 2.5f, palette.secondary);
            break;
    }

    (void)cx;
    (void)cy;
}

} // namespace

Texture2D icon_texture(cos_gfx::IconId icon) {
    if (icon >= cos_gfx::ICON_COUNT) return {};
    Texture2D& texture = g_icon_textures[(int)icon];
    if (texture.id) return texture;

    const uint8_t* pixels = nullptr;
    if (icon == cos_gfx::ICON_START) {
        if ((size_t)(cos_start_logo_32_end - cos_start_logo_32_start) != RGBA_FRAME_BYTES)
            return {};
        pixels = cos_start_logo_32_start;
    } else {
        const size_t atlas_bytes = (size_t)(cos_app_icons_rgba_end -
                                             cos_app_icons_rgba_start);
        if (atlas_bytes != (size_t)(cos_gfx::ICON_COUNT - 1) * RGBA_FRAME_BYTES)
            return {};
        pixels = cos_app_icons_rgba_start +
                 ((size_t)icon - 1U) * RGBA_FRAME_BYTES;
    }
    texture = load_rgba_texture(pixels);
    return texture;
}

Texture2D sprite_texture(cos_gfx::SpriteId sprite) {
    if (sprite >= cos_gfx::SPRITE_COUNT) return {};
    Texture2D& texture = g_sprite_textures[(int)sprite];
    if (texture.id) return texture;
    const size_t atlas_bytes = (size_t)(cos_ui_sprites_rgba_end -
                                        cos_ui_sprites_rgba_start);
    if (atlas_bytes != (size_t)cos_gfx::SPRITE_COUNT * RGBA_FRAME_BYTES) return {};
    texture = load_rgba_texture(cos_ui_sprites_rgba_start +
                                (size_t)sprite * RGBA_FRAME_BYTES);
    return texture;
}

void draw_icon(cos_gfx::IconId icon, int x, int y, int size, Color tint) {
    if (size <= 0 || icon >= cos_gfx::ICON_COUNT) return;
    const Texture2D texture = icon_texture(icon);
    if (IsTextureValid(texture)) {
        DrawTexturePro(texture, {0.0f, 0.0f, (float)texture.width,
                                 (float)texture.height},
                       {(float)x, (float)y, (float)size, (float)size},
                       {0.0f, 0.0f}, 0.0f, tint);
        return;
    }
    draw_vector_icon(icon, x, y, size);
}

void draw_sprite(cos_gfx::SpriteId sprite, int x, int y, int size, Color tint) {
    if (size <= 0) return;
    Texture2D texture = sprite_texture(sprite);
    if (!IsTextureValid(texture)) return;
    DrawTexturePro(texture, {0.0f, 0.0f, (float)texture.width,
                             (float)texture.height},
                   {(float)x, (float)y, (float)size, (float)size},
                   {0.0f, 0.0f}, 0.0f, tint);
}

void draw_pointer(int x, int y, cos_gfx::PointerShape shape, uint32_t rgb) {
    draw_pointer(x, y, shape, rgb, 24);
}

void draw_pointer(int x, int y, cos_gfx::PointerShape shape, uint32_t rgb, int size) {
    if (x < 0 || y < 0 || size <= 0) return;
    cos_gfx::SpriteId sprite = cos_gfx::SPRITE_CURSOR_ARROW;
    if (shape == cos_gfx::POINTER_HAND) {
        sprite = cos_gfx::SPRITE_CURSOR_HAND;
    } else if (shape == cos_gfx::POINTER_WAIT) {
        sprite = (cos_gfx::SpriteId)(cos_gfx::SPRITE_CURSOR_WAIT_0 +
                                     ((pit_get_ticks() / 80U) & 7U));
    }
    if (shape != cos_gfx::POINTER_WAIT)
        draw_sprite(sprite, x + 1, y + 2, size, color(0x17121FU, 132));
    draw_sprite(sprite, x, y, size, color(rgb));
}

} // namespace cos_raylib_ui
