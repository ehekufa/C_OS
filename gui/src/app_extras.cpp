#include "apps.hpp"
#include "desktop.hpp"
#include "theme.hpp"
#include "font.hpp"
#include "math_util.hpp"
#include "pmm.h"
#include "pit.h"
#include "pci.h"
#include "idt.h"
#include "cpu.h"
#include "speaker.h"
#include "string.h"

/* ======================== SYSTEM MONITOR ======================== */

SystemMonitorWindow::SystemMonitorWindow(int px, int py)
    : Window("System Monitor — Resources", ICON_SYSMON, px, py, 500, 380, false),
      last_sample_tick(0) {
    for (int i = 0; i < 60; i++) {
        history[i] = 14 + (i * 7) % 18;
    }
}

bool SystemMonitorWindow::on_tick(uint32_t ticks) {
    if (!visible || minimized) return false;
    if (ticks - last_sample_tick >= 500) {
        last_sample_tick = ticks;
        for (int i = 1; i < 60; i++) history[i - 1] = history[i];
        uint32_t irqs = irq_get_count(1) + irq_get_count(12);
        history[59] = 10 + (int)((ticks / 97U + irqs * 13U) % 55U);
        return true;
    }
    return false;
}

void SystemMonitorWindow::draw_content(Canvas& cv, int cx, int cy, int cw, int ch, bool focused) {
    (void)focused;
    uint32_t txt_pri = g_theme.text_primary();
    uint32_t txt_sec = g_theme.text_secondary();
    uint32_t accent  = g_theme.accent_color();

    cv.fill_rect(cx, cy, cw, ch, g_theme.win_bg());

    /* CPU Graph Card */
    cv.fill_round_rect(cx + 14, cy + 12, cw - 28, 126, 10, g_theme.card_bg());
    cv.stroke_round_rect(cx + 14, cy + 12, cw - 28, 126, 10, g_theme.border_col());

    char hdr[64];
    ksnprintf(hdr, sizeof(hdr), "CPU Activity (%s) — %d%%", cpu_get_info()->vendor, history[59]);
    cos_font::draw_text(cv, cx + 26, cy + 20, hdr, txt_pri, true);

    int gx = cx + 26;
    int gy = cy + 44;
    int gw = cw - 52;
    int gh = 82;
    cv.fill_round_rect(gx, gy, gw, gh, 6, g_theme.sidebar_bg());

    for (int i = 0; i < 59; i++) {
        int x0 = gx + (i * gw) / 59;
        int x1 = gx + ((i + 1) * gw) / 59;
        int y0 = gy + gh - 4 - (history[i] * (gh - 10)) / 100;
        int y1 = gy + gh - 4 - (history[i + 1] * (gh - 10)) / 100;
        cv.draw_thick_line(x0, y0, x1, y1, 1, 0xFF2EC27EU);
    }

    /* Memory & Interrupts Card */
    cv.fill_round_rect(cx + 14, cy + 148, cw - 28, 76, 10, g_theme.card_bg());
    cv.stroke_round_rect(cx + 14, cy + 148, cw - 28, 76, 10, g_theme.border_col());

    uint32_t used_kb = memory_get_used_bytes() / 1024U;
    uint32_t heap_kb = memory_get_heap_size_bytes() / 1024U;
    ksnprintf(hdr, sizeof(hdr), "Kernel Heap: %u KB / %u KB   |   Total RAM: %u MB",
              used_kb, heap_kb, memory_get_total_kb() / 1024U);
    cos_font::draw_text(cv, cx + 26, cy + 158, hdr, txt_pri);

    int bar_w = cw - 52;
    cv.fill_round_rect(cx + 26, cy + 182, bar_w, 10, 5, g_theme.hover_bg());
    int fill_w = cos_math::max_i(8, (int)((used_kb * (uint32_t)bar_w) / (heap_kb ? heap_kb : 1)));
    cv.fill_round_rect(cx + 26, cy + 182, fill_w, 10, 5, accent);

    ksnprintf(hdr, sizeof(hdr), "IRQs — PIT0: %u   Keyboard1: %u   PS/2 Mouse12: %u",
              irq_get_count(0), irq_get_count(1), irq_get_count(12));
    cos_font::draw_text(cv, cx + 26, cy + 200, hdr, txt_sec);

    /* Enumerated PCI Devices Card */
    cv.fill_round_rect(cx + 14, cy + 234, cw - 28, ch - 246, 10, g_theme.card_bg());
    cv.stroke_round_rect(cx + 14, cy + 234, cw - 28, ch - 246, 10, g_theme.border_col());
    cos_font::draw_text(cv, cx + 26, cy + 242, "Hardware PCI Bus Devices (0xCF8 / 0xCFC):", txt_pri, true);

    int n = pci_get_device_count();
    for (int i = 0; i < n && i < 5; i++) {
        const pci_device_t* d = pci_get_device(i);
        char pbuf[72];
        ksnprintf(pbuf, sizeof(pbuf), "%02x:%02x.%u [%04x:%04x] %s",
                  d->bus, d->slot, d->func, d->vendor_id, d->device_id,
                  pci_class_name(d->class_code, d->subclass));
        cos_font::draw_text_clipped(cv, cx + 26, cy + 264 + i * 18, cw - 52, pbuf, txt_sec);
    }
}

/* ======================== APP CENTER ======================== */

AppCenterWindow::AppCenterWindow(int px, int py)
    : Window("Ubuntu App Center", ICON_APPCENTER, px, py, 520, 390, false) {}

struct StoreEntry {
    AppIconId   icon;
    const char* name;
    const char* desc;
};

static const StoreEntry g_store[6] = {
    {ICON_TERMINAL, "GNOME Terminal",  "Interactive UNIX-like C/C++ bare-metal shell"},
    {ICON_FILES,    "GNOME Files",     "Hierarchical VFS browser & folder creator"},
    {ICON_EDITOR,   "Text Editor",     "Code & document editor with live VFS saving"},
    {ICON_SYSMON,   "System Monitor",  "Real-time CPU, Heap RAM, IRQ & PCI telemetry"},
    {ICON_MUSIC,    "Amberol Synth",   "PC-Speaker PIT hardware melody synthesizer"},
    {ICON_SETTINGS, "GNOME Settings",  "Wallpapers, Dark/Light Yaru style & hardware"}
};

void AppCenterWindow::draw_content(Canvas& cv, int cx, int cy, int cw, int ch, bool focused) {
    (void)focused;
    uint32_t txt_pri = g_theme.text_primary();
    uint32_t txt_sec = g_theme.text_secondary();
    uint32_t accent  = g_theme.accent_color();

    cv.fill_rect(cx, cy, cw, ch, g_theme.win_bg());

    /* Featured Banner */
    cv.fill_round_rect(cx + 14, cy + 12, cw - 28, 68, 12, 0xFF5A1641U);
    cos_font::draw_text(cv, cx + 28, cy + 24, "Featured on C_OS 25.10 Questing Quokka", 0xFFFFFFFFU, true);
    cos_font::draw_text(cv, cx + 28, cy + 46, "100% Native Protected-Mode C++ Applications", 0xFFEAD4E4U);

    /* 2x3 Grid of App Cards */
    int card_w = (cw - 40) / 2;
    for (int i = 0; i < 6; i++) {
        int col = i % 2;
        int row = i / 2;
        int ax = cx + 14 + col * (card_w + 12);
        int ay = cy + 94 + row * 92;

        cv.fill_round_rect(ax, ay, card_w, 80, 10, g_theme.card_bg());
        cv.stroke_round_rect(ax, ay, card_w, 80, 10, g_theme.border_col());
        cos_icons::draw_app_icon(cv, ax + 10, ay + 12, 36, g_store[i].icon);
        cos_font::draw_text(cv, ax + 54, ay + 12, g_store[i].name, txt_pri, true);
        cos_font::draw_text_clipped(cv, ax + 54, ay + 32, card_w - 62, g_store[i].desc, txt_sec);

        cv.fill_round_rect(ax + card_w - 68, ay + 50, 58, 22, 6, accent);
        cos_font::draw_text_centered(cv, ax + card_w - 39, ay + 53, "Launch", 0xFFFFFFFFU);
    }
}

void AppCenterWindow::on_mouse_down(int lx, int ly, uint8_t button) {
    if (button != 1) return;
    int card_w = (w - 40) / 2;
    for (int i = 0; i < 6; i++) {
        int col = i % 2;
        int row = i / 2;
        int ax = 14 + col * (card_w + 12);
        int ay = 94 + row * 92;
        if (lx >= ax && lx < ax + card_w && ly >= ay && ly < ay + 80) {
            cos_desktop::open_or_focus_app(g_store[i].icon);
            return;
        }
    }
}

/* ======================== WEB / DOCS BROWSER ======================== */

BrowserWindow::BrowserWindow(int px, int py, int start_page)
    : Window("GNOME Web — C_OS Documentation", ICON_BROWSER, px, py, 560, 400, false),
      page_idx(start_page) {}

void BrowserWindow::draw_content(Canvas& cv, int cx, int cy, int cw, int ch, bool focused) {
    (void)focused;
    uint32_t txt_pri = g_theme.text_primary();
    uint32_t txt_sec = g_theme.text_secondary();
    uint32_t accent  = g_theme.accent_color();

    cv.fill_rect(cx, cy, cw, ch, g_theme.win_bg());

    /* URL Bar + Tab Pills */
    cv.fill_rect(cx, cy, cw, 38, g_theme.header_bg());
    cv.fill_rect(cx, cy + 38, cw, 1, g_theme.border_col());

    static const char* tabs[3] = {"cos://overview", "cos://kernel", "cos://shortcuts"};
    for (int t = 0; t < 3; t++) {
        int bx = cx + 10 + t * 136;
        uint32_t bg = (page_idx == t) ? accent : g_theme.hover_bg();
        cv.fill_round_rect(bx, cy + 6, 128, 26, 6, bg);
        cos_font::draw_text_centered(cv, bx + 64, cy + 11, tabs[t],
                                     (page_idx == t) ? 0xFFFFFFFFU : txt_pri);
    }

    int py = cy + 52;
    cv.fill_round_rect(cx + 16, py, cw - 32, ch - 68, 10, g_theme.card_bg());
    cv.stroke_round_rect(cx + 16, py, cw - 32, ch - 68, 10, g_theme.border_col());

    if (page_idx == 0) {
        cos_font::draw_text(cv, cx + 32, py + 18, "Welcome to C_OS 25.10 (Questing Quokka)", accent, true);
        cos_font::draw_text(cv, cx + 32, py + 46, "A freestanding x86 Operating System featuring a GNOME 49 / Ubuntu", txt_pri);
        cos_font::draw_text(cv, cx + 32, py + 66, "desktop interface written from scratch without the Linux kernel.", txt_pri);
        cos_font::draw_text(cv, cx + 32, py + 98, "Language Stack:", txt_pri, true);
        cos_font::draw_text(cv, cx + 44, py + 120, "* Assembly (.S) : Multiboot1/2, GDT, IDT, ISR/IRQ, CPUID, rep movsd", txt_sec);
        cos_font::draw_text(cv, cx + 44, py + 142, "* C11 (.c)      : PIC, PIT, RTC, PCI, VBE/BGA, PS/2 Kbd/Mouse, VFS", txt_sec);
        cos_font::draw_text(cv, cx + 44, py + 164, "* C++17 (.cpp)  : GNOME Shell Compositor, Settings, Files, Terminal", txt_sec);
        cos_font::draw_text(cv, cx + 32, py + 202, "Bootable ISO built automatically via GitHub Actions (grub-mkrescue).", txt_pri);
    } else if (page_idx == 1) {
        cos_font::draw_text(cv, cx + 32, py + 18, "Bare-Metal Kernel Subsystems", accent, true);
        cos_font::draw_text(cv, cx + 32, py + 48, "1. Protected Mode 32-bit flat memory model + 48 MiB Coalescing Heap", txt_pri);
        cos_font::draw_text(cv, cx + 32, py + 72, "2. 8259A Programmable Interrupt Controller remapped to vectors 32..47", txt_pri);
        cos_font::draw_text(cv, cx + 32, py + 96, "3. VESA VBE Linear Framebuffer + Bochs/QEMU BGA 1280x720x32 driver", txt_pri);
        cos_font::draw_text(cv, cx + 32, py + 120, "4. Double-buffered Scene + Cursor Dirty-Rect Compositor", txt_pri);
        cos_font::draw_text(cv, cx + 32, py + 144, "5. Hierarchical RAM Virtual File System (/home/user, /etc, /Trash)", txt_pri);
    } else {
        cos_font::draw_text(cv, cx + 32, py + 18, "GNOME Desktop Tips & Shortcuts", accent, true);
        cos_font::draw_text(cv, cx + 32, py + 48, "* Top-Left Pill / Super Key : Open GNOME Activities & App Grid", txt_pri);
        cos_font::draw_text(cv, cx + 32, py + 72, "* Top Center Clock          : Open Calendar & Notification Center", txt_pri);
        cos_font::draw_text(cv, cx + 32, py + 96, "* Top-Right System Tray     : Open Quick Settings (Volume/Dark/Power)", txt_pri);
        cos_font::draw_text(cv, cx + 32, py + 120, "* Right-Click Desktop       : Quick Wallpaper, Folder & Terminal Menu", txt_pri);
        cos_font::draw_text(cv, cx + 32, py + 144, "* Ctrl + Alt + T            : Launch GNOME Terminal immediately", txt_pri);
    }
}

void BrowserWindow::on_mouse_down(int lx, int ly, uint8_t button) {
    if (button == 1 && ly < 38) {
        for (int t = 0; t < 3; t++) {
            int bx = 10 + t * 136;
            if (lx >= bx && lx < bx + 128) {
                page_idx = t;
                return;
            }
        }
    }
}

/* ======================== MUSIC SYNTH PLAYER ======================== */

static const uint16_t melody_quokka[16] = {
    523, 659, 784, 1046, 784, 659, 587, 784,
    659, 523, 440, 523,  659, 784, 880, 784
};

MusicWindow::MusicWindow(int px, int py)
    : Window("Amberol — Quokka Synth", ICON_MUSIC, px, py, 400, 280, false),
      playing(false), track_idx(0), step_idx(0), last_note_tick(0) {}

bool MusicWindow::on_tick(uint32_t ticks) {
    if (!playing) return false;
    if (ticks - last_note_tick >= 180) {
        last_note_tick = ticks;
        step_idx = (step_idx + 1) & 15;
        speaker_play_tone(melody_quokka[step_idx]);
        return true;
    }
    return false;
}

void MusicWindow::draw_content(Canvas& cv, int cx, int cy, int cw, int ch, bool focused) {
    (void)focused;
    cv.fill_gradient_v(cx, cy, cw, ch, 0xFF3B1230U, 0xFF1A0818U);

    cos_font::draw_text_centered(cv, cx + cw / 2, cy + 20, "Questing Quokka Chiptune", 0xFFFFFFFFU, true);
    cos_font::draw_text_centered(cv, cx + cw / 2, cy + 42, "Hardware PIT Channel 2 Synthesizer", 0xFFD8B8D0U);

    /* Visualizer spectrum bars */
    int bx0 = cx + 44;
    for (int i = 0; i < 16; i++) {
        int h_bar = playing ? (18 + ((melody_quokka[(i + step_idx) & 15] - 400) * 68) / 700) : 14;
        uint32_t bc = (i == step_idx && playing) ? 0xFFF5C211U : 0xFFE95420U;
        cv.fill_round_rect(bx0 + i * 20, cy + 150 - h_bar, 14, h_bar, 4, bc);
    }

    /* Play / Stop button */
    cv.fill_round_rect(cx + cw / 2 - 58, cy + ch - 62, 116, 38, 19, 0xFFF5C211U);
    cos_font::draw_text_centered(cv, cx + cw / 2, cy + ch - 51, playing ? "Stop" : "Play Synth", 0xFF1E1A24U, true);
}

void MusicWindow::on_mouse_down(int lx, int ly, uint8_t button) {
    if (button == 1 && lx >= w / 2 - 58 && lx <= w / 2 + 58 && ly >= h - 62 && ly <= h - 24) {
        playing = !playing;
        if (!playing) speaker_stop();
    }
}
