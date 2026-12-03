#ifndef COS_RTC_H
#define COS_RTC_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct rtc_time {
    uint8_t  second;
    uint8_t  minute;
    uint8_t  hour;
    uint8_t  day;
    uint8_t  month;
    uint16_t year;
} rtc_time_t;

void rtc_read(rtc_time_t* out);

#ifdef __cplusplus
}
#endif

#endif
