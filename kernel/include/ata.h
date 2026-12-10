#ifndef COS_ATA_H
#define COS_ATA_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ATA_SECTOR_SIZE 512U
#define ATA_MAX_DRIVES  4
#define ATA_LBA28_MAX_SECTORS 0x10000000U

typedef enum ata_status {
    ATA_STATUS_OK = 0,
    ATA_STATUS_INVALID_ARGUMENT,
    ATA_STATUS_NO_DEVICE,
    ATA_STATUS_UNSUPPORTED_DEVICE,
    ATA_STATUS_OUT_OF_RANGE,
    ATA_STATUS_BUSY,
    ATA_STATUS_TIMEOUT,
    ATA_STATUS_DEVICE_ERROR
} ata_status_t;

typedef struct ata_drive {
    uint16_t io_base;
    uint16_t control_base;
    uint8_t channel;          /* 0 = primary, 1 = secondary */
    uint8_t device;           /* 0 = master, 1 = slave */
    uint32_t sector_count;    /* Addressable sectors through LBA28. */
    bool flush_cache_supported;
    char model[41];
    uint64_t capacity_sectors; /* Full IDENTIFY capacity, including LBA48-only tail. */
} ata_drive_t;

/* Probe legacy IDE channels and retain LBA28-capable ATA devices. */
void ata_init(void);
int ata_get_drive_count(void);
const ata_drive_t* ata_get_drive(int index);
const char* ata_status_string(ata_status_t status);

/* Polled, single-threaded ATA PIO; buffers contain count * 512 exact bytes. */
ata_status_t ata_read_sectors(int drive_index, uint32_t lba, uint32_t count,
                              void* buffer);
/* Flushes the device cache after the transfer when the drive supports it. */
ata_status_t ata_write_sectors(int drive_index, uint32_t lba, uint32_t count,
                               const void* buffer);
/* Bulk-write variant; caller must call ata_flush_cache before relying on persistence. */
ata_status_t ata_write_sectors_unflushed(int drive_index, uint32_t lba, uint32_t count,
                                         const void* buffer);
ata_status_t ata_flush_cache(int drive_index);

#ifdef __cplusplus
}
#endif

#endif /* COS_ATA_H */
