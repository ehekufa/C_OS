#include "rtc.h"
#include "io.h"

static int rtc_is_updating(void) {
    outb(0x70, 0x0A);
    return (inb(0x71) & 0x80);
}

static uint8_t rtc_read_reg(uint8_t reg) {
    outb(0x70, reg);
    return inb(0x71);
}

static uint8_t bcd_to_bin(uint8_t v) {
    return (uint8_t)((v & 0x0F) + ((v >> 4) * 10));
}

void rtc_read(rtc_time_t* out) {
    if (!out) return;

    int guard = 10000;
    while (rtc_is_updating() && guard-- > 0) {}

    uint8_t sec   = rtc_read_reg(0x00);
    uint8_t min   = rtc_read_reg(0x02);
    uint8_t hour  = rtc_read_reg(0x04);
    uint8_t day   = rtc_read_reg(0x07);
    uint8_t month = rtc_read_reg(0x08);
    uint8_t year  = rtc_read_reg(0x09);
    uint8_t regb  = rtc_read_reg(0x0B);

    if (!(regb & 0x04)) {
        sec   = bcd_to_bin(sec);
        min   = bcd_to_bin(min);
        hour  = (uint8_t)(bcd_to_bin(hour & 0x7F) | (hour & 0x80));
        day   = bcd_to_bin(day);
        month = bcd_to_bin(month);
        year  = bcd_to_bin(year);
    }

    if (!(regb & 0x02) && (hour & 0x80)) {
        hour = (uint8_t)(((hour & 0x7F) + 12) % 24);
    }

    out->second = sec;
    out->minute = min;
    out->hour   = hour;
    out->day    = (day >= 1 && day <= 31) ? day : 12;
    out->month  = (month >= 1 && month <= 12) ? month : 10;
    out->year   = (uint16_t)(2000 + year);
}
