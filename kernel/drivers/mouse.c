#include "mouse.h"
#include "idt.h"
#include "io.h"

static volatile int32_t mouse_x = 640;
static volatile int32_t mouse_y = 360;
static volatile uint8_t mouse_buttons = 0;
static volatile int8_t  mouse_scroll  = 0;

static int32_t max_w = 1280;
static int32_t max_h = 720;
static int     speed_lvl = 3;

static uint8_t pkt[4];
static uint8_t pkt_idx = 0;
static uint8_t pkt_len = 3;

static void mouse_wait_write(void) {
    int timeout = 50000;
    while (timeout-- > 0) {
        if ((inb(0x64) & 0x02) == 0) return;
    }
}

static void mouse_wait_read(void) {
    int timeout = 50000;
    while (timeout-- > 0) {
        if ((inb(0x64) & 0x01) != 0) return;
    }
}

static void mouse_write(uint8_t val) {
    mouse_wait_write();
    outb(0x64, 0xD4);
    mouse_wait_write();
    outb(0x60, val);
}

static uint8_t mouse_read(void) {
    mouse_wait_read();
    return inb(0x60);
}

static void mouse_set_rate(uint8_t rate) {
    mouse_write(0xF3);
    mouse_read();
    mouse_write(rate);
    mouse_read();
}

static void mouse_irq(registers_t* regs) {
    UNUSED(regs);
    uint8_t status = inb(0x64);
    if (!(status & 0x01) || !(status & 0x20)) {
        return;
    }

    uint8_t data = inb(0x60);
    if (pkt_idx == 0 && !(data & 0x08)) {
        return; /* Out-of-sync packet byte */
    }

    pkt[pkt_idx++] = data;
    if (pkt_idx < pkt_len) return;
    pkt_idx = 0;

    /* Ignore X/Y overflow packets */
    if (pkt[0] & 0xC0) return;

    int32_t dx = (int32_t)pkt[1];
    int32_t dy = (int32_t)pkt[2];
    if (pkt[0] & 0x10) dx |= ~0xFF;
    if (pkt[0] & 0x20) dy |= ~0xFF;

    /* Apply sensitivity multiplier (speed_lvl: 1..5, default 3 = 1x) */
    if (speed_lvl >= 4) {
        dx = (dx * (speed_lvl + 1)) / 3;
        dy = (dy * (speed_lvl + 1)) / 3;
    } else if (speed_lvl <= 2) {
        dx = (dx * speed_lvl) / 3;
        dy = (dy * speed_lvl) / 3;
    }

    int32_t nx = mouse_x + dx;
    int32_t ny = mouse_y - dy;

    if (nx < 0) nx = 0;
    if (ny < 0) ny = 0;
    if (nx >= max_w) nx = max_w - 1;
    if (ny >= max_h) ny = max_h - 1;

    mouse_x = nx;
    mouse_y = ny;
    mouse_buttons = pkt[0] & 0x07;

    if (pkt_len == 4) {
        int8_t z = (int8_t)(pkt[3] & 0x0F);
        if (z & 0x08) z |= (int8_t)0xF0;
        mouse_scroll = (int8_t)(mouse_scroll + z);
    }
}

void mouse_init(int32_t screen_w, int32_t screen_h) {
    max_w   = screen_w > 0 ? screen_w : 1280;
    max_h   = screen_h > 0 ? screen_h : 720;
    /* Keep the initial pointer off the centered boot mark and desktop dock. */
    mouse_x = max_w - 32;
    mouse_y = max_h - 32;
    pkt_idx = 0;
    pkt_len = 3;

    /* Flush pending 8042 output buffer */
    int guard = 32;
    while ((inb(0x64) & 0x01) && guard-- > 0) {
        (void)inb(0x60);
    }

    /* Enable PS/2 auxiliary port */
    mouse_wait_write();
    outb(0x64, 0xA8);

    /* Read controller command byte, enable IRQ1 & IRQ12, enable mouse clock */
    mouse_wait_write();
    outb(0x64, 0x20);
    mouse_wait_read();
    uint8_t status = inb(0x60);
    status |= 0x03;
    status &= (uint8_t)~0x20;
    mouse_wait_write();
    outb(0x64, 0x60);
    mouse_wait_write();
    outb(0x60, status);

    /* Set defaults */
    mouse_write(0xF6);
    (void)mouse_read();

    /* Attempt IntelliMouse scroll-wheel activation */
    mouse_set_rate(200);
    mouse_set_rate(100);
    mouse_set_rate(80);
    mouse_write(0xF2);
    (void)mouse_read(); /* ACK */
    uint8_t id = mouse_read();
    if (id == 3 || id == 4) {
        pkt_len = 4;
    }

    /* Enable data reporting */
    mouse_write(0xF4);
    (void)mouse_read();

    irq_register_handler(12, mouse_irq);
}

void mouse_set_bounds(int32_t screen_w, int32_t screen_h) {
    if (screen_w > 0) max_w = screen_w;
    if (screen_h > 0) max_h = screen_h;
}

void mouse_get_state(mouse_state_t* out) {
    if (!out) return;
    out->x            = mouse_x;
    out->y            = mouse_y;
    out->buttons      = mouse_buttons;
    out->scroll_delta = mouse_scroll;
    mouse_scroll      = 0;
}

void mouse_set_speed(int speed_level) {
    if (speed_level < 1) speed_level = 1;
    if (speed_level > 5) speed_level = 5;
    speed_lvl = speed_level;
}

int mouse_get_speed(void) {
    return speed_lvl;
}
