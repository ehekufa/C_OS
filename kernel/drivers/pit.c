#include "pit.h"
#include "idt.h"
#include "io.h"

static volatile uint32_t g_ticks = 0;
static uint32_t          g_freq  = 1000;
static bool              g_initialized;

static void pit_irq_callback(registers_t* regs) {
    UNUSED(regs);
    g_ticks++;
}

void pit_init(uint32_t frequency_hz) {
    if (frequency_hz == 0) frequency_hz = 1000;
    g_freq = frequency_hz;

    irq_register_handler(0, pit_irq_callback);

    uint32_t divisor = 1193180U / frequency_hz;
    outb(0x43, 0x36);
    outb(0x40, (uint8_t)(divisor & 0xFF));
    outb(0x40, (uint8_t)((divisor >> 8) & 0xFF));
    g_initialized = true;
}

bool pit_is_initialized(void) {
    return g_initialized;
}

uint32_t pit_get_ticks(void) {
    return g_ticks;
}

uint32_t pit_get_seconds(void) {
    return g_ticks / g_freq;
}

void pit_sleep_ms(uint32_t ms) {
    uint32_t ticks_needed = (ms * g_freq) / 1000U;
    if (ticks_needed == 0) ticks_needed = 1;
    uint32_t start = g_ticks;
    while ((g_ticks - start) < ticks_needed) {
        cpu_hlt();
    }
}
