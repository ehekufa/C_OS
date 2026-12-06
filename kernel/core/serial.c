#include "serial.h"
#include "io.h"

#define COM1_BASE       0x3F8U
#define COM1_IER        (COM1_BASE + 1U)
#define COM1_FCR        (COM1_BASE + 2U)
#define COM1_LCR        (COM1_BASE + 3U)
#define COM1_MCR        (COM1_BASE + 4U)
#define COM1_LSR        (COM1_BASE + 5U)
#define SERIAL_TX_SPINS 100000U

static bool serial_initialized;
static bool serial_available;

static void serial_init_once(void) {
    if (serial_initialized) return;
    serial_initialized = true;

    /* 16550 UART, 38400 baud, 8 data bits, no parity, one stop bit. */
    outb(COM1_IER, 0x00);
    outb(COM1_LCR, 0x80);
    outb(COM1_BASE, 0x03);
    outb(COM1_IER, 0x00);
    outb(COM1_LCR, 0x03);
    outb(COM1_FCR, 0xC7);
    outb(COM1_MCR, 0x0B);

    /* An absent UART commonly reads as 0xFF. Disable logging instead of waiting on it. */
    serial_available = inb(COM1_LSR) != 0xFFU;
}

static bool serial_putc(char ch) {
    serial_init_once();
    if (!serial_available) return false;

    for (uint32_t spins = 0; spins < SERIAL_TX_SPINS; ++spins) {
        uint8_t status = inb(COM1_LSR);
        if (status == 0xFFU) {
            serial_available = false;
            return false;
        }
        if (status & 0x20U) {
            outb(COM1_BASE, (uint8_t)ch);
            return true;
        }
    }

    /* A stuck or disconnected serial device must never stall boot or the GUI loop. */
    serial_available = false;
    return false;
}

void serial_write(const char* text) {
    if (!text) return;
    serial_init_once();
    while (*text && serial_putc(*text)) ++text;
}

void serial_write_hex32(uint32_t value) {
    static const char digits[] = "0123456789ABCDEF";
    serial_write("0x");
    for (int shift = 28; shift >= 0; shift -= 4) {
        char digit[2] = {digits[(value >> shift) & 0x0FU], '\0'};
        serial_write(digit);
    }
}

void serial_log(const char* component, const char* event) {
    serial_write("[C_OS:");
    serial_write(component ? component : "LOG");
    serial_write("] ");
    serial_write(event ? event : "");
    serial_write("\r\n");
}
