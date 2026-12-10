#include "install_layout.h"
#include "multiboot.h"
#include "pmm.h"
#include "system_install.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define TEST_IMAGE_SECTORS 270U
#define TEST_IMAGE_BYTES (TEST_IMAGE_SECTORS * ATA_SECTOR_SIZE)
#define TEST_DEFAULT_VALUE_OFFSET (1024U + sizeof("set default=") - 1U)
#define TEST_SECOND_DEFAULT_VALUE_OFFSET (2048U + sizeof("set default=") - 1U)
#define TEST_BOUNDARY_DEFAULT_VALUE_OFFSET (256U * ATA_SECTOR_SIZE)
#define TEST_DISK_BYTES ((size_t)COS_INSTALL_MIN_DISK_SECTORS * ATA_SECTOR_SIZE)
#define REQUIRE(condition, code) do { if (!(condition)) return (code); } while (0)

static uint8_t g_module_image[TEST_IMAGE_BYTES];
static uint64_t g_multiboot_info[16];
static uint8_t* g_disk;
static uint32_t g_disk_sectors = COS_INSTALL_MIN_DISK_SECTORS;
static uint64_t g_disk_capacity = COS_INSTALL_MIN_DISK_SECTORS;
static uint32_t g_write_count;
static uint32_t g_last_write_lba;
static uint32_t g_flush_count;
static bool g_boot_write_after_flush;
static ata_drive_t g_fake_drive = {
    0x1F0U, 0x3F6U, 0, 0, COS_INSTALL_MIN_DISK_SECTORS, true,
    "Install test disk", COS_INSTALL_MIN_DISK_SECTORS
};

void* kmalloc(size_t size) {
    return malloc(size);
}

void kfree(void* ptr) {
    free(ptr);
}

int ata_get_drive_count(void) {
    return 1;
}

const ata_drive_t* ata_get_drive(int index) {
    if (index != 0) return NULL;
    g_fake_drive.sector_count = g_disk_sectors;
    g_fake_drive.capacity_sectors = g_disk_capacity;
    return &g_fake_drive;
}

ata_status_t ata_read_sectors(int drive_index, uint32_t lba, uint32_t count,
                              void* buffer) {
    if (drive_index != 0 || !g_disk || !buffer || count == 0)
        return ATA_STATUS_INVALID_ARGUMENT;
    if (lba >= g_disk_sectors || count > g_disk_sectors - lba)
        return ATA_STATUS_OUT_OF_RANGE;
    memcpy(buffer, g_disk + (size_t)lba * ATA_SECTOR_SIZE,
           (size_t)count * ATA_SECTOR_SIZE);
    return ATA_STATUS_OK;
}

ata_status_t ata_write_sectors(int drive_index, uint32_t lba, uint32_t count,
                               const void* buffer) {
    if (drive_index != 0 || !g_disk || !buffer || count == 0)
        return ATA_STATUS_INVALID_ARGUMENT;
    if (lba >= g_disk_sectors || count > g_disk_sectors - lba)
        return ATA_STATUS_OUT_OF_RANGE;
    memcpy(g_disk + (size_t)lba * ATA_SECTOR_SIZE, buffer,
           (size_t)count * ATA_SECTOR_SIZE);
    ++g_write_count;
    g_last_write_lba = lba;
    if (lba == 0U) g_boot_write_after_flush = g_flush_count != 0;
    return ATA_STATUS_OK;
}

ata_status_t ata_write_sectors_unflushed(int drive_index, uint32_t lba,
                                         uint32_t count, const void* buffer) {
    return ata_write_sectors(drive_index, lba, count, buffer);
}

ata_status_t ata_flush_cache(int drive_index) {
    if (drive_index != 0 || !g_disk) return ATA_STATUS_NO_DEVICE;
    ++g_flush_count;
    return ATA_STATUS_OK;
}

static void build_install_image(void) {
    memset(g_module_image, 0, sizeof(g_module_image));
    memcpy(g_module_image + 1024U, "set default=0\n", sizeof("set default=0\n") - 1U);
    memcpy(g_module_image + 2048U, "set default=0\n", sizeof("set default=0\n") - 1U);
    memcpy(g_module_image + TEST_BOUNDARY_DEFAULT_VALUE_OFFSET -
           (sizeof("set default=") - 1U), "set default=0\n", sizeof("set default=0\n") - 1U);
    uint8_t* pvd = g_module_image + (size_t)COS_INSTALL_PVD_SECTOR * ATA_SECTOR_SIZE;
    pvd[0] = 1;
    memcpy(pvd + 1, "CD001", 5);
    pvd[6] = 1;
    memcpy(pvd + COS_INSTALL_PVD_ID_OFFSET, COS_INSTALL_VOLUME_ID,
           sizeof(COS_INSTALL_VOLUME_ID) - 1U);
}

static void set_multiboot2_module(void) {
    const char command_line[] = "c_os-install-image";
    uint8_t* info = (uint8_t*)g_multiboot_info;
    memset(info, 0, sizeof(g_multiboot_info));
    uint32_t offset = 8U;
    uint32_t module_size = 16U + sizeof(command_line);
    uint32_t padded_module_size = (module_size + 7U) & ~7U;
    uint32_t* module = (uint32_t*)(info + offset);
    module[0] = 3U;
    module[1] = module_size;
    module[2] = (uint32_t)(uintptr_t)g_module_image;
    module[3] = (uint32_t)(uintptr_t)(g_module_image + sizeof(g_module_image));
    memcpy(info + offset + 16U, command_line, sizeof(command_line));
    offset += padded_module_size;
    uint32_t* end = (uint32_t*)(info + offset);
    end[0] = 0;
    end[1] = 8;
    offset += 8U;
    *(uint32_t*)info = offset;
    *(uint32_t*)(info + 4U) = 0;
}

static void scan_to_completion(void) {
    for (uint32_t i = 0; i < g_disk_sectors / 255U + 4U &&
         system_install_get_state() == SYSTEM_INSTALL_SCANNING; ++i) {
        system_install_scan_step();
    }
}

static bool bytes_are_zero(const uint8_t* bytes, size_t size) {
    if (!bytes) return false;
    for (size_t i = 0; i < size; ++i) {
        if (bytes[i] != 0) return false;
    }
    return true;
}

int main(void) {
    g_disk = (uint8_t*)calloc(1, TEST_DISK_BYTES);
    REQUIRE(g_disk != NULL, 1);
    build_install_image();
    set_multiboot2_module();
    REQUIRE((uintptr_t)g_module_image <= UINT32_MAX, 2);

    system_install_capture_multiboot(MULTIBOOT2_BOOTLOADER_MAGIC,
                                     (uint32_t)(uintptr_t)g_multiboot_info);
    REQUIRE(system_install_media_available(), 3);
    REQUIRE(system_install_media_size() == TEST_IMAGE_BYTES, 4);
    REQUIRE(system_install_reserved_memory_end() ==
            (uintptr_t)(g_module_image + sizeof(g_module_image)), 5);
    uint32_t data_start = 0;
    uint32_t data_sectors = 0;
    REQUIRE(!system_install_disk_layout(0, &data_start, &data_sectors), 6);

    /* The safety scan must reach the last sector before it permits a write. */
    g_disk[(size_t)(g_disk_sectors - 1U) * ATA_SECTOR_SIZE + 17U] = 0xA5;
    g_write_count = 0;
    system_install_scan_start(0);
    scan_to_completion();
    REQUIRE(system_install_get_state() == SYSTEM_INSTALL_NOT_BLANK, 7);
    REQUIRE(system_install_get_progress() < 100U, 8);
    REQUIRE(g_write_count == 0, 9);

    memset(g_disk, 0, TEST_DISK_BYTES);
    system_install_scan_start(0);
    scan_to_completion();
    REQUIRE(system_install_get_state() == SYSTEM_INSTALL_READY, 10);
    REQUIRE(system_install_get_progress() == 100U, 11);

    /* A sector changed after the scan must still stop before the first write. */
    g_disk[(size_t)5U * ATA_SECTOR_SIZE + 17U] = 0x5A;
    REQUIRE(system_install_begin(0, SYSTEM_INSTALL_ARCH_X86_64), 12);
    system_install_write_step();
    REQUIRE(system_install_get_state() == SYSTEM_INSTALL_FAILED, 13);
    REQUIRE(g_write_count == 0, 14);

    memset(g_disk, 0, TEST_DISK_BYTES);
    system_install_scan_start(0);
    scan_to_completion();
    REQUIRE(system_install_get_state() == SYSTEM_INSTALL_READY, 15);
    g_write_count = 0;
    REQUIRE(system_install_begin(0, SYSTEM_INSTALL_ARCH_X86_64), 16);
    REQUIRE(system_install_get_state() == SYSTEM_INSTALL_WRITING, 17);
    for (uint32_t i = 0; i < 8U &&
         system_install_get_state() == SYSTEM_INSTALL_WRITING; ++i) {
        system_install_write_step();
    }
    REQUIRE(system_install_get_state() == SYSTEM_INSTALL_COMPLETE, 18);
    REQUIRE(system_install_get_progress() == 100U, 19);
    REQUIRE(g_last_write_lba == 0U, 20); /* The boot sector is the final write. */
    REQUIRE(g_flush_count == 1U && g_boot_write_after_flush, 37);
    REQUIRE(g_disk[TEST_DEFAULT_VALUE_OFFSET] == '1', 21);
    REQUIRE(g_disk[TEST_SECOND_DEFAULT_VALUE_OFFSET] == '1', 33);
    REQUIRE(g_disk[TEST_BOUNDARY_DEFAULT_VALUE_OFFSET] == '1', 35);
    REQUIRE(memcmp(g_disk + (size_t)COS_INSTALL_PVD_SECTOR * ATA_SECTOR_SIZE +
                   COS_INSTALL_PVD_ID_OFFSET, COS_INSTALL_VOLUME_ID,
                   sizeof(COS_INSTALL_VOLUME_ID) - 1U) == 0, 22);
    REQUIRE(system_install_disk_layout(0, &data_start, &data_sectors), 23);
    REQUIRE(data_start == COS_INSTALL_DATA_START_LBA, 24);
    REQUIRE(data_sectors == COS_INSTALL_DATA_SECTORS, 25);
    REQUIRE(bytes_are_zero(g_disk + (size_t)data_start * ATA_SECTOR_SIZE,
                           (size_t)data_sectors * ATA_SECTOR_SIZE), 32);

    /* i386 selection leaves GRUB's default entry at zero. */
    memset(g_disk, 0, TEST_DISK_BYTES);
    system_install_scan_start(0);
    scan_to_completion();
    REQUIRE(system_install_get_state() == SYSTEM_INSTALL_READY, 22);
    REQUIRE(system_install_begin(0, SYSTEM_INSTALL_ARCH_I386), 23);
    for (uint32_t i = 0; i < 8U &&
         system_install_get_state() == SYSTEM_INSTALL_WRITING; ++i) {
        system_install_write_step();
    }
    REQUIRE(system_install_get_state() == SYSTEM_INSTALL_COMPLETE, 26);
    REQUIRE(g_disk[TEST_DEFAULT_VALUE_OFFSET] == '0', 27);
    REQUIRE(g_disk[TEST_SECOND_DEFAULT_VALUE_OFFSET] == '0', 34);
    REQUIRE(g_disk[TEST_BOUNDARY_DEFAULT_VALUE_OFFSET] == '0', 36);

    /* Small devices are rejected before any read or write begins. */
    g_write_count = 0;
    g_disk_sectors = COS_INSTALL_MIN_DISK_SECTORS - 1U;
    system_install_scan_start(0);
    REQUIRE(system_install_get_state() == SYSTEM_INSTALL_TOO_SMALL, 28);
    REQUIRE(g_write_count == 0, 29);

    /* LBA48 disks beyond the fully addressable LBA28 range are refused. */
    g_disk_sectors = COS_INSTALL_MIN_DISK_SECTORS;
    g_disk_capacity = (uint64_t)ATA_LBA28_MAX_SECTORS + 1U;
    system_install_scan_start(0);
    REQUIRE(system_install_get_state() == SYSTEM_INSTALL_UNSUPPORTED_SIZE, 30);
    REQUIRE(g_write_count == 0, 31);

    free(g_disk);
    puts("System install safety scan, architecture selection, image verification, and layout tests passed.");
    return 0;
}
