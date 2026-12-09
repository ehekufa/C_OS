/*
 * Software rlgl subset for Raylib's 2D modules.
 *
 * Textured and untextured 2D primitives are rasterized into the active C_OS
 * framebuffer. This is not a GL/EGL backend; 3D, shaders and GPU-only texture
 * formats remain unsupported.
 */
#include "rlgl.h"
#include "cos_fb_backend.hpp"
#include "pmm.h"
#include "string.h"

namespace {

static constexpr unsigned int MAX_SOFTWARE_TEXTURES = 128U;
static constexpr unsigned int DEFAULT_WHITE_TEXTURE = 1U;

struct TextureRecord {
    const unsigned char* pixels;
    int width;
    int height;
    int format;
    int mipmaps;
    bool owns_pixels;
};

struct SoftwareVertex {
    float x;
    float y;
    float u;
    float v;
    uint32_t rgb;
    uint8_t alpha;
};

static unsigned char g_white_pixel[4] = {255, 255, 255, 255};
static TextureRecord g_textures[MAX_SOFTWARE_TEXTURES];
static bool g_texture_table_ready;
static unsigned int g_active_texture;
static int g_mode;
static int g_vertex_count;
static float g_texcoord_u;
static float g_texcoord_v;
static unsigned char g_color_r = 255;
static unsigned char g_color_g = 255;
static unsigned char g_color_b = 255;
static unsigned char g_color_a = 255;
static SoftwareVertex g_vertices[4];

static void ensure_texture_table(void) {
    if (g_texture_table_ready) return;
    g_textures[DEFAULT_WHITE_TEXTURE - 1U] = {
        g_white_pixel, 1, 1, RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1, false
    };
    g_texture_table_ready = true;
}

static TextureRecord* texture_record(unsigned int id) {
    ensure_texture_table();
    if (id == 0 || id > MAX_SOFTWARE_TEXTURES) return nullptr;
    TextureRecord* record = &g_textures[id - 1U];
    return record->pixels ? record : nullptr;
}

static int pixel_size_bytes(int format) {
    switch (format) {
        case RL_PIXELFORMAT_UNCOMPRESSED_GRAYSCALE: return 1;
        case RL_PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA: return 2;
        case RL_PIXELFORMAT_UNCOMPRESSED_R5G6B5:
        case RL_PIXELFORMAT_UNCOMPRESSED_R5G5B5A1:
        case RL_PIXELFORMAT_UNCOMPRESSED_R4G4B4A4: return 2;
        case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8: return 3;
        case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8: return 4;
        default: return 0;
    }
}

static bool texture_byte_count(int width, int height, int format, size_t* count) {
    const int bytes_per_pixel = pixel_size_bytes(format);
    if (!count || width <= 0 || height <= 0 || bytes_per_pixel <= 0) return false;
    const size_t w = (size_t)width;
    const size_t h = (size_t)height;
    if (w > (size_t)-1 / h || w * h > (size_t)-1 / (size_t)bytes_per_pixel)
        return false;
    *count = w * h * (size_t)bytes_per_pixel;
    return true;
}

static void draw_triangle(const SoftwareVertex& a, const SoftwareVertex& b,
                          const SoftwareVertex& c) {
    /* Raylib's built-in shape texture is a single white pixel. It can be
       reduced to an ordinary colored triangle in this software backend. */
    if (g_active_texture == 0 || g_active_texture == DEFAULT_WHITE_TEXTURE) {
        cos_fb::fill_triangle(a.x, a.y, a.rgb, a.alpha,
                              b.x, b.y, b.rgb, b.alpha,
                              c.x, c.y, c.rgb, c.alpha);
        return;
    }

    const TextureRecord* texture = texture_record(g_active_texture);
    if (!texture) return;
    cos_fb::fill_textured_triangle(texture->pixels, texture->width,
                                   texture->height, texture->format,
                                   a.x, a.y, a.u, a.v, a.rgb, a.alpha,
                                   b.x, b.y, b.u, b.v, b.rgb, b.alpha,
                                   c.x, c.y, c.u, c.v, c.rgb, c.alpha);
}

static bool to_integral_pixel(float value, int* pixel) {
    if (!pixel || value != value || value < -1000000.0f || value > 1000000.0f)
        return false;
    int rounded = (int)value;
    float remainder = value - (float)rounded;
    if (remainder >= 0.5f) {
        ++rounded;
        remainder -= 1.0f;
    } else if (remainder <= -0.5f) {
        --rounded;
        remainder += 1.0f;
    }
    if (remainder < -0.001f || remainder > 0.001f) return false;
    *pixel = rounded;
    return true;
}

static bool fill_axis_aligned_quad(void) {
    if (g_active_texture != 0U && g_active_texture != DEFAULT_WHITE_TEXTURE)
        return false;

    const SoftwareVertex& first = g_vertices[0];
    float min_x = first.x, max_x = first.x;
    float min_y = first.y, max_y = first.y;
    for (int i = 1; i < 4; ++i) {
        const SoftwareVertex& vertex = g_vertices[i];
        if (vertex.rgb != first.rgb || vertex.alpha != first.alpha) return false;
        if (vertex.x < min_x) min_x = vertex.x;
        if (vertex.x > max_x) max_x = vertex.x;
        if (vertex.y < min_y) min_y = vertex.y;
        if (vertex.y > max_y) max_y = vertex.y;
    }

    int left, right, top, bottom;
    if (!to_integral_pixel(min_x, &left) || !to_integral_pixel(max_x, &right) ||
        !to_integral_pixel(min_y, &top) || !to_integral_pixel(max_y, &bottom) ||
        right <= left || bottom <= top) return false;

    unsigned int corners = 0U;
    for (int i = 0; i < 4; ++i) {
        int x, y;
        if (!to_integral_pixel(g_vertices[i].x, &x) ||
            !to_integral_pixel(g_vertices[i].y, &y)) return false;
        const unsigned int x_side = x == left ? 0U : (x == right ? 1U : 2U);
        const unsigned int y_side = y == top ? 0U : (y == bottom ? 1U : 2U);
        if (x_side > 1U || y_side > 1U) return false;
        const unsigned int corner = 1U << (y_side * 2U + x_side);
        if (corners & corner) return false;
        corners |= corner;
    }
    if (corners != 0x0FU) return false;

    cos_fb::fill_rect({left, top, right - left, bottom - top},
                      first.rgb, first.alpha);
    return true;
}

static void emit_vertex(float x, float y) {
    if (g_vertex_count >= 4) return;
    SoftwareVertex* vertex = &g_vertices[g_vertex_count++];
    vertex->x = x;
    vertex->y = y;
    vertex->u = g_texcoord_u;
    vertex->v = g_texcoord_v;
    vertex->rgb = ((uint32_t)g_color_r << 16) |
                  ((uint32_t)g_color_g << 8) |
                  (uint32_t)g_color_b;
    vertex->alpha = g_color_a;

    if (g_mode == RL_LINES && g_vertex_count == 2) {
        const SoftwareVertex& a = g_vertices[0];
        const SoftwareVertex& b = g_vertices[1];
        cos_fb::draw_line((int)(a.x + (a.x >= 0.0f ? 0.5f : -0.5f)),
                          (int)(a.y + (a.y >= 0.0f ? 0.5f : -0.5f)),
                          (int)(b.x + (b.x >= 0.0f ? 0.5f : -0.5f)),
                          (int)(b.y + (b.y >= 0.0f ? 0.5f : -0.5f)),
                          a.rgb, 1, a.alpha);
        g_vertex_count = 0;
    } else if (g_mode == RL_TRIANGLES && g_vertex_count == 3) {
        draw_triangle(g_vertices[0], g_vertices[1], g_vertices[2]);
        g_vertex_count = 0;
    } else if (g_mode == RL_QUADS && g_vertex_count == 4) {
        if (!fill_axis_aligned_quad()) {
            draw_triangle(g_vertices[0], g_vertices[1], g_vertices[2]);
            draw_triangle(g_vertices[0], g_vertices[2], g_vertices[3]);
        }
        g_vertex_count = 0;
    }
}

} // namespace

extern "C" {

unsigned int rlLoadTexture(const void* data, int width, int height,
                           int format, int mipmapCount) {
    ensure_texture_table();
    size_t byte_count = 0;
    if (!data || !texture_byte_count(width, height, format, &byte_count)) return 0;

    unsigned int slot = 1U;
    while (slot < MAX_SOFTWARE_TEXTURES && g_textures[slot].pixels) ++slot;
    if (slot >= MAX_SOFTWARE_TEXTURES) return 0;

    unsigned char* copy = (unsigned char*)kmalloc(byte_count);
    if (!copy) return 0;
    memcpy(copy, data, byte_count);
    g_textures[slot] = {
        copy, width, height, format, mipmapCount > 0 ? mipmapCount : 1, true
    };
    return slot + 1U;
}

void rlUpdateTexture(unsigned int id, int offsetX, int offsetY,
                     int width, int height, int format, const void* data) {
    TextureRecord* texture = texture_record(id);
    const int bytes_per_pixel = pixel_size_bytes(format);
    if (!texture || !texture->owns_pixels || !data || !bytes_per_pixel ||
        format != texture->format || offsetX < 0 || offsetY < 0 ||
        width <= 0 || height <= 0 || offsetX > texture->width - width ||
        offsetY > texture->height - height) return;

    const size_t row_bytes = (size_t)width * (size_t)bytes_per_pixel;
    unsigned char* destination = (unsigned char*)texture->pixels +
        ((size_t)offsetY * (size_t)texture->width + (size_t)offsetX) *
        (size_t)bytes_per_pixel;
    const unsigned char* source = (const unsigned char*)data;
    for (int row = 0; row < height; ++row) {
        memcpy(destination + (size_t)row * (size_t)texture->width *
                              (size_t)bytes_per_pixel,
               source + (size_t)row * row_bytes, row_bytes);
    }
}

void rlUnloadTexture(unsigned int id) {
    ensure_texture_table();
    if (id <= DEFAULT_WHITE_TEXTURE || id > MAX_SOFTWARE_TEXTURES) return;
    TextureRecord* texture = &g_textures[id - 1U];
    if (texture->owns_pixels) kfree((void*)texture->pixels);
    memset(texture, 0, sizeof(*texture));
    if (g_active_texture == id) g_active_texture = 0;
}

bool cos_raylib_fb_texture_valid(unsigned int id) {
    return texture_record(id) != nullptr;
}

void rlBegin(int mode) {
    g_mode = mode;
    g_vertex_count = 0;
}

void rlEnd(void) {
    g_vertex_count = 0;
    g_mode = 0;
}

void rlVertex2f(float x, float y) { emit_vertex(x, y); }
void rlVertex2i(int x, int y) { emit_vertex((float)x, (float)y); }
void rlVertex3f(float x, float y, float z) { (void)z; emit_vertex(x, y); }
void rlTexCoord2f(float x, float y) {
    g_texcoord_u = x;
    g_texcoord_v = y;
}
void rlNormal3f(float x, float y, float z) { (void)x; (void)y; (void)z; }
void rlColor4ub(unsigned char r, unsigned char g, unsigned char b, unsigned char a) {
    g_color_r = r;
    g_color_g = g;
    g_color_b = b;
    g_color_a = a;
}
void rlSetTexture(unsigned int id) {
    ensure_texture_table();
    g_active_texture = id;
}

Matrix rlGetMatrixModelview(void) {
    Matrix identity = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };
    return identity;
}

} // extern "C"
