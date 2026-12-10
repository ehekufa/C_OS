#include "vbe.h"
#include "multiboot.h"
#include "pci.h"
#include "io.h"
#include "string.h"

#define VBE_DISPI_IOPORT_INDEX 0x01CE
#define VBE_DISPI_IOPORT_DATA  0x01CF

#define VBE_DISPI_INDEX_ID          0x0
#define VBE_DISPI_INDEX_XRES        0x1
#define VBE_DISPI_INDEX_YRES        0x2
#define VBE_DISPI_INDEX_BPP         0x3
#define VBE_DISPI_INDEX_ENABLE      0x4
#define VBE_DISPI_INDEX_BANK        0x5
#define VBE_DISPI_INDEX_VIRT_WIDTH  0x6
#define VBE_DISPI_INDEX_VIRT_HEIGHT 0x7
#define VBE_DISPI_INDEX_X_OFFSET    0x8
#define VBE_DISPI_INDEX_Y_OFFSET    0x9

#define VBE_DISPI_DISABLED    0x00
#define VBE_DISPI_ENABLED     0x01
#define VBE_DISPI_LFB_ENABLED 0x40

static vbe_mode_t g_vbe;

static void bga_write(uint16_t idx, uint16_t val) {
    outw(VBE_DISPI_IOPORT_INDEX, idx);
    outw(VBE_DISPI_IOPORT_DATA,  val);
}

static uint16_t bga_read(uint16_t idx) {
    outw(VBE_DISPI_IOPORT_INDEX, idx);
    return inw(VBE_DISPI_IOPORT_DATA);
}

static bool bga_try_init(uint16_t width, uint16_t height, uint32_t hint_fb_phys) {
    uint16_t id = bga_read(VBE_DISPI_INDEX_ID);
    if (id < 0xB0C0 || id > 0xB0CF) {
        bga_write(VBE_DISPI_INDEX_ID, 0xB0C4);
        id = bga_read(VBE_DISPI_INDEX_ID);
        if (id < 0xB0C0 || id > 0xB0CF) {
            return false;
        }
    }

    uint32_t fb_phys = (hint_fb_phys >= 0x10000000U) ? hint_fb_phys : 0xE0000000U;
    int count = pci_get_device_count();
    for (int i = 0; i < count; i++) {
        const pci_device_t* d = pci_get_device(i);
        if (d && (d->class_code == 0x03 ||
                  (d->vendor_id == 0x1234 && d->device_id == 0x1111) ||
                  (d->vendor_id == 0x80EE && d->device_id == 0xBEEF))) {
            uint32_t bar = d->bar0 & 0xFFFFFFF0U;
            if (bar < 0x10000000U) bar = 0xE0000000U;
            fb_phys = bar;
            pci_config_write32(d->bus, d->slot, d->func, 0x10, bar);
            uint32_t cmd = pci_config_read32(d->bus, d->slot, d->func, 0x04);
            pci_config_write32(d->bus, d->slot, d->func, 0x04, cmd | 0x07);
            break;
        }
    }

    bga_write(VBE_DISPI_INDEX_ENABLE, VBE_DISPI_DISABLED);
    bga_write(VBE_DISPI_INDEX_XRES, width);
    bga_write(VBE_DISPI_INDEX_YRES, height);
    bga_write(VBE_DISPI_INDEX_BPP, 32);
    bga_write(VBE_DISPI_INDEX_VIRT_WIDTH, width);
    bga_write(VBE_DISPI_INDEX_VIRT_HEIGHT, height);
    bga_write(VBE_DISPI_INDEX_X_OFFSET, 0);
    bga_write(VBE_DISPI_INDEX_Y_OFFSET, 0);
    bga_write(VBE_DISPI_INDEX_ENABLE, VBE_DISPI_ENABLED | VBE_DISPI_LFB_ENABLED);

    /* Verify hardware accepted exact requested dimensions */
    if (bga_read(VBE_DISPI_INDEX_XRES) != width || bga_read(VBE_DISPI_INDEX_YRES) != height) {
        return false;
    }

    g_vbe.phys_addr = fb_phys;
    g_vbe.fb_ptr    = (uint32_t*)(uintptr_t)fb_phys;
    g_vbe.width     = width;
    g_vbe.height    = height;
    g_vbe.pitch     = (uint32_t)width * 4U;
    g_vbe.bpp       = 32;
    g_vbe.is_bgr    = true;
    return true;
}

bool vbe_init(uint32_t mb_magic, uint32_t mb_addr) {
    memset(&g_vbe, 0, sizeof(g_vbe));

    bool has_mb_fb = false;
    vbe_mode_t mb_mode;
    memset(&mb_mode, 0, sizeof(mb_mode));

    /* 1. Inspect Multiboot 1 framebuffer info */
    if (mb_magic == MULTIBOOT1_BOOTLOADER_MAGIC && mb_addr != 0) {
        const multiboot1_info_t* mbi = (const multiboot1_info_t*)(uintptr_t)mb_addr;
        if ((mbi->flags & (1U << 12)) &&
            mbi->framebuffer_type == 1 &&
            mbi->framebuffer_bpp >= 24 &&
            mbi->framebuffer_addr != 0 &&
            mbi->framebuffer_width >= 640) {
            mb_mode.phys_addr = (uint32_t)mbi->framebuffer_addr;
            mb_mode.fb_ptr    = (uint32_t*)(uintptr_t)mb_mode.phys_addr;
            mb_mode.width     = mbi->framebuffer_width;
            mb_mode.height    = mbi->framebuffer_height;
            mb_mode.pitch     = mbi->framebuffer_pitch;
            mb_mode.bpp       = mbi->framebuffer_bpp;
            mb_mode.is_bgr    = true;
            has_mb_fb         = true;
        }
    }

    /* 2. Inspect Multiboot 2 framebuffer tag */
    if (mb_magic == MULTIBOOT2_BOOTLOADER_MAGIC && mb_addr != 0) {
        const uint8_t* ptr = (const uint8_t*)(uintptr_t)(mb_addr + 8);
        uint32_t total_size = *(const uint32_t*)(uintptr_t)mb_addr;
        const uint8_t* end = (const uint8_t*)(uintptr_t)(mb_addr + total_size);

        while (ptr + sizeof(mb2_tag_t) <= end) {
            const mb2_tag_t* tag = (const mb2_tag_t*)ptr;
            if (tag->type == 0) break;
            if (tag->type == 8) {
                const mb2_tag_framebuffer_t* fb = (const mb2_tag_framebuffer_t*)ptr;
                if (fb->framebuffer_type == 1 &&
                    fb->framebuffer_bpp >= 24 &&
                    fb->framebuffer_addr != 0 &&
                    fb->framebuffer_width >= 640) {
                    mb_mode.phys_addr = (uint32_t)fb->framebuffer_addr;
                    mb_mode.fb_ptr    = (uint32_t*)(uintptr_t)mb_mode.phys_addr;
                    mb_mode.width     = fb->framebuffer_width;
                    mb_mode.height    = fb->framebuffer_height;
                    mb_mode.pitch     = fb->framebuffer_pitch;
                    mb_mode.bpp       = fb->framebuffer_bpp;
                    mb_mode.is_bgr    = true;
                    has_mb_fb         = true;
                    break;
                }
            }
            uint32_t step = (tag->size + 7U) & ~7U;
            if (step == 0) break;
            ptr += step;
        }
    }

    /* Keep a usable GRUB-provided mode instead of forcing an expensive larger framebuffer. */
    if (has_mb_fb && mb_mode.width >= 1024 && mb_mode.height >= 600 && mb_mode.bpp == 32) {
        g_vbe = mb_mode;
        return true;
    }

    /*
     * 3. Prefer a 1024x600 Bochs/QEMU/VirtualBox BGA mode to reduce software
     *    raster work on emulated CPUs; use larger modes only as compatibility fallbacks.
     */
    uint32_t hint_phys = has_mb_fb ? mb_mode.phys_addr : 0;
    if (bga_try_init(1024, 600, hint_phys)) return true;
    if (bga_try_init(1024, 768, hint_phys)) return true;
    if (bga_try_init(1280, 720, hint_phys)) return true;

    /* 4. Fallback to whatever VESA/GOP mode GRUB provided */
    if (has_mb_fb) {
        g_vbe = mb_mode;
        return true;
    }

    return false;
}

const vbe_mode_t* vbe_get_mode(void) {
    return &g_vbe;
}

void vbe_blit_rect(const uint32_t* src_buf, int src_w, int x, int y, int w, int h) {
    if (!g_vbe.fb_ptr || !src_buf) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > (int)g_vbe.width)  w = (int)g_vbe.width - x;
    if (y + h > (int)g_vbe.height) h = (int)g_vbe.height - y;
    if (w <= 0 || h <= 0) return;

    uint8_t* dst_base = (uint8_t*)g_vbe.fb_ptr;
    if (g_vbe.bpp == 32) {
        for (int row = 0; row < h; row++) {
            uint32_t* dst_row = (uint32_t*)(dst_base + (uint32_t)(y + row) * g_vbe.pitch) + x;
            const uint32_t* src_row = src_buf + (y + row) * src_w + x;
            asm_memcpy32(dst_row, src_row, (uint32_t)w);
        }
    } else if (g_vbe.bpp == 24) {
        for (int row = 0; row < h; row++) {
            uint8_t* dst = dst_base + (uint32_t)(y + row) * g_vbe.pitch + x * 3;
            const uint32_t* src = src_buf + (y + row) * src_w + x;
            for (int col = 0; col < w; col++) {
                uint32_t px = src[col];
                dst[0] = (uint8_t)(px & 0xFF);
                dst[1] = (uint8_t)((px >> 8) & 0xFF);
                dst[2] = (uint8_t)((px >> 16) & 0xFF);
                dst += 3;
            }
        }
    }
}

void vbe_blit_full(const uint32_t* src_buf) {
    if (!g_vbe.fb_ptr || !src_buf) return;
    if (g_vbe.bpp == 32 && g_vbe.pitch == g_vbe.width * 4U) {
        asm_memcpy32(g_vbe.fb_ptr, src_buf, g_vbe.width * g_vbe.height);
    } else {
        vbe_blit_rect(src_buf, (int)g_vbe.width, 0, 0, (int)g_vbe.width, (int)g_vbe.height);
    }
}
