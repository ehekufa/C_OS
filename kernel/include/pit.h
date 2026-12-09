#ifndef COS_PIT_H
#define COS_PIT_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

void     pit_init(uint32_t frequency_hz);
bool     pit_is_initialized(void);
uint32_t pit_get_ticks(void);
uint32_t pit_get_seconds(void);
void     pit_sleep_ms(uint32_t ms);

#ifdef __cplusplus
}
#endif

#endif
