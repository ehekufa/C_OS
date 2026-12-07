#ifndef COS_VECTRAS_BOOT_TEST_H
#define COS_VECTRAS_BOOT_TEST_H

#ifdef __cplusplus
extern "C" {
#endif

#if defined(VECTRAS_BOOT_TEST) || defined(SYSTEM_INSTALL_BOOT_TEST)
void vectras_boot_test_report(const char* event);
#else
static inline void vectras_boot_test_report(const char* event) {
    (void)event;
}
#endif

#ifdef __cplusplus
}
#endif

#endif /* COS_VECTRAS_BOOT_TEST_H */
