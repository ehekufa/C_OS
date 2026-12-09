#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#include "rtc.h"

static bool is_leap_year(int year) {
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

static int month_days(int year, int month) {
    static const uint8_t days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 0 || month >= 12) return 30;
    return days[month] + (month == 1 && is_leap_year(year));
}

/* The RTC is maintained in UTC in the v86 target. */
time_t cos_mbedtls_time(time_t* result) {
    rtc_time_t rtc;
    rtc_read(&rtc);
    if (rtc.year < 2020 || rtc.year > 2099 || rtc.month < 1 || rtc.month > 12 ||
        rtc.day < 1 || rtc.day > month_days(rtc.year, rtc.month - 1) ||
        rtc.hour > 23 || rtc.minute > 59 || rtc.second > 60) {
        if (result) *result = (time_t)-1;
        return (time_t)-1;
    }

    int64_t days = 0;
    for (int year = 1970; year < rtc.year; year++) days += is_leap_year(year) ? 366 : 365;
    for (int month = 1; month < rtc.month; month++) days += month_days(rtc.year, month - 1);
    days += rtc.day - 1;
    time_t now = (((days * 24 + rtc.hour) * 60 + rtc.minute) * 60) + rtc.second;
    if (result) *result = now;
    return now;
}

struct tm* mbedtls_platform_gmtime_r(const time_t* timer, struct tm* result) {
    if (!timer || !result || *timer < 0) return 0;

    int64_t seconds = *timer;
    int64_t days = seconds / 86400;
    seconds %= 86400;
    result->tm_hour = (int)(seconds / 3600);
    seconds %= 3600;
    result->tm_min = (int)(seconds / 60);
    result->tm_sec = (int)(seconds % 60);

    result->tm_wday = (int)((days + 4) % 7); /* 1970-01-01 was Thursday. */
    result->tm_isdst = 0;
    result->tm_yday = 0;

    int year = 1970;
    while (days >= (is_leap_year(year) ? 366 : 365)) {
        int year_days = is_leap_year(year) ? 366 : 365;
        days -= year_days;
        result->tm_yday += year_days;
        year++;
        if (year > 2200) return 0;
    }
    result->tm_year = year - 1900;
    result->tm_yday = (int)days;

    int month = 0;
    while (month < 11 && days >= month_days(year, month)) {
        days -= month_days(year, month);
        month++;
    }
    result->tm_mon = month;
    result->tm_mday = (int)days + 1;
    return result;
}

time_t time(time_t* result) {
    return cos_mbedtls_time(result);
}

struct tm* gmtime_r(const time_t* timer, struct tm* result) {
    return mbedtls_platform_gmtime_r(timer, result);
}
