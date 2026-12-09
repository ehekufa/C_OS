#include "cos_lvgl.hpp"
#include "plutovg.h"
#define LODEPNG_NO_COMPILE_CPP
#include "libs/lodepng/lodepng.h"
#include "pmm.h"
#include "string.h"
#include "math.h"

namespace cos_svg {

extern "C" {
extern const uint8_t cos_asset_c_os_logo_24_start[];
extern const uint8_t cos_asset_c_os_logo_24_end[];
extern const uint8_t cos_asset_files_icon_start[];
extern const uint8_t cos_asset_files_icon_end[];
extern const uint8_t cos_asset_browser_icon_start[];
extern const uint8_t cos_asset_browser_icon_end[];
extern const uint8_t cos_asset_browser_icon_76_start[];
extern const uint8_t cos_asset_browser_icon_76_end[];
extern const uint8_t cos_asset_browser_icon_24_start[];
extern const uint8_t cos_asset_browser_icon_24_end[];
extern const uint8_t cos_asset_browser_icon_18_start[];
extern const uint8_t cos_asset_browser_icon_18_end[];
extern const uint8_t cos_asset_music_icon_start[];
extern const uint8_t cos_asset_music_icon_end[];
extern const uint8_t cos_asset_editor_icon_start[];
extern const uint8_t cos_asset_editor_icon_end[];
extern const uint8_t cos_asset_app_center_icon_start[];
extern const uint8_t cos_asset_app_center_icon_end[];
extern const uint8_t cos_asset_settings_icon_start[];
extern const uint8_t cos_asset_settings_icon_end[];
extern const uint8_t cos_asset_terminal_icon_start[];
extern const uint8_t cos_asset_terminal_icon_end[];
extern const uint8_t cos_asset_monitor_icon_start[];
extern const uint8_t cos_asset_monitor_icon_end[];
}

/* Official W3C SVG path of Mozilla Firefox Quantum (24x24 viewBox) */
static const char* k_w3c_firefox =
    "M8.824 7.287c.008 0 .004 0 0 0zm-2.8-1.4c.006 0 .003 0 0 0zm16.754 2.161c-.505-1.215-1.53-2.528-2.333-2.943"
    ".654 1.283 1.033 2.57 1.177 3.53l.002.02c-1.314-3.278-3.544-4.6-5.366-7.477-.091-.147-.184-.292-.273-.446a3.545 "
    "3.545 0 01-.13-.24 2.118 2.118 0 01-.172-.46.03.03 0 00-.027-.03.038.038 0 00-.021 0l-.006.001a.037.037 0 00-.01"
    ".005L15.624 0c-2.585 1.515-3.657 4.168-3.932 5.856a6.197 6.197 0 00-2.305.587.297.297 0 00-.147.37c.057.162.24"
    ".24.405.17a5.622 5.622 0 012.008-.523l.067-.005a5.847 5.847 0 011.957.222l.095.03a5.816 5.816 0 01.616.228c.08"
    ".036.16.073.238.112l.107.055a5.835 5.835 0 01.368.211 5.953 5.953 0 012.034 2.104c-.62-.437-1.733-.868-2.803-.681 "
    "4.183 2.09 3.06 9.292-2.737 9.02a5.164 5.164 0 01-1.513-.292 4.42 4.42 0 01-.538-.232c-1.42-.757-2.593-2.121-2.74-3.806 "
    "0 0 .537-2 3.845-2 .357 0 1.38-.998 1.398-1.287-.005-.095-2.035-.9-2.817-1.677-.422-.416-.622-.616-.8-.767a3.47 "
    "3.47 0 00-.301-.227 5.388 5.388 0 01-.032-2.842c-1.195.544-2.124 1.403-2.8 2.163h-.006c-.46-.582-.428-2.51-.402-2.913"
    "-.006-.025-.343.176-.389.206-.408.29-.787.616-1.136.974-.397.403-.76.839-1.085 1.303a9.816 9.816 0 00-1.562 3.52c-.02"
    ".083-.11.487-.19 1.073-.013.09-.026.181-.037.272a7.8 7.8 0 00-.069.667l-.002.034-.023.387-.001.06C.386 18.795 "
    "5.593 24 12.016 24c5.752 0 10.527-4.176 11.463-9.661.02-.149.035-.298.052-.448.232-1.994-.025-4.092-.753-5.844z";

/* Official W3C SVG path of Android Robot (24x24 viewBox) */
static const char* k_w3c_android =
    "M18.4395 5.5586c-.675 1.1664-1.352 2.3318-2.0274 3.498-.0366-.0155-.0742-.0286-.1113-.043-1.8249-.6957-3.484-.8-4.42-.787-1.8551"
    ".0185-3.3544.4643-4.2597.8203-.084-.1494-1.7526-3.021-2.0215-3.4864a1.1451 1.1451 0 0 0-.1406-.1914c-.3027-.364-.9054-.4859-1.379"
    "-.203-.475.282-.7136.9361-.3886 1.5019 1.9466 3.3696-.0966-.2158 1.9473 3.3593.0172.031-.4946.2642-1.3926 1.0177C2.8987 12.176.452 "
    "14.772 0 18.9902h24c-.119-1.1108-.3686-2.099-.7461-3.0683-.7438-1.9118-1.8435-3.2928-2.7402-4.1836a12.1048 12.1048 0 0 0-2.1309"
    "-1.6875c.6594-1.122 1.312-2.2559 1.9649-3.3848.2077-.3615.1886-.7956-.0079-1.1191a1.1001 1.1001 0 0 0-.8515-.5332c-.5225-.0536"
    "-.9392.3128-1.0488.5449zm-.0391 8.461c.3944.5926.324 1.3309-.1562 1.6503-.4799.3197-1.188.0985-1.582-.4941-.3944-.5927-.3259"
    "-1.331.1543-1.6504.4727-.315 1.1812-.1086 1.584.4941zM7.207 13.5273c.4803.3195.5486 1.0577.1543 1.6504-.394.5926-1.1039.8138"
    "-1.584.4941-.48-.3194-.5486-1.0577-.1543-1.6504.4028-.6021 1.1087-.8106 1.584-.4941z";

/* Official Ubuntu Yaru settings-app-symbolic.svg gear (16x16 viewBox) */
static const char* k_w3c_yaru_gear =
    "M8.1816.9844c-2.4785-.0625-4.916 1.207-6.2441 3.5078-1.9375 3.3555-.7871 7.6445 2.5684 9.582 3.3554 1.9375 7.6445.7871 "
    "9.582-2.5684 1.9375-3.3554.7871-7.6445-2.5684-9.582A7.0057 7.0057 0 0 0 8.1816.9844zM8 2a6 6 0 0 1 6 6 6 6 0 0 1-6 6 "
    "6 6 0 0 1-6-6 6 6 0 0 1 6-6zM6.6836.1328v1.5352a6.4472 6.4472 0 0 1 2.6348 0V.1328zm-2.752.9746L1.9336 2.8125l.9824 "
    "1.1777a6.4472 6.4472 0 0 1 2.0254-1.6855zm8.1328.0156-.9902 1.1817c.0566.0312.1133.0605.1699.0937a6.4472 6.4472 0 0 1 "
    "1.8418 1.5957l1.0059-1.1992zM.4492 5.3398.0195 7.9316l1.5215.2696a6.4472 6.4472 0 0 1 .4453-2.5899zm15.0918 0-1.5234.2696"
    "a6.4472 6.4472 0 0 1 .4531 2.5937l1.5313-.2695zM1.8594 10.0352l-1.3516.7812 1.3301 2.2754 1.3457-.7773a6.4472 6.4472 0 0 1"
    "-1.3242-2.2793zm12.3047.002a6.4472 6.4472 0 0 1-1.3184 2.2812l1.3438.7754 1.3007-2.2832zM4.6113 13.5059l-.5449 1.4726 "
    "2.4785.8965.5332-1.4629a6.4472 6.4472 0 0 1-2.4668-.9062zm6.8145.0175a6.4472 6.4472 0 0 1-2.4824.8926l.5332 1.4707 "
    "2.4648-.9258zM7.6484 3.0117c-1.5976.1133-3.1191.9883-3.9804 2.4805-1.3848 2.3965-.5625 5.4609 1.834 6.8457 2.3964 "
    "1.3848 5.4609.5625 6.8457-1.834 1.3847-2.3965.5625-5.4609-1.834-6.8457a4.9888 4.9888 0 0 0-2.8653-.6465zM8 4a4 4 0 0 1 "
    "4 4 4 4 0 0 1-4 4 4 4 0 0 1-4-4 4 4 0 0 1 4-4z";

static lv_image_dsc_t g_wallpaper_dsc;
static uint32_t*      g_wallpaper_buf = nullptr;
static lv_image_dsc_t g_start_icon_dsc;

static lv_image_dsc_t g_cursor_dsc;
static lv_image_dsc_t g_android_96_dsc;
static lv_image_dsc_t g_ff_76_dsc;
static lv_image_dsc_t g_ff_24_dsc;
static lv_image_dsc_t g_ff_18_dsc;
static lv_image_dsc_t g_app_icons[9];
static lv_image_dsc_t g_folder_dsc[2];
static lv_image_dsc_t g_shield_dsc;
static lv_image_dsc_t g_lock_dsc;
static lv_image_dsc_t g_star_dsc[2];

static bool decode_png_to_dsc(lv_image_dsc_t* dsc, const uint8_t* begin, const uint8_t* end,
                              uint16_t expected_w, uint16_t expected_h, bool opaque) {
    unsigned char* rgba = nullptr;
    unsigned width = 0;
    unsigned height = 0;
    const size_t png_size = (size_t)(end - begin);
    const unsigned error = lodepng_decode32(&rgba, &width, &height, begin, png_size);
    if (error || !rgba || width != expected_w || height != expected_h) {
        if (rgba) lv_free(rgba);
        return false;
    }

    const uint32_t pixel_count = (uint32_t)width * height;
    const uint32_t data_size = pixel_count * 4U;
    uint32_t* pixels = (uint32_t*)kmalloc(data_size);
    if (!pixels) {
        lv_free(rgba);
        return false;
    }
    for (uint32_t i = 0; i < pixel_count; i++) {
        const uint8_t* px = rgba + i * 4U;
        const uint32_t alpha = opaque ? 0xFFU : px[3];
        pixels[i] = (alpha << 24) | ((uint32_t)px[0] << 16) |
                    ((uint32_t)px[1] << 8) | px[2];
    }
    lv_free(rgba);

    memset(dsc, 0, sizeof(*dsc));
    dsc->header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc->header.cf = opaque ? LV_COLOR_FORMAT_XRGB8888 : LV_COLOR_FORMAT_ARGB8888;
    dsc->header.w = (uint16_t)width;
    dsc->header.h = (uint16_t)height;
    dsc->header.stride = width * 4U;
    dsc->data_size = data_size;
    dsc->data = (const uint8_t*)pixels;
    return true;
}

/* Convert PlutoVG premultiplied ARGB32 surface into straight LV_COLOR_FORMAT_ARGB8888 lv_image_dsc_t */
static void finalize_pluto_to_lvimg(plutovg_surface_t* surf, lv_image_dsc_t* out_dsc, bool opaque_xrgb = false) {
    int w = plutovg_surface_get_width(surf);
    int h = plutovg_surface_get_height(surf);
    uint8_t* src = plutovg_surface_get_data(surf);
    int stride = plutovg_surface_get_stride(surf);

    uint32_t total_bytes = (uint32_t)(w * h * 4);
    uint8_t* dst = (uint8_t*)kmalloc(total_bytes);

    for (int y = 0; y < h; y++) {
        const uint32_t* srow = (const uint32_t*)(src + y * stride);
        uint32_t* drow = (uint32_t*)(dst + y * w * 4);
        for (int x = 0; x < w; x++) {
            uint32_t px = srow[x];
            uint32_t a = (px >> 24) & 0xFFU;
            uint32_t r = (px >> 16) & 0xFFU;
            uint32_t g = (px >> 8)  & 0xFFU;
            uint32_t b = px & 0xFFU;
            if (!opaque_xrgb && a > 0 && a < 255) {
                r = (r * 255U + (a >> 1)) / a;
                g = (g * 255U + (a >> 1)) / a;
                b = (b * 255U + (a >> 1)) / a;
                if (r > 255U) r = 255U;
                if (g > 255U) g = 255U;
                if (b > 255U) b = 255U;
            }
            if (opaque_xrgb) a = 0xFFU;
            drow[x] = (a << 24) | (r << 16) | (g << 8) | b;
        }
    }

    memset(out_dsc, 0, sizeof(*out_dsc));
    out_dsc->header.magic  = LV_IMAGE_HEADER_MAGIC;
    out_dsc->header.cf     = opaque_xrgb ? LV_COLOR_FORMAT_XRGB8888 : LV_COLOR_FORMAT_ARGB8888;
    out_dsc->header.flags  = 0;
    out_dsc->header.w      = w;
    out_dsc->header.h      = h;
    out_dsc->header.stride = w * 4;
    out_dsc->data_size     = total_bytes;
    out_dsc->data          = dst;
}

static void render_firefox_pluto(lv_image_dsc_t* out_dsc, int sz, bool with_bg_disc) {
    plutovg_surface_t* surf = plutovg_surface_create(sz, sz);
    plutovg_canvas_t* cv = plutovg_canvas_create(surf);
    float s = (float)sz;

    if (with_bg_disc) {
        plutovg_canvas_circle(cv, s * 0.5f, s * 0.5f, s * 0.47f);
        plutovg_canvas_set_rgb(cv, 0.125f, 0.071f, 0.227f);
        plutovg_canvas_fill(cv);
    }

    float pad = with_bg_disc ? (s * 0.08f) : (s * 0.02f);
    float inner = s - pad * 2.0f;

    /* Radial ocean-indigo-cyan globe core */
    plutovg_gradient_stop_t globe_stops[3] = {
        {0.0f, {0.00f, 0.65f, 0.98f, 1.0f}},
        {0.55f,{0.46f, 0.26f, 0.90f, 1.0f}},
        {1.0f, {0.22f, 0.09f, 0.48f, 1.0f}}
    };
    plutovg_canvas_circle(cv, s * 0.50f, s * 0.53f, inner * 0.37f);
    plutovg_canvas_set_radial_gradient(cv, s * 0.56f, s * 0.44f, inner * 0.40f,
                                       s * 0.56f, s * 0.44f, inner * 0.04f,
                                       PLUTOVG_SPREAD_METHOD_PAD, globe_stops, 3, nullptr);
    plutovg_canvas_fill(cv);

    /* Official W3C Firefox SVG fox flame with 3-stop linear gradient */
    plutovg_path_t* fox = plutovg_path_create();
    plutovg_path_parse(fox, k_w3c_firefox, -1);

    plutovg_canvas_save(cv);
    plutovg_canvas_translate(cv, pad, pad);
    plutovg_canvas_scale(cv, inner / 24.0f, inner / 24.0f);

    plutovg_gradient_stop_t flame_stops[4] = {
        {0.00f, {1.00f, 0.82f, 0.26f, 1.0f}}, /* #FFD142 */
        {0.42f, {1.00f, 0.44f, 0.16f, 1.0f}}, /* #FF7129 */
        {0.78f, {0.95f, 0.15f, 0.44f, 1.0f}}, /* #F22670 */
        {1.00f, {0.72f, 0.08f, 0.58f, 1.0f}}
    };
    plutovg_canvas_set_linear_gradient(cv, 19.0f, 2.0f, 4.0f, 22.0f,
                                       PLUTOVG_SPREAD_METHOD_PAD, flame_stops, 4, nullptr);
    plutovg_canvas_fill_path(cv, fox);
    plutovg_canvas_restore(cv);

    plutovg_path_destroy(fox);
    finalize_pluto_to_lvimg(surf, out_dsc, false);
    plutovg_canvas_destroy(cv);
    plutovg_surface_destroy(surf);
}

static void render_android_pluto(lv_image_dsc_t* out_dsc, int sz, bool adaptive_badge) {
    plutovg_surface_t* surf = plutovg_surface_create(sz, sz);
    plutovg_canvas_t* cv = plutovg_canvas_create(surf);
    float s = (float)sz;

    if (adaptive_badge) {
        plutovg_gradient_stop_t bg_stops[2] = {
            {0.0f, {0.49f, 0.38f, 0.96f, 1.0f}},
            {1.0f, {0.36f, 0.25f, 0.64f, 1.0f}}
        };
        plutovg_canvas_circle(cv, s * 0.5f, s * 0.5f, s * 0.47f);
        plutovg_canvas_set_linear_gradient(cv, 0, 0, s, s, PLUTOVG_SPREAD_METHOD_PAD, bg_stops, 2, nullptr);
        plutovg_canvas_fill(cv);
    }

    plutovg_path_t* bot = plutovg_path_create();
    plutovg_path_parse(bot, k_w3c_android, -1);

    float pad = adaptive_badge ? (s * 0.18f) : (s * 0.04f);
    float inner = s - pad * 2.0f;

    plutovg_canvas_save(cv);
    plutovg_canvas_translate(cv, pad, pad - (adaptive_badge ? s * 0.03f : 0.0f));
    plutovg_canvas_scale(cv, inner / 24.0f, inner / 24.0f);
    plutovg_canvas_set_fill_rule(cv, PLUTOVG_FILL_RULE_EVEN_ODD);
    if (adaptive_badge) plutovg_canvas_set_rgb(cv, 0.97f, 0.95f, 1.0f);
    else                plutovg_canvas_set_rgb(cv, 0.816f, 0.737f, 1.0f); /* #D0BCFF */
    plutovg_canvas_fill_path(cv, bot);
    plutovg_canvas_restore(cv);

    plutovg_path_destroy(bot);
    finalize_pluto_to_lvimg(surf, out_dsc, false);
    plutovg_canvas_destroy(cv);
    plutovg_surface_destroy(surf);
}

static void render_c_os_mark(lv_image_dsc_t* out_dsc, int sz) {
    plutovg_surface_t* surf = plutovg_surface_create(sz, sz);
    plutovg_canvas_t* cv = plutovg_canvas_create(surf);
    const float center = (float)sz * 0.5f;
    plutovg_gradient_stop_t bg_stops[2] = {
        {0.0f, {0.40f, 0.24f, 0.68f, 1.0f}},
        {1.0f, {0.15f, 0.35f, 0.74f, 1.0f}}
    };

    plutovg_canvas_circle(cv, center, center, (float)sz * 0.47f);
    plutovg_canvas_set_linear_gradient(cv, 0.0f, 0.0f, (float)sz, (float)sz,
                                       PLUTOVG_SPREAD_METHOD_PAD, bg_stops, 2, nullptr);
    plutovg_canvas_fill(cv);

    /* Two offset elliptical orbits and satellites form a C_OS-specific mark. */
    plutovg_canvas_save(cv);
    plutovg_canvas_translate(cv, center, center);
    plutovg_canvas_rotate(cv, -0.52f);
    plutovg_canvas_ellipse(cv, 0.0f, 0.0f, (float)sz * 0.29f, (float)sz * 0.18f);
    plutovg_canvas_set_rgb(cv, 0.82f, 0.60f, 1.0f);
    plutovg_canvas_set_line_width(cv, (float)sz * 0.075f);
    plutovg_canvas_stroke(cv);
    plutovg_canvas_restore(cv);

    plutovg_canvas_save(cv);
    plutovg_canvas_translate(cv, center, center);
    plutovg_canvas_rotate(cv, 0.52f);
    plutovg_canvas_ellipse(cv, 0.0f, 0.0f, (float)sz * 0.26f, (float)sz * 0.13f);
    plutovg_canvas_set_rgb(cv, 0.38f, 0.82f, 0.96f);
    plutovg_canvas_set_line_width(cv, (float)sz * 0.055f);
    plutovg_canvas_stroke(cv);
    plutovg_canvas_restore(cv);

    plutovg_canvas_circle(cv, center, center, (float)sz * 0.095f);
    plutovg_canvas_set_rgb(cv, 1.0f, 0.96f, 1.0f);
    plutovg_canvas_fill(cv);
    plutovg_canvas_circle(cv, center + (float)sz * 0.30f, center - (float)sz * 0.19f,
                          (float)sz * 0.075f);
    plutovg_canvas_set_rgb(cv, 1.0f, 0.55f, 0.84f);
    plutovg_canvas_fill(cv);
    plutovg_canvas_circle(cv, center - (float)sz * 0.27f, center + (float)sz * 0.24f,
                          (float)sz * 0.06f);
    plutovg_canvas_set_rgb(cv, 0.45f, 0.84f, 1.0f);
    plutovg_canvas_fill(cv);

    finalize_pluto_to_lvimg(surf, out_dsc, false);
    plutovg_canvas_destroy(cv);
    plutovg_surface_destroy(surf);
}

static void draw_squircle_bg(plutovg_canvas_t* cv, float s,
                             float r0, float g0, float b0,
                             float r1, float g1, float b1) {
    plutovg_gradient_stop_t stops[2] = {
        {0.0f, {r0, g0, b0, 1.0f}},
        {1.0f, {r1, g1, b1, 1.0f}}
    };
    float pad = s * 0.05f;
    plutovg_canvas_round_rect(cv, pad, pad, s - pad * 2.0f, s - pad * 2.0f, s * 0.25f, s * 0.25f);
    plutovg_canvas_set_linear_gradient(cv, 0, 0, 0, s, PLUTOVG_SPREAD_METHOD_PAD, stops, 2, nullptr);
    plutovg_canvas_fill(cv);
}

static void render_app_icon_pluto(lv_image_dsc_t* out_dsc, AppIconId id, int sz) {
    if (id == ICON_SHOWCASE) { render_c_os_mark(out_dsc, sz); return; }
    if (id == ICON_BROWSER)      { render_firefox_pluto(out_dsc, sz, true); return; }

    plutovg_surface_t* surf = plutovg_surface_create(sz, sz);
    plutovg_canvas_t* cv = plutovg_canvas_create(surf);
    float s = (float)sz;

    switch (id) {
        case ICON_FILES: {
            draw_squircle_bg(cv, s, 0.26f, 0.52f, 0.96f, 0.10f, 0.39f, 0.85f);
            plutovg_canvas_round_rect(cv, s * 0.21f, s * 0.28f, s * 0.26f, s * 0.14f, 3.0f, 3.0f);
            plutovg_canvas_set_rgb(cv, 1.0f, 0.86f, 0.45f);
            plutovg_canvas_fill(cv);
            plutovg_canvas_round_rect(cv, s * 0.20f, s * 0.34f, s * 0.60f, s * 0.40f, 4.5f, 4.5f);
            plutovg_canvas_set_rgb(cv, 1.0f, 0.96f, 0.84f);
            plutovg_canvas_fill(cv);
            break;
        }
        case ICON_MUSIC: {
            draw_squircle_bg(cv, s, 1.0f, 0.68f, 0.26f, 0.93f, 0.38f, 0.05f);
            plutovg_canvas_circle(cv, s * 0.5f, s * 0.52f, s * 0.29f);
            plutovg_canvas_set_rgb(cv, 0.15f, 0.10f, 0.20f);
            plutovg_canvas_fill(cv);
            plutovg_canvas_circle(cv, s * 0.5f, s * 0.52f, s * 0.20f);
            plutovg_canvas_set_rgb(cv, 1.0f, 0.84f, 0.32f);
            plutovg_canvas_set_line_width(cv, 2.2f);
            plutovg_canvas_stroke(cv);
            plutovg_canvas_circle(cv, s * 0.5f, s * 0.52f, s * 0.08f);
            plutovg_canvas_fill(cv);
            break;
        }
        case ICON_EDITOR: {
            draw_squircle_bg(cv, s, 0.99f, 0.99f, 1.0f, 0.89f, 0.91f, 0.95f);
            plutovg_canvas_round_rect(cv, s * 0.20f, s * 0.22f, s * 0.60f, s * 0.14f, 3.0f, 3.0f);
            plutovg_canvas_set_rgb(cv, 0.40f, 0.31f, 0.64f);
            plutovg_canvas_fill(cv);
            for (int i = 0; i < 3; i++) {
                float lw = (i == 2) ? s * 0.38f : s * 0.56f;
                plutovg_canvas_round_rect(cv, s * 0.22f, s * (0.46f + i * 0.12f), lw, 2.6f, 1.3f, 1.3f);
                plutovg_canvas_set_rgb(cv, 0.45f, 0.44f, 0.50f);
                plutovg_canvas_fill(cv);
            }
            break;
        }
        case ICON_APPCENTER: {
            draw_squircle_bg(cv, s, 0.00f, 0.62f, 0.55f, 0.00f, 0.42f, 0.37f);
            plutovg_canvas_move_to(cv, s * 0.36f, s * 0.28f);
            plutovg_canvas_line_to(cv, s * 0.72f, s * 0.50f);
            plutovg_canvas_line_to(cv, s * 0.36f, s * 0.72f);
            plutovg_canvas_close_path(cv);
            plutovg_canvas_set_rgb(cv, 0.96f, 1.0f, 0.99f);
            plutovg_canvas_fill(cv);
            break;
        }
        case ICON_SETTINGS: {
            draw_squircle_bg(cv, s, 0.36f, 0.39f, 0.46f, 0.22f, 0.24f, 0.30f);
            plutovg_path_t* gear = plutovg_path_create();
            plutovg_path_parse(gear, k_w3c_yaru_gear, -1);
            float pad = s * 0.18f;
            float inner = s - pad * 2.0f;
            plutovg_canvas_save(cv);
            plutovg_canvas_translate(cv, pad, pad);
            plutovg_canvas_scale(cv, inner / 16.0f, inner / 16.0f);
            plutovg_canvas_set_fill_rule(cv, PLUTOVG_FILL_RULE_EVEN_ODD);
            plutovg_canvas_set_rgb(cv, 0.96f, 0.97f, 0.99f);
            plutovg_canvas_fill_path(cv, gear);
            plutovg_canvas_restore(cv);
            plutovg_path_destroy(gear);
            break;
        }
        case ICON_TERMINAL: {
            draw_squircle_bg(cv, s, 0.18f, 0.15f, 0.24f, 0.10f, 0.08f, 0.14f);
            plutovg_canvas_set_rgb(cv, 0.82f, 0.74f, 1.0f);
            plutovg_canvas_set_line_width(cv, 2.6f);
            plutovg_canvas_set_line_cap(cv, PLUTOVG_LINE_CAP_ROUND);
            plutovg_canvas_set_line_join(cv, PLUTOVG_LINE_JOIN_ROUND);
            plutovg_canvas_move_to(cv, s * 0.26f, s * 0.35f);
            plutovg_canvas_line_to(cv, s * 0.44f, s * 0.50f);
            plutovg_canvas_line_to(cv, s * 0.26f, s * 0.65f);
            plutovg_canvas_stroke(cv);
            plutovg_canvas_move_to(cv, s * 0.50f, s * 0.65f);
            plutovg_canvas_line_to(cv, s * 0.74f, s * 0.65f);
            plutovg_canvas_stroke(cv);
            break;
        }
        case ICON_SYSMON:
        default: {
            draw_squircle_bg(cv, s, 0.11f, 0.25f, 0.21f, 0.06f, 0.15f, 0.13f);
            plutovg_canvas_set_rgb(cv, 0.26f, 0.92f, 0.62f);
            plutovg_canvas_set_line_width(cv, 2.4f);
            plutovg_canvas_set_line_cap(cv, PLUTOVG_LINE_CAP_ROUND);
            plutovg_canvas_set_line_join(cv, PLUTOVG_LINE_JOIN_ROUND);
            plutovg_canvas_move_to(cv, s * 0.18f, s * 0.55f);
            plutovg_canvas_line_to(cv, s * 0.36f, s * 0.55f);
            plutovg_canvas_line_to(cv, s * 0.46f, s * 0.28f);
            plutovg_canvas_line_to(cv, s * 0.57f, s * 0.72f);
            plutovg_canvas_line_to(cv, s * 0.66f, s * 0.50f);
            plutovg_canvas_line_to(cv, s * 0.82f, s * 0.50f);
            plutovg_canvas_stroke(cv);
            break;
        }
    }

    finalize_pluto_to_lvimg(surf, out_dsc, false);
    plutovg_canvas_destroy(cv);
    plutovg_surface_destroy(surf);
}

static void render_folder_pluto(lv_image_dsc_t* out_dsc, bool home_badge) {
    int sz = 44;
    plutovg_surface_t* surf = plutovg_surface_create(sz, sz);
    plutovg_canvas_t* cv = plutovg_canvas_create(surf);

    plutovg_canvas_round_rect(cv, 3, 5, 18, 10, 4, 4);
    plutovg_canvas_set_rgb(cv, 0.60f, 0.51f, 0.86f);
    plutovg_canvas_fill(cv);

    plutovg_gradient_stop_t stops[2] = {
        {0.0f, {0.92f, 0.87f, 1.0f, 1.0f}},
        {1.0f, {0.76f, 0.66f, 0.98f, 1.0f}}
    };
    plutovg_canvas_round_rect(cv, 2, 11, 40, 28, 7, 7);
    plutovg_canvas_set_linear_gradient(cv, 0, 11, 0, 39, PLUTOVG_SPREAD_METHOD_PAD, stops, 2, nullptr);
    plutovg_canvas_fill(cv);

    if (home_badge) {
        plutovg_canvas_set_rgb(cv, 0.31f, 0.22f, 0.55f);
        plutovg_canvas_set_line_width(cv, 2.0f);
        plutovg_canvas_set_line_cap(cv, PLUTOVG_LINE_CAP_ROUND);
        plutovg_canvas_set_line_join(cv, PLUTOVG_LINE_JOIN_ROUND);
        plutovg_canvas_move_to(cv, 15, 25);
        plutovg_canvas_line_to(cv, 22, 19);
        plutovg_canvas_line_to(cv, 29, 25);
        plutovg_canvas_stroke(cv);
        plutovg_canvas_round_rect(cv, 18, 25, 8, 7, 1.5f, 1.5f);
        plutovg_canvas_fill(cv);
    }

    finalize_pluto_to_lvimg(surf, out_dsc, false);
    plutovg_canvas_destroy(cv);
    plutovg_surface_destroy(surf);
}

static void render_cursor_pluto() {
    int sz = 28;
    plutovg_surface_t* surf = plutovg_surface_create(sz, sz);
    plutovg_canvas_t* cv = plutovg_canvas_create(surf);

    plutovg_path_t* arrow = plutovg_path_create();
    plutovg_path_move_to(arrow, 2.0f,  1.5f);
    plutovg_path_line_to(arrow, 2.0f,  20.5f);
    plutovg_path_line_to(arrow, 6.8f,  16.0f);
    plutovg_path_line_to(arrow, 9.8f,  23.0f);
    plutovg_path_line_to(arrow, 12.6f, 21.8f);
    plutovg_path_line_to(arrow, 9.6f,  14.8f);
    plutovg_path_line_to(arrow, 16.2f, 14.8f);
    plutovg_path_close(arrow);

    /* Drop shadow */
    plutovg_canvas_save(cv);
    plutovg_canvas_translate(cv, 1.2f, 1.6f);
    plutovg_canvas_set_rgba(cv, 0.0f, 0.0f, 0.0f, 0.35f);
    plutovg_canvas_fill_path(cv, arrow);
    plutovg_canvas_restore(cv);

    /* White anti-aliased border + dark slate core */
    plutovg_canvas_set_rgb(cv, 0.10f, 0.09f, 0.15f);
    plutovg_canvas_fill_path(cv, arrow);
    plutovg_canvas_set_rgb(cv, 1.0f, 1.0f, 1.0f);
    plutovg_canvas_set_line_width(cv, 1.8f);
    plutovg_canvas_set_line_join(cv, PLUTOVG_LINE_JOIN_ROUND);
    plutovg_canvas_stroke_path(cv, arrow);

    plutovg_path_destroy(arrow);
    finalize_pluto_to_lvimg(surf, &g_cursor_dsc, false);
    plutovg_canvas_destroy(cv);
    plutovg_surface_destroy(surf);
}

static void render_mini_browser_icons() {
    /* Tracking Protection Shield (18x18) */
    {
        plutovg_surface_t* s = plutovg_surface_create(18, 18);
        plutovg_canvas_t* cv = plutovg_canvas_create(s);
        plutovg_canvas_move_to(cv, 9, 1.5f);
        plutovg_canvas_line_to(cv, 15.5f, 4.2f);
        plutovg_canvas_line_to(cv, 14.8f, 10.2f);
        plutovg_canvas_quad_to(cv, 13.0f, 14.8f, 9.0f, 16.6f);
        plutovg_canvas_quad_to(cv, 5.0f, 14.8f, 3.2f, 10.2f);
        plutovg_canvas_line_to(cv, 2.5f, 4.2f);
        plutovg_canvas_close_path(cv);
        plutovg_gradient_stop_t st[2] = {
            {0.0f, {0.58f, 0.35f, 1.0f, 1.0f}},
            {1.0f, {0.89f, 0.08f, 0.53f, 1.0f}}
        };
        plutovg_canvas_set_linear_gradient(cv, 2, 2, 16, 16, PLUTOVG_SPREAD_METHOD_PAD, st, 2, nullptr);
        plutovg_canvas_fill(cv);
        finalize_pluto_to_lvimg(s, &g_shield_dsc, false);
        plutovg_canvas_destroy(cv);
        plutovg_surface_destroy(s);
    }

    /* HTTPS Padlock (16x16) */
    {
        plutovg_surface_t* s = plutovg_surface_create(16, 16);
        plutovg_canvas_t* cv = plutovg_canvas_create(s);
        plutovg_canvas_set_rgb(cv, 0.18f, 0.63f, 0.26f);
        plutovg_canvas_set_line_width(cv, 1.8f);
        plutovg_canvas_arc(cv, 8.0f, 6.5f, 3.4f, 3.14159f, 6.28318f, false);
        plutovg_canvas_stroke(cv);
        plutovg_canvas_round_rect(cv, 3.2f, 6.8f, 9.6f, 7.4f, 2.0f, 2.0f);
        plutovg_canvas_fill(cv);
        finalize_pluto_to_lvimg(s, &g_lock_dsc, false);
        plutovg_canvas_destroy(cv);
        plutovg_surface_destroy(s);
    }

    /* Bookmark Star (18x18: [0]=outline, [1]=filled gold) */
    for (int f = 0; f < 2; f++) {
        plutovg_surface_t* s = plutovg_surface_create(18, 18);
        plutovg_canvas_t* cv = plutovg_canvas_create(s);
        for (int i = 0; i < 10; i++) {
            float r = (i & 1) ? 3.2f : 7.6f;
            float ang = -1.570796f + (float)i * 0.6283185f;
            float px = 9.0f + __builtin_cosf(ang) * r;
            float py = 9.3f + __builtin_sinf(ang) * r;
            if (i == 0) plutovg_canvas_move_to(cv, px, py);
            else        plutovg_canvas_line_to(cv, px, py);
        }
        plutovg_canvas_close_path(cv);
        if (f == 1) {
            plutovg_canvas_set_rgb(cv, 1.0f, 0.68f, 0.0f);
            plutovg_canvas_fill(cv);
        } else {
            plutovg_canvas_set_rgb(cv, 0.48f, 0.48f, 0.55f);
            plutovg_canvas_set_line_width(cv, 1.5f);
            plutovg_canvas_set_line_join(cv, PLUTOVG_LINE_JOIN_ROUND);
            plutovg_canvas_stroke(cv);
        }
        finalize_pluto_to_lvimg(s, &g_star_dsc[f], false);
        plutovg_canvas_destroy(cv);
        plutovg_surface_destroy(s);
    }
}

static float wallpaper_channel(uint32_t rgb, unsigned int shift) {
    return (float)((rgb >> shift) & 0xFFU) / 255.0f;
}

static void fill_wallpaper_glow(plutovg_canvas_t* cv, float w, float h,
                                float cx, float cy, float rx, float ry,
                                uint32_t rgb, float opacity) {
    float r = wallpaper_channel(rgb, 16);
    float g = wallpaper_channel(rgb, 8);
    float b = wallpaper_channel(rgb, 0);
    plutovg_gradient_stop_t stops[2] = {
        {0.0f, {r, g, b, opacity}},
        {1.0f, {r, g, b, 0.0f}}
    };

    /* Map a unit circle to an ellipse in screen coordinates. */
    plutovg_matrix_t ellipse;
    plutovg_matrix_init(&ellipse, rx, 0.0f, 0.0f, ry, cx, cy);
    plutovg_canvas_rect(cv, 0.0f, 0.0f, w, h);
    plutovg_canvas_set_radial_gradient(cv, 0.0f, 0.0f, 1.0f,
                                       0.0f, 0.0f, 0.0f,
                                       PLUTOVG_SPREAD_METHOD_PAD,
                                       stops, 2, &ellipse);
    plutovg_canvas_fill(cv);
}

void rebuild_wallpaper(int scr_w, int scr_h, int wp_idx, bool dark_mode) {
    if (!g_wallpaper_buf) {
        g_wallpaper_buf = (uint32_t*)kmalloc((size_t)(scr_w * scr_h) * 4U);
    }
    plutovg_surface_t* surf = plutovg_surface_create_for_data(
        (unsigned char*)g_wallpaper_buf, scr_w, scr_h, scr_w * 4);
    plutovg_canvas_t* cv = plutovg_canvas_create(surf);

    float w = (float)scr_w;
    float h = (float)scr_h;

    /* Match the desktop's rose, violet and blue C_OS Prism palette family. */
    struct WpPalette {
        uint32_t base_start;
        uint32_t base_end;
        uint32_t center_glow;
        uint32_t lower_left_glow;
        uint32_t upper_right_glow;
        uint32_t highlight;
    };
    static const WpPalette light_palettes[5] = {
        {0xEE9EBFU, 0x3F9DA8U, 0xC478AAU, 0x557F99U, 0xF3BFD3U, 0xFFF3F5U}, /* C_OS Prism */
        {0xF19ABFU, 0x9F7DAAU, 0xCE78A6U, 0x8F5B85U, 0xF5B2D0U, 0xFFF3F5U}, /* Pink Orbit */
        {0xD990CFU, 0x558BA2U, 0xA77CBDU, 0x526F94U, 0xEAB3E0U, 0xF4E7F2U}, /* Violet Lift */
        {0xD8A2F0U, 0x63889BU, 0xA978E5U, 0x527A91U, 0xF7B6DAU, 0xE7E0FFU}, /* C_OS Orbit */
        {0xF6B6CDU, 0x7D9B9EU, 0xD07692U, 0x547C7CU, 0xFFBCD2U, 0xFFF2F2U}  /* C_OS Nightpaws */
    };
    static const WpPalette dark_palettes[5] = {
        {0x7F2947U, 0x1E6F78U, 0x9A3F67U, 0x2D555AU, 0xA0436DU, 0xFF8CBEU}, /* C_OS Prism */
        {0x8A2F55U, 0x4C384FU, 0x9A4A70U, 0x452F46U, 0xB64C76U, 0xFF8CBEU}, /* Pink Orbit */
        {0x65386AU, 0x2E6677U, 0x775084U, 0x354B66U, 0x904D83U, 0xD5C5FFU}, /* Violet Lift */
        {0x693C70U, 0x2D5875U, 0x754573U, 0x2B415FU, 0xB35488U, 0xF7A7D0U}, /* C_OS Orbit */
        {0x8E3449U, 0x23747AU, 0x9A3C58U, 0x225457U, 0xC64C74U, 0x7FF0F0U}  /* C_OS Nightpaws */
    };
    const int palette_index = (wp_idx >= 0 && wp_idx < 5) ? wp_idx : 0;
    const WpPalette& p = dark_mode ? dark_palettes[palette_index]
                                   : light_palettes[palette_index];

    /* CSS-like 160-degree base gradient, with the dark end reached at 85%. */
    const float dir_x = 0.34202014f; /* sin(20 degrees) */
    const float dir_y = 0.93969262f; /* cos(20 degrees) */
    float line_span = dir_x * w + dir_y * h;
    float half_span = line_span * 0.5f;
    float mid_x = w * 0.5f;
    float mid_y = h * 0.5f;
    plutovg_gradient_stop_t bg_stops[2] = {
        {0.0f, {wallpaper_channel(p.base_start, 16), wallpaper_channel(p.base_start, 8),
                wallpaper_channel(p.base_start, 0), 1.0f}},
        {0.85f, {wallpaper_channel(p.base_end, 16), wallpaper_channel(p.base_end, 8),
                 wallpaper_channel(p.base_end, 0), 1.0f}}
    };
    plutovg_canvas_rect(cv, 0.0f, 0.0f, w, h);
    plutovg_canvas_set_linear_gradient(cv,
                                       mid_x - dir_x * half_span, mid_y - dir_y * half_span,
                                       mid_x + dir_x * half_span, mid_y + dir_y * half_span,
                                       PLUTOVG_SPREAD_METHOD_PAD, bg_stops, 2, nullptr);
    plutovg_canvas_fill(cv);

    /* Soft radial fields add depth without changing the desktop's C_OS palette. */
    float glow_opacity = dark_mode ? 0.56f : 0.60f;
    fill_wallpaper_glow(cv, w, h, w * 0.80f, h * 0.26f,
                        w * 0.42f * 0.60f, h * 0.42f * 0.60f,
                        p.upper_right_glow, glow_opacity);
    fill_wallpaper_glow(cv, w, h, w * 0.24f, h * 0.74f,
                        w * 0.38f * 0.62f, h * 0.38f * 0.62f,
                        p.lower_left_glow, glow_opacity);
    fill_wallpaper_glow(cv, w, h, w * 0.50f, h * 0.42f,
                        w * 0.55f * 0.62f, h * 0.45f * 0.62f,
                        p.center_glow, glow_opacity);

    /* A restrained rose-lavender halo keeps the variants visually related. */
    float far_x = w * 0.50f;
    float far_y = h * 0.55f;
    float highlight_radius = sqrtf(far_x * far_x + far_y * far_y) * 0.55f;
    float highlight_opacity = dark_mode ? 0.10f : 0.14f;
    fill_wallpaper_glow(cv, w, h, w * 0.50f, h * 0.45f,
                        highlight_radius, highlight_radius,
                        p.highlight, highlight_opacity);

    plutovg_canvas_destroy(cv);
    plutovg_surface_destroy(surf);

    memset(&g_wallpaper_dsc, 0, sizeof(g_wallpaper_dsc));
    g_wallpaper_dsc.header.magic  = LV_IMAGE_HEADER_MAGIC;
    g_wallpaper_dsc.header.cf     = LV_COLOR_FORMAT_XRGB8888;
    g_wallpaper_dsc.header.w      = scr_w;
    g_wallpaper_dsc.header.h      = scr_h;
    g_wallpaper_dsc.header.stride = scr_w * 4;
    g_wallpaper_dsc.data_size     = (uint32_t)(scr_w * scr_h * 4);
    g_wallpaper_dsc.data          = (const uint8_t*)g_wallpaper_buf;
}


void init_assets(int scr_w, int scr_h) {
    render_cursor_pluto();
    render_android_pluto(&g_android_96_dsc, 96, false);

    if (!decode_png_to_dsc(&g_start_icon_dsc, cos_asset_c_os_logo_24_start,
                           cos_asset_c_os_logo_24_end, 24, 24, false))
        render_c_os_mark(&g_start_icon_dsc, 24);
    if (!decode_png_to_dsc(&g_ff_76_dsc, cos_asset_browser_icon_76_start,
                           cos_asset_browser_icon_76_end, 76, 76, false))
        render_firefox_pluto(&g_ff_76_dsc, 76, false);
    if (!decode_png_to_dsc(&g_ff_24_dsc, cos_asset_browser_icon_24_start,
                           cos_asset_browser_icon_24_end, 24, 24, false))
        render_firefox_pluto(&g_ff_24_dsc, 24, false);
    if (!decode_png_to_dsc(&g_ff_18_dsc, cos_asset_browser_icon_18_start,
                           cos_asset_browser_icon_18_end, 18, 18, false))
        render_firefox_pluto(&g_ff_18_dsc, 18, false);

    /* Original C_OS orbit mark; other app icons retain raster assets with PlutoVG fallbacks. */
    render_c_os_mark(&g_app_icons[ICON_SHOWCASE], 40);
    if (!decode_png_to_dsc(&g_app_icons[ICON_BROWSER], cos_asset_browser_icon_start,
                           cos_asset_browser_icon_end, 40, 40, false))
        render_app_icon_pluto(&g_app_icons[ICON_BROWSER], ICON_BROWSER, 40);
    if (!decode_png_to_dsc(&g_app_icons[ICON_FILES], cos_asset_files_icon_start,
                           cos_asset_files_icon_end, 40, 40, false))
        render_app_icon_pluto(&g_app_icons[ICON_FILES], ICON_FILES, 40);
    if (!decode_png_to_dsc(&g_app_icons[ICON_MUSIC], cos_asset_music_icon_start,
                           cos_asset_music_icon_end, 40, 40, false))
        render_app_icon_pluto(&g_app_icons[ICON_MUSIC], ICON_MUSIC, 40);
    if (!decode_png_to_dsc(&g_app_icons[ICON_EDITOR], cos_asset_editor_icon_start,
                           cos_asset_editor_icon_end, 40, 40, false))
        render_app_icon_pluto(&g_app_icons[ICON_EDITOR], ICON_EDITOR, 40);
    if (!decode_png_to_dsc(&g_app_icons[ICON_APPCENTER], cos_asset_app_center_icon_start,
                           cos_asset_app_center_icon_end, 40, 40, false))
        render_app_icon_pluto(&g_app_icons[ICON_APPCENTER], ICON_APPCENTER, 40);
    if (!decode_png_to_dsc(&g_app_icons[ICON_SETTINGS], cos_asset_settings_icon_start,
                           cos_asset_settings_icon_end, 40, 40, false))
        render_app_icon_pluto(&g_app_icons[ICON_SETTINGS], ICON_SETTINGS, 40);
    if (!decode_png_to_dsc(&g_app_icons[ICON_TERMINAL], cos_asset_terminal_icon_start,
                           cos_asset_terminal_icon_end, 40, 40, false))
        render_app_icon_pluto(&g_app_icons[ICON_TERMINAL], ICON_TERMINAL, 40);
    if (!decode_png_to_dsc(&g_app_icons[ICON_SYSMON], cos_asset_monitor_icon_start,
                           cos_asset_monitor_icon_end, 40, 40, false))
        render_app_icon_pluto(&g_app_icons[ICON_SYSMON], ICON_SYSMON, 40);

    render_folder_pluto(&g_folder_dsc[0], false);
    render_folder_pluto(&g_folder_dsc[1], true);
    render_mini_browser_icons();
    rebuild_wallpaper(scr_w, scr_h, g_theme.wallpaper_idx, g_theme.dark_mode);
}

const lv_image_dsc_t* wallpaper_img()             { return &g_wallpaper_dsc; }
const lv_image_dsc_t* start_icon_24()             { return &g_start_icon_dsc; }
const lv_image_dsc_t* cursor_img()                { return &g_cursor_dsc; }
const lv_image_dsc_t* android_splash_96()         { return &g_android_96_dsc; }
const lv_image_dsc_t* firefox_logo_76()           { return &g_ff_76_dsc; }
const lv_image_dsc_t* firefox_logo_24()           { return &g_ff_24_dsc; }
const lv_image_dsc_t* firefox_logo_18()           { return &g_ff_18_dsc; }
const lv_image_dsc_t* app_icon_40(AppIconId id)   { return &g_app_icons[(int)id % 9]; }
const lv_image_dsc_t* folder_icon_44(bool home)   { return &g_folder_dsc[home ? 1 : 0]; }
const lv_image_dsc_t* shield_18()                 { return &g_shield_dsc; }
const lv_image_dsc_t* lock_16()                   { return &g_lock_dsc; }
const lv_image_dsc_t* star_18(bool filled)        { return &g_star_dsc[filled ? 1 : 0]; }

} // namespace cos_svg
