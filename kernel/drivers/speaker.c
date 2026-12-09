#include "speaker.h"
#include "pit.h"
#include "io.h"

static bool g_muted  = false;
static int  g_volume = 75;

void speaker_play_tone(uint32_t freq_hz) {
    if (g_muted || g_volume == 0 || freq_hz < 20 || freq_hz > 20000) {
        speaker_stop();
        return;
    }
    uint32_t div = 1193180U / freq_hz;
    outb(0x43, 0xB6);
    outb(0x42, (uint8_t)(div & 0xFF));
    outb(0x42, (uint8_t)((div >> 8) & 0xFF));

    uint8_t tmp = inb(0x61);
    if ((tmp & 0x03) != 0x03) {
        outb(0x61, tmp | 0x03);
    }
}

void speaker_stop(void) {
    uint8_t tmp = inb(0x61) & 0xFC;
    outb(0x61, tmp);
}

void speaker_beep_ms(uint32_t freq_hz, uint32_t duration_ms) {
    if (g_muted || g_volume == 0) return;
    speaker_play_tone(freq_hz);
    pit_sleep_ms(duration_ms);
    speaker_stop();
}

void speaker_set_muted(bool muted) {
    g_muted = muted;
    if (muted) speaker_stop();
}

bool speaker_is_muted(void) {
    return g_muted;
}

void speaker_set_volume(int vol) {
    if (vol < 0) vol = 0;
    if (vol > 100) vol = 100;
    g_volume = vol;
    if (vol == 0) speaker_stop();
}

int speaker_get_volume(void) {
    return g_volume;
}
