#include "cos_lvgl.hpp"
#include "desktop.hpp"
#include "vbe.h"
#include "pit.h"
#include "mouse.h"
#include "keyboard.h"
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

namespace cos_lvgl {

static bool          g_inited    = false;
static int           g_scr_w     = 1920;
static int           g_scr_h     = 1080;
static lv_display_t* g_disp      = nullptr;
static bool          g_direct_lfb = false;
static lv_indev_t*   g_mouse_dev = nullptr;
static lv_indev_t*   g_kbd_dev   = nullptr;
static lv_group_t*   g_kbd_group = nullptr;
static lv_obj_t*     g_cursor_obj = nullptr;
static Fonts         g_fonts     = {};
static int32_t       g_pending_wheel = 0;

/* 1000 Hz PIT hardware tick source for LVGL */
static uint32_t tick_get_cb(void) {
    return pit_get_ticks();
}

/* Bare-metal VBE/BGA Linear Framebuffer flush callback */
static void disp_flush_cb(lv_display_t* disp, const lv_area_t* area, uint8_t* px_map) {
    const vbe_mode_t* mode = vbe_get_mode();
    if (g_direct_lfb || !mode || !mode->fb_ptr || !area || !px_map) {
        /* Direct mode has already drawn the invalidated rectangle into the LFB. */
        lv_display_flush_ready(disp);
        return;
    }

    int32_t x1 = area->x1;
    int32_t y1 = area->y1;
    int32_t x2 = area->x2;
    int32_t y2 = area->y2;

    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;
    if (x2 >= (int32_t)mode->width)  x2 = (int32_t)mode->width - 1;
    if (y2 >= (int32_t)mode->height) y2 = (int32_t)mode->height - 1;

    int32_t w = x2 - x1 + 1;
    int32_t h = y2 - y1 + 1;
    int32_t src_stride_px = area->x2 - area->x1 + 1;
    int32_t src_off_x     = x1 - area->x1;
    int32_t src_off_y     = y1 - area->y1;

    if (w > 0 && h > 0) {
        uint8_t* dst_base = (uint8_t*)mode->fb_ptr;
        const uint32_t* src32 = (const uint32_t*)px_map;

        if (mode->bpp == 32) {
            for (int32_t r = 0; r < h; r++) {
                uint32_t* dst_row = (uint32_t*)(dst_base + (uint32_t)(y1 + r) * mode->pitch) + x1;
                const uint32_t* s_row = src32 + (src_off_y + r) * src_stride_px + src_off_x;
                asm_memcpy32(dst_row, s_row, (uint32_t)w);
            }
        } else if (mode->bpp == 24) {
            for (int32_t r = 0; r < h; r++) {
                uint8_t* dst = dst_base + (uint32_t)(y1 + r) * mode->pitch + x1 * 3;
                const uint32_t* s_row = src32 + (src_off_y + r) * src_stride_px + src_off_x;
                for (int32_t c = 0; c < w; c++) {
                    uint32_t p = s_row[c];
                    dst[0] = (uint8_t)(p & 0xFFU);
                    dst[1] = (uint8_t)((p >> 8) & 0xFFU);
                    dst[2] = (uint8_t)((p >> 16) & 0xFFU);
                    dst += 3;
                }
            }
        }
    }

    lv_display_flush_ready(disp);
}

/* PS/2 Mouse pointer callback */
static void mouse_read_cb(lv_indev_t* indev, lv_indev_data_t* data) {
    (void)indev;
    mouse_state_t ms;
    mouse_get_state(&ms);

    data->point.x = ms.x;
    data->point.y = ms.y;
    data->state   = (ms.buttons & MOUSE_LEFT) ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;

    if (ms.scroll_delta != 0) {
        g_pending_wheel += ms.scroll_delta;
    }
}

/* PS/2 Keyboard keypad callback */
static uint32_t g_last_lv_key = 0;
static lv_indev_state_t g_last_key_state = LV_INDEV_STATE_RELEASED;

static void keyboard_read_cb(lv_indev_t* indev, lv_indev_data_t* data) {
    (void)indev;
    key_event_t ev;
    if (keyboard_poll(&ev)) {
        if (ev.pressed && ev.ctrl && ev.alt && (ev.ascii == 't' || ev.ascii == 'T')) {
            cos_desktop::open_or_focus_app(ICON_TERMINAL);
            data->state = LV_INDEV_STATE_RELEASED;
            return;
        }

        uint32_t k = 0;
        if (ev.key == KEY_UP)          k = LV_KEY_UP;
        else if (ev.key == KEY_DOWN)   k = LV_KEY_DOWN;
        else if (ev.key == KEY_LEFT)   k = LV_KEY_LEFT;
        else if (ev.key == KEY_RIGHT)  k = LV_KEY_RIGHT;
        else if (ev.key == KEY_HOME)   k = LV_KEY_HOME;
        else if (ev.key == KEY_END)    k = LV_KEY_END;
        else if (ev.key == KEY_DELETE) k = LV_KEY_DEL;
        else if (ev.ascii == '\b')     k = LV_KEY_BACKSPACE;
        else if (ev.ascii == '\n' || ev.ascii == '\r') k = LV_KEY_ENTER;
        else if (ev.ascii == '\t')     k = LV_KEY_NEXT;
        else if (ev.ascii == 27)       k = LV_KEY_ESC;
        else if ((uint8_t)ev.ascii >= 32 && (uint8_t)ev.ascii < 127) {
            k = (uint32_t)(uint8_t)ev.ascii;
        }

        if (k != 0) {
            g_last_lv_key    = k;
            g_last_key_state = ev.pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
        }
        data->continue_reading = true;
    } else {
        data->continue_reading = false;
    }

    data->key   = g_last_lv_key;
    data->state = g_last_key_state;
}

void init_hal(int scr_w, int scr_h) {
    if (g_inited) {
        /* The system layer belongs to the display, not the active screen. */
        return;
    }

    g_scr_w = scr_w;
    g_scr_h = scr_h;

    lv_init();
    lv_tick_set_cb(tick_get_cb);

    /*
     * Render directly into the linear framebuffer when its memory-mapped address
     * is available. LVGL still invalidates and redraws only dirty rectangles, so
     * this removes the large strip buffer and the per-pixel flush copy. Keep the
     * partial-buffer path as a safe fallback for non-LFB boot modes.
     */
    g_disp = lv_display_create(scr_w, scr_h);
    lv_display_set_color_format(g_disp, LV_COLOR_FORMAT_XRGB8888);
    uint32_t stride = lv_draw_buf_width_to_stride((uint32_t)scr_w, LV_COLOR_FORMAT_XRGB8888);
    const vbe_mode_t* mode = vbe_get_mode();
    uint64_t framebuffer_bytes = mode ? (uint64_t)mode->pitch * mode->height : 0;
    uint32_t buf_bytes = (uint32_t)scr_w * 180U * 4U;
    if (mode && mode->fb_ptr && mode->bpp == 32 &&
        mode->width == (uint32_t)scr_w && mode->height == (uint32_t)scr_h &&
        mode->pitch >= stride && framebuffer_bytes <= 0xFFFFFFFFULL) {
        lv_display_set_buffers_with_stride(g_disp, mode->fb_ptr, nullptr,
                                           (uint32_t)framebuffer_bytes, mode->pitch,
                                           LV_DISPLAY_RENDER_MODE_DIRECT);
        g_direct_lfb = true;
    } else {
        void* buf1 = kmalloc(buf_bytes);
        if (!buf1) return;
        lv_display_set_buffers(g_disp, buf1, nullptr, buf_bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
        g_direct_lfb = false;
    }
    lv_display_set_flush_cb(g_disp, disp_flush_cb);

    /* Load Ubuntu TrueType (.ttf) Vector Fonts via LVGL TinyTTF (stb_truetype) */
    size_t reg_sz  = (size_t)(font_ubuntu_regular_end - font_ubuntu_regular_start);
    size_t med_sz  = (size_t)(font_ubuntu_medium_end  - font_ubuntu_medium_start);
    size_t mono_sz = (size_t)(font_ubuntu_mono_end    - font_ubuntu_mono_start);

    g_fonts.reg_12  = lv_tiny_ttf_create_data(font_ubuntu_regular_start, reg_sz,  13);
    g_fonts.reg_14  = lv_tiny_ttf_create_data(font_ubuntu_regular_start, reg_sz,  15);
    g_fonts.reg_15  = lv_tiny_ttf_create_data(font_ubuntu_regular_start, reg_sz,  16);
    g_fonts.med_13  = lv_tiny_ttf_create_data(font_ubuntu_medium_start,  med_sz,  14);
    g_fonts.med_15  = lv_tiny_ttf_create_data(font_ubuntu_medium_start,  med_sz,  16);
    g_fonts.med_18  = lv_tiny_ttf_create_data(font_ubuntu_medium_start,  med_sz,  19);
    g_fonts.med_22  = lv_tiny_ttf_create_data(font_ubuntu_medium_start,  med_sz,  23);
    g_fonts.med_28  = lv_tiny_ttf_create_data(font_ubuntu_medium_start,  med_sz,  30);
    g_fonts.med_34  = lv_tiny_ttf_create_data(font_ubuntu_medium_start,  med_sz,  36);
    g_fonts.mono_14 = lv_tiny_ttf_create_data(font_ubuntu_mono_start,    mono_sz, 15);

    /* Preserve LVGL's Font Awesome symbols when an Ubuntu face lacks a codepoint. */
    lv_font_t* tiny_fonts[] = {
        g_fonts.reg_12, g_fonts.reg_14, g_fonts.reg_15,
        g_fonts.med_13, g_fonts.med_15, g_fonts.med_18,
        g_fonts.med_22, g_fonts.med_28, g_fonts.med_34,
        g_fonts.mono_14
    };
    for (uint32_t i = 0; i < sizeof(tiny_fonts) / sizeof(tiny_fonts[0]); i++) {
        if (tiny_fonts[i]) tiny_fonts[i]->fallback = &lv_font_montserrat_14;
    }

    /* Load embedded generated artwork plus the remaining compact PlutoVG system glyphs. */
    cos_svg::init_assets(scr_w, scr_h);

    /* Register PS/2 Mouse Input Device + PlutoVG Vector Cursor on lv_layer_sys() */
    g_mouse_dev = lv_indev_create();
    lv_indev_set_type(g_mouse_dev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(g_mouse_dev, mouse_read_cb);

    g_cursor_obj = lv_image_create(lv_layer_sys());
    lv_image_set_src(g_cursor_obj, cos_svg::cursor_img());
    lv_obj_remove_flag(g_cursor_obj, LV_OBJ_FLAG_CLICKABLE);
    lv_indev_set_cursor(g_mouse_dev, g_cursor_obj);

    /* Register PS/2 Keyboard Input Device + Focus Group */
    g_kbd_group = lv_group_create();
    lv_group_set_default(g_kbd_group);

    g_kbd_dev = lv_indev_create();
    lv_indev_set_type(g_kbd_dev, LV_INDEV_TYPE_KEYPAD);
    lv_indev_set_read_cb(g_kbd_dev, keyboard_read_cb);
    lv_indev_set_group(g_kbd_dev, g_kbd_group);

    g_inited = true;
}

static lv_obj_t* find_scrollable_at(lv_obj_t* obj, int32_t x, int32_t y) {
    if (!obj || lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) return nullptr;
    lv_area_t coords;
    lv_obj_get_coords(obj, &coords);
    if (x < coords.x1 || x > coords.x2 || y < coords.y1 || y > coords.y2) return nullptr;

    int32_t cnt = (int32_t)lv_obj_get_child_count(obj);
    for (int32_t i = cnt - 1; i >= 0; i--) {
        lv_obj_t* ch = lv_obj_get_child(obj, i);
        lv_obj_t* hit = find_scrollable_at(ch, x, y);
        if (hit) return hit;
    }
    if (lv_obj_has_flag(obj, LV_OBJ_FLAG_SCROLLABLE)) {
        if (lv_obj_get_scroll_top(obj) > 0 || lv_obj_get_scroll_bottom(obj) > 0) {
            return obj;
        }
    }
    return nullptr;
}

void poll_scroll_wheel() {
    if (g_pending_wheel == 0) return;
    int32_t delta = g_pending_wheel;
    g_pending_wheel = 0;

    mouse_state_t ms;
    mouse_get_state(&ms);
    lv_obj_t* target = find_scrollable_at(lv_screen_active(), ms.x, ms.y);
    if (target) {
        lv_obj_scroll_by_bounded(target, 0, delta * 36, LV_ANIM_OFF);
    }
}

void focus_textarea(lv_obj_t* ta) {
    if (!ta || !g_kbd_group) return;
    if (!lv_obj_get_group(ta)) {
        lv_group_add_obj(g_kbd_group, ta);
    }
    lv_group_focus_obj(ta);
}

int           screen_w()    { return g_scr_w; }
int           screen_h()    { return g_scr_h; }
lv_display_t* display()     { return g_disp; }
lv_indev_t*   mouse_indev() { return g_mouse_dev; }
lv_indev_t*   kbd_indev()   { return g_kbd_dev; }
lv_group_t*   kbd_group()   { return g_kbd_group; }
const Fonts&  fonts()       { return g_fonts; }

} // namespace cos_lvgl
