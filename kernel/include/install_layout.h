#ifndef COS_INSTALL_LAYOUT_H
#define COS_INSTALL_LAYOUT_H

#include "ata.h"

/*
 * The installed system is a hybrid BIOS/UEFI GRUB ISO written at LBA 0.
 * Keep the first 64 MiB for boot media and use the following 64 MiB as the
 * C_OSFS data area. The installer refuses drives smaller than the full layout.
 */
#define COS_INSTALL_VOLUME_ID "COS_INST_V1"
#define COS_INSTALL_BOOT_REGION_BYTES (64U * 1024U * 1024U)
#define COS_INSTALL_DATA_REGION_BYTES (64U * 1024U * 1024U)
#define COS_INSTALL_DATA_START_LBA (COS_INSTALL_BOOT_REGION_BYTES / ATA_SECTOR_SIZE)
#define COS_INSTALL_DATA_SECTORS (COS_INSTALL_DATA_REGION_BYTES / ATA_SECTOR_SIZE)
#define COS_INSTALL_MIN_DISK_SECTORS (COS_INSTALL_DATA_START_LBA + COS_INSTALL_DATA_SECTORS)
#define COS_INSTALL_PVD_SECTOR 64U
#define COS_INSTALL_PVD_ID_OFFSET 40U

#endif /* COS_INSTALL_LAYOUT_H */
