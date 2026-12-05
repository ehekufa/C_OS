#include "keyboard.h"
#include "idt.h"
#include "io.h"
#include "vectras_boot_test.h"

#define KBD_BUF_SIZE 64

static key_event_t ring_buf[KBD_BUF_SIZE];
static volatile uint8_t head = 0;
static volatile uint8_t tail = 0;

static volatile bool shift_down = false;
static volatile bool ctrl_down  = false;
static volatile bool alt_down   = false;
static volatile bool caps_lock  = false;
static volatile bool e0_prefix  = false;
#ifdef VECTRAS_BOOT_TEST
static bool test_keyboard_irq_reported;
static bool test_keyboard_enter_scan_reported;
static bool test_keyboard_enter_poll_reported;
#endif

static const char scancode_normal[128] = {
    0,  27, '1','2','3','4','5','6','7','8','9','0','-','=', '\b',
    '\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',
    0,  'a','s','d','f','g','h','j','k','l',';','\'','`',
    0,  '\\','z','x','c','v','b','n','m',',','.','/', 0,
    '*', 0, ' '
};

static const char scancode_shift[128] = {
    0,  27, '!','@','#','$','%','^','&','*','(',')','_','+', '\b',
    '\t','Q','W','E','R','T','Y','U','I','O','P','{','}','\n',
    0,  'A','S','D','F','G','H','J','K','L',':','"','~',
    0,  '|','Z','X','C','V','B','N','M','<','>','?', 0,
    '*', 0, ' '
};

static void push_event(uint16_t key, char ascii, bool pressed) {
    uint8_t next = (uint8_t)((head + 1) % KBD_BUF_SIZE);
    if (next == tail) return;
    ring_buf[head].key     = key;
    ring_buf[head].ascii   = ascii;
    ring_buf[head].pressed = pressed;
    ring_buf[head].shift   = shift_down;
    ring_buf[head].ctrl    = ctrl_down;
    ring_buf[head].alt     = alt_down;
    head = next;
}

static void keyboard_irq(registers_t* regs) {
    UNUSED(regs);
    uint8_t status = inb(0x64);
    if (!(status & 0x01) || (status & 0x20)) {
        return; /* Empty or belongs to PS/2 mouse */
    }

    uint8_t sc = inb(0x60);
#ifdef VECTRAS_BOOT_TEST
    if (!test_keyboard_irq_reported) {
        vectras_boot_test_report("keyboard-irq");
        vectras_boot_test_report_value("keyboard-scancode", sc);
        test_keyboard_irq_reported = true;
    }
#endif
    if (sc == 0xE0) {
        e0_prefix = true;
        return;
    }

    bool released = (sc & 0x80) != 0;
    uint8_t code  = sc & 0x7F;

    if (e0_prefix) {
        e0_prefix = false;
        uint16_t ext = KEY_NONE;
        switch (code) {
            case 0x48: ext = KEY_UP; break;
            case 0x50: ext = KEY_DOWN; break;
            case 0x4B: ext = KEY_LEFT; break;
            case 0x4D: ext = KEY_RIGHT; break;
            case 0x47: ext = KEY_HOME; break;
            case 0x4F: ext = KEY_END; break;
            case 0x49: ext = KEY_PGUP; break;
            case 0x51: ext = KEY_PGDN; break;
            case 0x53: ext = KEY_DELETE; break;
            case 0x5B:
            case 0x5C: ext = KEY_SUPER; break;
            case 0x1D: ctrl_down = !released; return;
            case 0x38: alt_down  = !released; return;
        }
        if (ext != KEY_NONE) {
            push_event(ext, 0, !released);
        }
        return;
    }

    switch (code) {
        case 0x2A:
        case 0x36:
            shift_down = !released;
            return;
        case 0x1D:
            ctrl_down = !released;
            return;
        case 0x38:
            alt_down = !released;
            return;
        case 0x3A:
            if (!released) caps_lock = !caps_lock;
            return;
        case 0x3B: push_event(KEY_F1, 0, !released); return;
        case 0x3C: push_event(KEY_F2, 0, !released); return;
        case 0x3D: push_event(KEY_F3, 0, !released); return;
        case 0x3E: push_event(KEY_F4, 0, !released); return;
    }

    char ch = shift_down ? scancode_shift[code] : scancode_normal[code];
    if (caps_lock) {
        if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
        else if (ch >= 'A' && ch <= 'Z') ch = (char)(ch + 32);
    }

    if (ch != 0) {
        push_event((uint16_t)(uint8_t)ch, ch, !released);
#ifdef VECTRAS_BOOT_TEST
        if (!released && ch == '\n' && !test_keyboard_enter_scan_reported) {
            vectras_boot_test_report("keyboard-enter-scan");
            test_keyboard_enter_scan_reported = true;
        }
#endif
    }
}

static void keyboard_wait_write(void) {
    int timeout = 50000;
    while (timeout-- > 0) {
        if ((inb(0x64) & 0x02) == 0) return;
    }
}

static bool keyboard_wait_read(void) {
    int timeout = 50000;
    while (timeout-- > 0) {
        if ((inb(0x64) & 0x01) != 0) return true;
    }
    return false;
}

static void keyboard_write_command(uint8_t command) {
    keyboard_wait_write();
    outb(0x64, command);
}

static void keyboard_write_data(uint8_t data) {
    keyboard_wait_write();
    outb(0x60, data);
}

static uint8_t keyboard_device_command(uint8_t command) {
    keyboard_write_data(command);
    return keyboard_wait_read() ? inb(0x60) : 0;
}

void keyboard_init(void) {
    head = 0;
    tail = 0;
    e0_prefix = false;
    shift_down = false;
    ctrl_down = false;
    alt_down   = false;
    caps_lock  = false;
#ifdef VECTRAS_BOOT_TEST
    test_keyboard_irq_reported = false;
    test_keyboard_enter_scan_reported = false;
    test_keyboard_enter_poll_reported = false;
#endif
    irq_register_handler(1, keyboard_irq);

    /* Drain stale controller output before requesting its command byte. */
    int guard = 32;
    while ((inb(0x64) & 0x01) && guard-- > 0) {
        (void)inb(0x60);
    }

    /* Enable keyboard IRQs and the first PS/2 port without disturbing other bits. */
    keyboard_write_command(0x20);
    if (keyboard_wait_read()) {
        uint8_t command_byte = inb(0x60);
        command_byte |= 0x01;
        command_byte &= (uint8_t)~0x10;
        keyboard_write_command(0x60);
        keyboard_write_data(command_byte);
    }
    keyboard_write_command(0xAE);

    /* The driver decodes set-1 scancodes; explicitly select it and enable scanning. */
    (void)keyboard_device_command(0xF0);
    (void)keyboard_device_command(0x01);
    (void)keyboard_device_command(0xF4);
}

bool keyboard_poll(key_event_t* out) {
    if (head == tail) return false;
    if (out) {
        *out = ring_buf[tail];
#ifdef VECTRAS_BOOT_TEST
        if (out->pressed && out->ascii == '\n' && !test_keyboard_enter_poll_reported) {
            vectras_boot_test_report("keyboard-enter-polled");
            test_keyboard_enter_poll_reported = true;
        }
#endif
    }
    tail = (uint8_t)((tail + 1) % KBD_BUF_SIZE);
    return true;
}

bool keyboard_is_ctrl(void)  { return ctrl_down; }
bool keyboard_is_shift(void) { return shift_down; }
bool keyboard_is_alt(void)   { return alt_down; }
