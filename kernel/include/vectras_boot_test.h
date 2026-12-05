#ifndef COS_VECTRAS_BOOT_TEST_H
#define COS_VECTRAS_BOOT_TEST_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifdef VECTRAS_BOOT_TEST
void vectras_boot_test_report(const char* event);
void vectras_boot_test_report_value(const char* event, uint32_t value);
#else
static inline void vectras_boot_test_report(const char* event) {
    (void)event;
}
static inline void vectras_boot_test_report_value(const char* event, uint32_t value) {
    (void)event;
    (void)value;
}
#endif

#ifdef __cplusplus
}
#endif

#endif /* COS_VECTRAS_BOOT_TEST_H */
