#ifndef COS_STORAGE_H
#define COS_STORAGE_H

#include "ata.h"

#ifdef __cplusplus
extern "C" {
#endif

#define STORAGE_MAX_SNAPSHOT_BYTES (8U * 1024U * 1024U)

typedef enum storage_state {
    STORAGE_STATE_NO_DEVICE = 0,
    STORAGE_STATE_UNSUPPORTED_DEVICE,
    STORAGE_STATE_BLANK,
    STORAGE_STATE_MOUNTED,
    STORAGE_STATE_UNRECOGNIZED,
    STORAGE_STATE_IO_ERROR,
    STORAGE_STATE_NO_SPACE,
    STORAGE_STATE_SCANNING
} storage_state_t;

/* Mount a C_OSFS snapshot volume on the first suitable ATA LBA28 device. */
void storage_init(void);
/* Advance a bounded slice of the safe blank-disk check without blocking boot. */
void storage_poll(void);
storage_state_t storage_get_state(void);
const char* storage_state_string(storage_state_t state);
bool storage_can_persist(void);
bool storage_is_installed_system(void);
const ata_drive_t* storage_get_drive(void);
uint32_t storage_get_generation(void);

#ifdef __cplusplus
}
#endif

#endif /* COS_STORAGE_H */
