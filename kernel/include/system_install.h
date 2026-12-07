#ifndef COS_SYSTEM_INSTALL_H
#define COS_SYSTEM_INSTALL_H

#include "types.h"
#include "ata.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum system_install_arch {
    SYSTEM_INSTALL_ARCH_I386 = 0,
    SYSTEM_INSTALL_ARCH_X86_64 = 1
} system_install_arch_t;

typedef enum system_install_state {
    SYSTEM_INSTALL_MEDIA_UNAVAILABLE = 0,
    SYSTEM_INSTALL_IDLE,
    SYSTEM_INSTALL_SCANNING,
    SYSTEM_INSTALL_READY,
    SYSTEM_INSTALL_NOT_BLANK,
    SYSTEM_INSTALL_TOO_SMALL,
    SYSTEM_INSTALL_UNSUPPORTED_SIZE,
    SYSTEM_INSTALL_IO_ERROR,
    SYSTEM_INSTALL_WRITING,
    SYSTEM_INSTALL_COMPLETE,
    SYSTEM_INSTALL_FAILED
} system_install_state_t;

/* Capture the named Multiboot module before the kernel heap is initialized. */
void system_install_capture_multiboot(uint32_t magic, uint32_t mbi_addr);
uintptr_t system_install_reserved_memory_end(void);

bool system_install_media_available(void);
uint32_t system_install_media_size(void);

/* Scan every sector of the selected drive; only a completely zeroed drive passes. */
void system_install_scan_start(int drive_index);
void system_install_scan_cancel(void);
void system_install_scan_step(void);

system_install_state_t system_install_get_state(void);
uint32_t system_install_get_progress(void);
int system_install_get_drive_index(void);

/* Writes and verifies the bundled hybrid BIOS/UEFI image, leaving sector zero last. */
bool system_install_begin(int drive_index, system_install_arch_t arch);
void system_install_write_step(void);

/* Detect an installed image and locate its reserved C_OSFS data area. */
bool system_install_disk_layout(int drive_index, uint32_t* data_start_lba,
                                uint32_t* data_sector_count);

#ifdef __cplusplus
}
#endif

#endif /* COS_SYSTEM_INSTALL_H */
