#include "font.hpp"
#include "vector2d.hpp"
#include "math_util.hpp"
#include "pmm.h"
#include "string.h"

extern "C" {
    extern const uint8_t font_ubuntu_regular_start[];
    extern const uint8_t font_ubuntu_regular_end[];
    extern const uint8_t font_ubuntu_medium_start[];
    extern const uint8_t font_ubuntu_medium_end[];
    extern const uint8_t font_ubuntu_mono_start[];
    extern const uint8_t font_ubuntu_mono_end[];
}

namespace cos_font {

static inline uint16_t rd_u16(const uint8_t* p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static inline int16_t rd_i16(const uint8_t* p) {
    return (int16_t)rd_u16(p);
}

static inline uint32_t rd_u32(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

struct TrueTypeFace {
    const uint8_t* data;
    uint32_t       size;

    uint32_t cmap_off;
    uint32_t head_off;
    uint32_t hhea_off;
    uint32_t hmtx_off;
    uint32_t maxp_off;
    uint32_t loca_off;
    uint32_t glyf_off;
    uint32_t kern_off;

    uint32_t cmap_sub_off;
    uint16_t cmap_fmt;

    uint16_t units_per_em;
    int16_t  loc_format;
    int16_t  ascent;
    int16_t  descent;
    uint16_t num_hmetrics;
    uint16_t num_glyphs;
    bool     valid;

    bool parse(const uint8_t* blob, uint32_t len) {
        memset(this, 0, sizeof(*this));
        if (!blob || len < 64) return false;
        data = blob;
        size = len;

        uint16_t num_tables = rd_u16(data + 4);
        if (12U + (uint32_t)num_tables * 16U > size) return false;

        for (uint16_t i = 0; i < num_tables; i++) {
            const uint8_t* rec = data + 12 + i * 16;
            uint32_t off = rd_u32(rec + 8);
            if (off >= size) continue;
            if (memcmp(rec, "cmap", 4) == 0) cmap_off = off;
            else if (memcmp(rec, "head", 4) == 0) head_off = off;
            else if (memcmp(rec, "hhea", 4) == 0) hhea_off = off;
            else if (memcmp(rec, "hmtx", 4) == 0) hmtx_off = off;
            else if (memcmp(rec, "maxp", 4) == 0) maxp_off = off;
            else if (memcmp(rec, "loca", 4) == 0) loca_off = off;
            else if (memcmp(rec, "glyf", 4) == 0) glyf_off = off;
            else if (memcmp(rec, "kern", 4) == 0) kern_off = off;
        }

        if (!cmap_off || !head_off || !hhea_off || !hmtx_off || !loca_off || !glyf_off) {
            return false;
        }

        units_per_em = rd_u16(data + head_off + 18);
        loc_format   = rd_i16(data + head_off + 50);
        ascent       = rd_i16(data + hhea_off + 4);
        descent      = rd_i16(data + hhea_off + 6);
        num_hmetrics = rd_u16(data + hhea_off + 34);
        num_glyphs   = maxp_off ? rd_u16(data + maxp_off + 4) : 1024;
        if (units_per_em == 0) units_per_em = 1000;

        /* Locate Unicode BMP format 4 or full Unicode format 12 cmap subtable */
        uint16_t cmap_cnt = rd_u16(data + cmap_off + 2);
        for (uint16_t i = 0; i < cmap_cnt; i++) {
            const uint8_t* er = data + cmap_off + 4 + i * 8;
            uint16_t pid = rd_u16(er);
            uint16_t eid = rd_u16(er + 2);
            uint32_t soff = cmap_off + rd_u32(er + 4);
            if (soff + 8 > size) continue;
            uint16_t fmt = rd_u16(data + soff);
            if ((pid == 3 && (eid == 1 || eid == 10)) || pid == 0) {
                if (fmt == 12) {
                    cmap_sub_off = soff;
                    cmap_fmt = 12;
                    break;
                }
                if (fmt == 4 && cmap_sub_off == 0) {
                    cmap_sub_off = soff;
                    cmap_fmt = 4;
                }
            }
        }

        valid = (cmap_sub_off != 0);
        return valid;
    }

    uint16_t glyph_index(uint32_t cp) const {
        if (!valid) return 0;

        if (cmap_fmt == 12) {
            uint32_t ngroups = rd_u32(data + cmap_sub_off + 12);
            const uint8_t* grp = data + cmap_sub_off + 16;
            int lo = 0, hi = (int)ngroups - 1;
            while (lo <= hi) {
                int mid = (lo + hi) >> 1;
                const uint8_t* g = grp + mid * 12;
                uint32_t sc = rd_u32(g);
                uint32_t ec = rd_u32(g + 4);
                if (cp < sc) hi = mid - 1;
                else if (cp > ec) lo = mid + 1;
                else return (uint16_t)(rd_u32(g + 8) + (cp - sc));
            }
            return 0;
        }

        if (cmap_fmt == 4 && cp <= 0xFFFFU) {
            const uint8_t* sub = data + cmap_sub_off;
            uint16_t seg_cnt = rd_u16(sub + 6) >> 1;
            const uint8_t* end_codes   = sub + 14;
            const uint8_t* start_codes = sub + 16 + seg_cnt * 2;
            const uint8_t* id_deltas   = sub + 16 + seg_cnt * 4;
            const uint8_t* id_roffsets = sub + 16 + seg_cnt * 6;

            int lo = 0, hi = (int)seg_cnt - 1;
            while (lo <= hi) {
                int mid = (lo + hi) >> 1;
                uint16_t ec = rd_u16(end_codes + mid * 2);
                if (cp > ec) {
                    lo = mid + 1;
                } else {
                    uint16_t sc = rd_u16(start_codes + mid * 2);
                    if (cp < sc) {
                        hi = mid - 1;
                    } else {
                        int16_t  delta = rd_i16(id_deltas + mid * 2);
                        uint16_t roff  = rd_u16(id_roffsets + mid * 2);
                        if (roff == 0) {
                            return (uint16_t)((cp + (int32_t)delta) & 0xFFFF);
                        }
                        const uint8_t* gaddr = id_roffsets + mid * 2 + roff + (cp - sc) * 2;
                        if ((uint32_t)(gaddr - data) + 2 > size) return 0;
                        uint16_t gid = rd_u16(gaddr);
                        if (gid == 0) return 0;
                        return (uint16_t)((gid + (int32_t)delta) & 0xFFFF);
                    }
                }
            }
        }
        return 0;
    }

    void get_hmetrics(uint16_t gid, int* adv_fu, int* lsb_fu) const {
        if (!valid || num_hmetrics == 0) {
            if (adv_fu) *adv_fu = 500;
            if (lsb_fu) *lsb_fu = 0;
            return;
        }
        if (gid < num_hmetrics) {
            const uint8_t* p = data + hmtx_off + (uint32_t)gid * 4U;
            if (adv_fu) *adv_fu = rd_u16(p);
            if (lsb_fu) *lsb_fu = rd_i16(p + 2);
        } else {
            const uint8_t* p = data + hmtx_off + (uint32_t)(num_hmetrics - 1) * 4U;
            if (adv_fu) *adv_fu = rd_u16(p);
            const uint8_t* lsb_p = data + hmtx_off + (uint32_t)num_hmetrics * 4U + (uint32_t)(gid - num_hmetrics) * 2U;
            if (lsb_fu) *lsb_fu = ((uint32_t)(lsb_p - data) + 2 <= size) ? rd_i16(lsb_p) : 0;
        }
    }

    int get_kern_fu(uint16_t g1, uint16_t g2) const {
        if (!kern_off || kern_off + 18 > size) return 0;
        uint16_t ntables = rd_u16(data + kern_off + 2);
        if (ntables == 0) return 0;
        /* Check first subtable (OpenType Windows format 0 horizontal kerning) */
        const uint8_t* sub = data + kern_off + 4;
        uint16_t coverage = rd_u16(sub + 4);
        if ((coverage & 0xFF01U) != 0x0001U) return 0;
        uint16_t npairs = rd_u16(sub + 6);
        const uint8_t* pairs = sub + 14;
        if ((uint32_t)(pairs - data) + (uint32_t)npairs * 6U > size) return 0;

        uint32_t target = ((uint32_t)g1 << 16) | (uint32_t)g2;
        int lo = 0, hi = (int)npairs - 1;
        while (lo <= hi) {
            int mid = (lo + hi) >> 1;
            const uint8_t* pr = pairs + mid * 6;
            uint32_t key = rd_u32(pr);
            if (target < key) hi = mid - 1;
            else if (target > key) lo = mid + 1;
            else return rd_i16(pr + 4);
        }
        return 0;
    }

    bool get_glyf_span(uint16_t gid, uint32_t* off_out, uint32_t* len_out) const {
        if (gid >= num_glyphs) return false;
        uint32_t o0 = 0, o1 = 0;
        if (loc_format == 0) {
            const uint8_t* p = data + loca_off + (uint32_t)gid * 2U;
            if ((uint32_t)(p - data) + 4 > size) return false;
            o0 = (uint32_t)rd_u16(p) * 2U;
            o1 = (uint32_t)rd_u16(p + 2) * 2U;
        } else {
            const uint8_t* p = data + loca_off + (uint32_t)gid * 4U;
            if ((uint32_t)(p - data) + 8 > size) return false;
            o0 = rd_u32(p);
            o1 = rd_u32(p + 4);
        }
        if (o1 <= o0 || glyf_off + o1 > size) return false;
        *off_out = glyf_off + o0;
        *len_out = o1 - o0;
        return true;
    }

    /* Map font units (with optional 2x2 F2Dot14 transform + dx/dy) into 24.8 screen coords */
    void append_glyph_path(uint16_t gid, int size_px, int base_x_fp8, int base_y_fp8,
                           int m00, int m01, int m10, int m11, int dx_fu, int dy_fu,
                           VectorPath& out, int depth = 0) const {
        if (depth > 6) return;
        uint32_t goff = 0, glen = 0;
        if (!get_glyf_span(gid, &goff, &glen) || glen < 10) return;

        const uint8_t* g = data + goff;
        int16_t num_contours = rd_i16(g);

        if (num_contours > 0) {
            if (num_contours > 96) return;
            const uint8_t* end_pts = g + 10;
            uint16_t total_pts = (uint16_t)(rd_u16(end_pts + (num_contours - 1) * 2) + 1);
            if (total_pts == 0 || total_pts > 512) return;

            const uint8_t* ins_p = end_pts + num_contours * 2;
            if ((uint32_t)(ins_p - g) + 2 > glen) return;
            uint16_t ins_len = rd_u16(ins_p);
            const uint8_t* ptr = ins_p + 2 + ins_len;
            const uint8_t* gend = g + glen;

            uint8_t flags[512];
            int16_t px_fu[512];
            int16_t py_fu[512];

            /* 1. Unpack flags */
            uint16_t idx = 0;
            while (idx < total_pts && ptr < gend) {
                uint8_t fl = *ptr++;
                flags[idx++] = fl;
                if (fl & 0x08) { /* Repeat */
                    if (ptr >= gend) break;
                    uint8_t rep = *ptr++;
                    while (rep-- > 0 && idx < total_pts) {
                        flags[idx++] = fl;
                    }
                }
            }
            if (idx < total_pts) return;

            /* 2. Unpack delta X coordinates */
            int16_t cur_x = 0;
            for (uint16_t i = 0; i < total_pts; i++) {
                uint8_t fl = flags[i];
                if (fl & 0x02) {
                    if (ptr >= gend) return;
                    int16_t d = *ptr++;
                    cur_x = (int16_t)(cur_x + ((fl & 0x10) ? d : -d));
                } else if (!(fl & 0x10)) {
                    if (ptr + 2 > gend) return;
                    cur_x = (int16_t)(cur_x + rd_i16(ptr));
                    ptr += 2;
                }
                px_fu[i] = cur_x;
            }

            /* 3. Unpack delta Y coordinates */
            int16_t cur_y = 0;
            for (uint16_t i = 0; i < total_pts; i++) {
                uint8_t fl = flags[i];
                if (fl & 0x04) {
                    if (ptr >= gend) return;
                    int16_t d = *ptr++;
                    cur_y = (int16_t)(cur_y + ((fl & 0x20) ? d : -d));
                } else if (!(fl & 0x20)) {
                    if (ptr + 2 > gend) return;
                    cur_y = (int16_t)(cur_y + rd_i16(ptr));
                    ptr += 2;
                }
                py_fu[i] = cur_y;
            }

            /* Transform font units -> 24.8 screen coordinates */
            int32_t sx[512];
            int32_t sy[512];
            int32_t scale_num = size_px * 256;
            int32_t upm       = (int32_t)units_per_em;

            for (uint16_t i = 0; i < total_pts; i++) {
                int32_t fx = ((px_fu[i] * m00 + py_fu[i] * m10) >> 14) + dx_fu;
                int32_t fy = ((px_fu[i] * m01 + py_fu[i] * m11) >> 14) + dy_fu;
                sx[i] = base_x_fp8 + (fx * scale_num) / upm;
                sy[i] = base_y_fp8 - (fy * scale_num) / upm;
            }

            /* 4. Emit quadratic Bezier contours */
            int c_start = 0;
            for (int c = 0; c < num_contours; c++) {
                int c_end = rd_u16(end_pts + c * 2);
                int cnt   = c_end - c_start + 1;
                if (cnt >= 2) {
                    /* Determine starting on-curve point */
                    int32_t start_px, start_py;
                    int first_idx = c_start;
                    bool first_on = (flags[c_start] & 0x01) != 0;
                    bool last_on  = (flags[c_end]   & 0x01) != 0;

                    if (first_on) {
                        start_px = sx[c_start];
                        start_py = sy[c_start];
                        first_idx = c_start + 1;
                    } else if (last_on) {
                        start_px = sx[c_end];
                        start_py = sy[c_end];
                        first_idx = c_start;
                    } else {
                        start_px = (sx[c_end] + sx[c_start]) >> 1;
                        start_py = (sy[c_end] + sy[c_start]) >> 1;
                        first_idx = c_start;
                    }

                    out.move_to_fp8(start_px, start_py);

                    int i = first_idx;
                    while (i <= c_end) {
                        bool on = (flags[i] & 0x01) != 0;
                        if (on) {
                            out.line_to_fp8(sx[i], sy[i]);
                            i++;
                        } else {
                            int32_t cx = sx[i];
                            int32_t cy = sy[i];
                            int next_i = (i < c_end) ? (i + 1) : c_start;
                            if (i < c_end && !(flags[next_i] & 0x01)) {
                                int32_t mx = (cx + sx[next_i]) >> 1;
                                int32_t my = (cy + sy[next_i]) >> 1;
                                out.quad_to_fp8(cx, cy, mx, my);
                                i++;
                            } else if (i < c_end && (flags[next_i] & 0x01)) {
                                out.quad_to_fp8(cx, cy, sx[next_i], sy[next_i]);
                                i += 2;
                            } else {
                                out.quad_to_fp8(cx, cy, start_px, start_py);
                                break;
                            }
                        }
                    }
                    out.close_contour();
                }
                c_start = c_end + 1;
            }
        } else if (num_contours < 0) {
            /* Compound glyph (e.g., Cyrillic Й, й, Ё, ё, accented glyphs) */
            const uint8_t* ptr = g + 10;
            const uint8_t* gend = g + glen;
            uint16_t comp_flags = 0x0020;

            while ((comp_flags & 0x0020) && ptr + 4 <= gend) {
                comp_flags = rd_u16(ptr);
                uint16_t sub_gid = rd_u16(ptr + 2);
                ptr += 4;

                int sub_dx = 0, sub_dy = 0;
                if (comp_flags & 0x0001) { /* WORDS */
                    if (ptr + 4 > gend) break;
                    if (comp_flags & 0x0002) {
                        sub_dx = rd_i16(ptr);
                        sub_dy = rd_i16(ptr + 2);
                    }
                    ptr += 4;
                } else {
                    if (ptr + 2 > gend) break;
                    if (comp_flags & 0x0002) {
                        sub_dx = (int8_t)ptr[0];
                        sub_dy = (int8_t)ptr[1];
                    }
                    ptr += 2;
                }

                int s00 = 16384, s01 = 0, s10 = 0, s11 = 16384;
                if (comp_flags & 0x0008) {
                    if (ptr + 2 > gend) break;
                    s00 = s11 = rd_i16(ptr);
                    ptr += 2;
                } else if (comp_flags & 0x0040) {
                    if (ptr + 4 > gend) break;
                    s00 = rd_i16(ptr);
                    s11 = rd_i16(ptr + 2);
                    ptr += 4;
                } else if (comp_flags & 0x0080) {
                    if (ptr + 8 > gend) break;
                    s00 = rd_i16(ptr);
                    s01 = rd_i16(ptr + 2);
                    s10 = rd_i16(ptr + 4);
                    s11 = rd_i16(ptr + 6);
                    ptr += 8;
                }

                /* Compose with parent transform */
                int nm00 = (s00 * m00 + s01 * m10) >> 14;
                int nm01 = (s00 * m01 + s01 * m11) >> 14;
                int nm10 = (s10 * m00 + s11 * m10) >> 14;
                int nm11 = (s10 * m01 + s11 * m11) >> 14;
                int ndx  = ((sub_dx * m00 + sub_dy * m10) >> 14) + dx_fu;
                int ndy  = ((sub_dx * m01 + sub_dy * m11) >> 14) + dy_fu;

                append_glyph_path(sub_gid, size_px, base_x_fp8, base_y_fp8,
                                  nm00, nm01, nm10, nm11, ndx, ndy, out, depth + 1);
            }
        }
    }
};

/* ==================== Glyph Alpha Bitmap Cache ==================== */

struct CachedGlyph {
    uint32_t key; /* (face_id << 24) | (size_px << 16) | glyph_id */
    int16_t  xoff;
    int16_t  yoff;
    uint16_t w;
    uint16_t h;
    int16_t  advance_px;
    uint8_t* alpha;
    bool     occupied;
};

static const int CACHE_SLOTS = 2048;
static CachedGlyph* g_cache = nullptr;
static TrueTypeFace g_faces[3]; /* 0: Ubuntu Regular, 1: Ubuntu Medium, 2: Ubuntu Mono */
static bool         g_inited = false;
static VectorPath*  g_scratch_path = nullptr;
static uint8_t      g_gamma_lut[256];

void init() {
    if (g_inited) return;

    /* Build FreeType/Cairo-style stem-darkening & sRGB gamma LUT (~gamma 1.42)
     * Approximation: y = a + (a * (255 - a) * 96) / 65025 -> smooth concave boost */
    g_gamma_lut[0] = 0;
    g_gamma_lut[255] = 255;
    for (int i = 1; i < 255; i++) {
        int boost = i + ((i * (255 - i) * 92) / 65025);
        g_gamma_lut[i] = (uint8_t)cos_math::clamp_i(boost, 0, 255);
    }

    g_faces[0].parse(font_ubuntu_regular_start,
                     (uint32_t)(font_ubuntu_regular_end - font_ubuntu_regular_start));
    g_faces[1].parse(font_ubuntu_medium_start,
                     (uint32_t)(font_ubuntu_medium_end - font_ubuntu_medium_start));
    g_faces[2].parse(font_ubuntu_mono_start,
                     (uint32_t)(font_ubuntu_mono_end - font_ubuntu_mono_start));

    g_cache = (CachedGlyph*)kcalloc(CACHE_SLOTS, sizeof(CachedGlyph));
    g_scratch_path = (VectorPath*)kmalloc(sizeof(VectorPath));
    g_inited = true;
}

static const CachedGlyph* get_cached_glyph(int face_id, int size_px, uint16_t gid, int sub_x = 0) {
    if (!g_inited) init();
    const TrueTypeFace& face = g_faces[face_id];
    if (!face.valid || !g_cache || !g_scratch_path) return nullptr;

    sub_x &= 3;
    uint32_t key = ((uint32_t)face_id << 26) | ((uint32_t)sub_x << 24)
                 | ((uint32_t)(size_px & 0xFF) << 16) | (uint32_t)gid;
    uint32_t slot = (key * 2654435761U) & (CACHE_SLOTS - 1);

    for (int probe = 0; probe < 16; probe++) {
        uint32_t idx = (slot + (uint32_t)probe) & (CACHE_SLOTS - 1);
        if (g_cache[idx].occupied && g_cache[idx].key == key) {
            return &g_cache[idx];
        }
        if (!g_cache[idx].occupied) {
            slot = idx;
            break;
        }
        if (probe == 15) {
            slot = (slot + 1U) & (CACHE_SLOTS - 1);
            if (g_cache[slot].alpha) {
                kfree(g_cache[slot].alpha);
                g_cache[slot].alpha = nullptr;
            }
        }
    }

    int adv_fu = 500, lsb_fu = 0;
    face.get_hmetrics(gid, &adv_fu, &lsb_fu);
    int adv_px = (adv_fu * size_px + (face.units_per_em >> 1)) / face.units_per_em;

    g_scratch_path->clear();
    /* Quarter-pixel horizontal subpixel phase offset (0, 64, 128, 192 in 24.8 fixed point) */
    face.append_glyph_path(gid, size_px, sub_x * 64, 0, 16384, 0, 0, 16384, 0, 0, *g_scratch_path, 0);

    CachedGlyph& cg = g_cache[slot];
    cg.key        = key;
    cg.advance_px = (int16_t)adv_px;
    cg.occupied   = true;

    if (g_scratch_path->edge_count == 0) {
        cg.xoff = 0; cg.yoff = 0; cg.w = 0; cg.h = 0;
        cg.alpha = nullptr;
        return &cg;
    }

    int bx0 = (g_scratch_path->min_x >> 8) - 1;
    int by0 = (g_scratch_path->min_y >> 8) - 1;
    int bx1 = (g_scratch_path->max_x >> 8) + 2;
    int by1 = (g_scratch_path->max_y >> 8) + 2;
    int bw  = cos_math::clamp_i(bx1 - bx0, 1, 160);
    int bh  = cos_math::clamp_i(by1 - by0, 1, 160);

    cg.xoff  = (int16_t)bx0;
    cg.yoff  = (int16_t)by0;
    cg.w     = (uint16_t)bw;
    cg.h     = (uint16_t)bh;
    cg.alpha = (uint8_t*)kmalloc((size_t)(bw * bh));
    if (cg.alpha) {
        g_scratch_path->rasterize_alpha(cg.alpha, bx0, by0, bw, bh, false);
        int total = bw * bh;
        for (int i = 0; i < total; i++) {
            cg.alpha[i] = g_gamma_lut[cg.alpha[i]];
        }
    }
    return &cg;
}

static uint32_t decode_utf8(const char*& p) {
    uint8_t c = (uint8_t)*p++;
    if (c < 0x80) return c;
    if ((c & 0xE0) == 0xC0 && *p) {
        uint8_t c2 = (uint8_t)*p++;
        return ((uint32_t)(c & 0x1F) << 6) | (uint32_t)(c2 & 0x3F);
    }
    if ((c & 0xF0) == 0xE0 && p[0] && p[1]) {
        uint8_t c2 = (uint8_t)*p++;
        uint8_t c3 = (uint8_t)*p++;
        return ((uint32_t)(c & 0x0F) << 12) | ((uint32_t)(c2 & 0x3F) << 6) | (uint32_t)(c3 & 0x3F);
    }
    if ((c & 0xF8) == 0xF0 && p[0] && p[1] && p[2]) {
        p += 3;
        return '?';
    }
    return '?';
}

static int resolve_default_size(bool mono, int size_px) {
    if (size_px > 0) return size_px;
    return mono ? 16 : 15;
}

static int measure_internal(const char* str, int face_id, int size_px) {
    if (!str || !*str) return 0;
    if (!g_inited) init();
    const TrueTypeFace& face = g_faces[face_id];
    if (!face.valid) return (int)strlen(str) * 8;

    int total_fu = 0;
    uint16_t prev_gid = 0;
    bool has_prev = false;
    const char* p = str;

    while (*p) {
        uint32_t cp = decode_utf8(p);
        if (cp == '\n') break;
        uint16_t gid = face.glyph_index(cp);
        if (has_prev && face_id != 2) {
            total_fu += face.get_kern_fu(prev_gid, gid);
        }
        int adv_fu = 0, lsb = 0;
        face.get_hmetrics(gid, &adv_fu, &lsb);
        total_fu += adv_fu;
        prev_gid = gid;
        has_prev = true;
    }

    return (total_fu * size_px + (face.units_per_em >> 1)) / face.units_per_em;
}

int text_width(const char* str, bool mono, int size_px) {
    int sz = resolve_default_size(mono, size_px);
    return measure_internal(str, mono ? 2 : 0, sz);
}

int text_width_bold(const char* str, int size_px) {
    int sz = resolve_default_size(false, size_px);
    return measure_internal(str, 1, sz);
}

void draw_text(Canvas& cv, int x, int y, const char* str, uint32_t color,
               bool bold, bool mono, int size_px) {
    if (!str || !*str) return;
    if (!g_inited) init();

    int face_id = mono ? 2 : (bold ? 1 : 0);
    int sz      = resolve_default_size(mono, size_px);
    const TrueTypeFace& face = g_faces[face_id];
    if (!face.valid) return;

    /* Align baseline naturally inside standard 16px..sz row height */
    int baseline_y = y + (sz * face.ascent + (face.units_per_em >> 1)) / face.units_per_em;
    if (size_px == 0 && !mono) {
        baseline_y = y + 13; /* Crisp optical centering inside 16px UI rows */
    } else if (size_px == 0 && mono) {
        baseline_y = y + 13;
    }

    int pen_fu = 0;
    uint16_t prev_gid = 0;
    bool has_prev = false;
    const char* p = str;

    while (*p) {
        uint32_t cp = decode_utf8(p);
        if (cp == '\n') break;

        uint16_t gid = face.glyph_index(cp);
        if (has_prev && !mono) {
            pen_fu += face.get_kern_fu(prev_gid, gid);
        }

        /* Quarter-pixel (1/4 px = 26.6 fixed point) pen position in pure 32-bit integer math */
        int pen_q4 = (pen_fu * sz * 4 + (face.units_per_em >> 1)) / (int)face.units_per_em;
        int gx     = x + (pen_q4 >> 2);
        int sub_x  = pen_q4 & 3;
        const CachedGlyph* cg = get_cached_glyph(face_id, sz, gid, mono ? 0 : sub_x);
        if (cg && cg->alpha) {
            int dx0 = gx + cg->xoff;
            int dy0 = baseline_y + cg->yoff;
            for (int row = 0; row < (int)cg->h; row++) {
                int py = dy0 + row;
                if (py < cv.clip_y0 || py >= cv.clip_y1) continue;
                const uint8_t* arow = cg->alpha + row * cg->w;
                for (int col = 0; col < (int)cg->w; col++) {
                    uint8_t a = arow[col];
                    if (a) cv.blend_pixel(dx0 + col, py, color, a);
                }
            }
        }

        int adv_fu = 0, lsb = 0;
        face.get_hmetrics(gid, &adv_fu, &lsb);
        pen_fu += adv_fu;
        prev_gid = gid;
        has_prev = true;
    }
}

void draw_text_centered(Canvas& cv, int cx, int y, const char* str, uint32_t color,
                        bool bold, int size_px) {
    int sz = resolve_default_size(false, size_px);
    int w  = measure_internal(str, bold ? 1 : 0, sz);
    draw_text(cv, cx - w / 2, y, str, color, bold, false, size_px);
}

void draw_text_clipped(Canvas& cv, int x, int y, int max_w, const char* str, uint32_t color,
                       bool bold, int size_px) {
    if (!str || max_w <= 0) return;
    int prev_x0 = cv.clip_x0, prev_y0 = cv.clip_y0, prev_x1 = cv.clip_x1, prev_y1 = cv.clip_y1;
    int nx0 = cos_math::max_i(x, prev_x0);
    int nx1 = cos_math::min_i(x + max_w, prev_x1);
    if (nx0 < nx1) {
        cv.clip_x0 = nx0;
        cv.clip_x1 = nx1;
        draw_text(cv, x, y, str, color, bold, false, size_px);
    }
    cv.clip_x0 = prev_x0; cv.clip_y0 = prev_y0; cv.clip_x1 = prev_x1; cv.clip_y1 = prev_y1;
}

} // namespace cos_font
