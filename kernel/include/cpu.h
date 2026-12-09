#ifndef COS_CPU_H
#define COS_CPU_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct cpu_info {
    char     vendor[16];
    char     brand[52];
    uint32_t family;
    uint32_t model;
    uint32_t stepping;
    uint32_t features_edx;
    uint32_t features_ecx;
    uint32_t features_ext_edx;
} cpu_info_t;

void              cpu_detect(void);
bool              cpu_is_detected(void);
const cpu_info_t* cpu_get_info(void);
void              system_reboot(void);
void              system_poweroff(void);

#ifdef __cplusplus
}
#endif

#endif
