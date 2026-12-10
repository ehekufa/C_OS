#include "storage.h"
#include "pmm.h"
#include "vfs.h"
#include "string.h"

#include <stdlib.h>

#define TEST_DISK_SECTORS 8192U
#define TEST_DISK_BYTES (TEST_DISK_SECTORS * ATA_SECTOR_SIZE)
#define REQUIRE(condition, code) do { if (!(condition)) return (code); } while (0)

static uint8_t g_disk[TEST_DISK_BYTES];
static bool g_device_present = true;
static bool g_fail_next_write;
static uint32_t g_reported_sector_count = TEST_DISK_SECTORS;
static uint32_t g_max_scan_read_sectors;
static ata_drive_t g_fake_drive = {
    0x1F0U, 0x3F6U, 0, 0, TEST_DISK_SECTORS, true,
    "Hosted fake ATA disk", TEST_DISK_SECTORS
};

void* kmalloc(size_t size) {
    return malloc(size);
}

void* kcalloc(size_t count, size_t size) {
    if (size && count > SIZE_MAX / size) return NULL;
    size_t total = count * size;
    void* result = malloc(total);
    if (result) memset(result, 0, total);
    return result;
}

void* krealloc(void* ptr, size_t size) {
    return realloc(ptr, size);
}

void kfree(void* ptr) {
    free(ptr);
}

void ata_init(void) {}

int ata_get_drive_count(void) {
    return g_device_present ? 1 : 0;
}

const ata_drive_t* ata_get_drive(int index) {
    if (!g_device_present || index != 0) return NULL;
    g_fake_drive.sector_count = g_reported_sector_count;
    g_fake_drive.capacity_sectors = g_reported_sector_count;
    return &g_fake_drive;
}

ata_status_t ata_read_sectors(int drive_index, uint32_t lba, uint32_t count, void* buffer) {
    if (!g_device_present || drive_index != 0) return ATA_STATUS_NO_DEVICE;
    if (!buffer || count == 0) return ATA_STATUS_INVALID_ARGUMENT;
    if (lba >= g_reported_sector_count || count > g_reported_sector_count - lba) {
        return ATA_STATUS_OUT_OF_RANGE;
    }
    if (storage_get_state() == STORAGE_STATE_SCANNING &&
        count > g_max_scan_read_sectors)
        g_max_scan_read_sectors = count;
    memcpy(buffer, g_disk + (size_t)lba * ATA_SECTOR_SIZE,
           (size_t)count * ATA_SECTOR_SIZE);
    return ATA_STATUS_OK;
}

ata_status_t ata_write_sectors(int drive_index, uint32_t lba, uint32_t count,
                               const void* buffer) {
    if (!g_device_present || drive_index != 0) return ATA_STATUS_NO_DEVICE;
    if (!buffer || count == 0) return ATA_STATUS_INVALID_ARGUMENT;
    if (lba >= g_reported_sector_count || count > g_reported_sector_count - lba) {
        return ATA_STATUS_OUT_OF_RANGE;
    }
    if (g_fail_next_write) {
        g_fail_next_write = false;
        return ATA_STATUS_DEVICE_ERROR;
    }
    memcpy(g_disk + (size_t)lba * ATA_SECTOR_SIZE, buffer,
           (size_t)count * ATA_SECTOR_SIZE);
    return ATA_STATUS_OK;
}

ata_status_t ata_write_sectors_unflushed(int drive_index, uint32_t lba,
                                         uint32_t count, const void* buffer) {
    return ata_write_sectors(drive_index, lba, count, buffer);
}

ata_status_t ata_flush_cache(int drive_index) {
    return !g_device_present || drive_index != 0
        ? ATA_STATUS_NO_DEVICE : ATA_STATUS_OK;
}

const char* ata_status_string(ata_status_t status) {
    return status == ATA_STATUS_OK ? "ok" : "mock ATA error";
}

static void reset_boot_async(void) {
    vfs_init();
    storage_init();
}

static void finish_storage_scan(void) {
    while (storage_get_state() == STORAGE_STATE_SCANNING) storage_poll();
}

static void reset_boot(void) {
    reset_boot_async();
    finish_storage_scan();
}

int main(void) {
    static const char saved_text[] = "persistent text after reboot";
    static const char saved_locale[] =
        "LANG=ru_RU.UTF-8\nREGION=RU\nKEYBOARD=ru\nPROFILE_NAME=User\n";
    static const char saved_theme[] = "DARK_MODE=1\nACCENT=3\nWALLPAPER=2\n";
    static const uint8_t saved_blob[] = {
        0x00, 0x41, 0x00, 0xFF, 0x7E, 0x13, 0x00, 0x99,
        0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27
    };
    static const char updated_text[] = "new generation that will be corrupted";

    memset(g_disk, 0, sizeof(g_disk));
    g_device_present = true;
    g_reported_sector_count = TEST_DISK_SECTORS;
    reset_boot_async();
    REQUIRE(storage_get_state() == STORAGE_STATE_SCANNING, 101);
    storage_poll();
    REQUIRE(storage_get_state() == STORAGE_STATE_SCANNING, 102);
    REQUIRE(g_max_scan_read_sectors == 16U, 103);
    finish_storage_scan();
    REQUIRE(storage_get_state() == STORAGE_STATE_BLANK, 1);
    REQUIRE(storage_can_persist(), 2);
    REQUIRE(!vfs_is_dirty(), 3);

    int home = vfs_resolve("/home/user", 0);
    REQUIRE(home >= 0, 4);
    int text_idx = vfs_create_file(home, "persist.txt", saved_text);
    REQUIRE(text_idx >= 0, 5);
    REQUIRE(storage_get_state() == STORAGE_STATE_MOUNTED, 6);
    REQUIRE(storage_get_generation() == 1, 7);
    REQUIRE(!vfs_is_dirty(), 8);

    int etc = vfs_resolve("/etc", 0);
    REQUIRE(etc >= 0, 9);
    REQUIRE(vfs_create_file(etc, "locale.conf", saved_locale) >= 0, 10);
    REQUIRE(vfs_create_file(etc, "appearance.conf", saved_theme) >= 0, 11);

    int folder = vfs_mkdir(home, "SavedData");
    REQUIRE(folder >= 0, 12);
    int blob_idx = vfs_create_blob(folder, "payload.bin", saved_blob, sizeof(saved_blob));
    REQUIRE(blob_idx >= 0, 13);
    REQUIRE(storage_get_generation() == 5, 14);

    int remove_idx = vfs_create_file(home, "remove-on-reboot.txt", "temporary");
    REQUIRE(remove_idx >= 0, 15);
    REQUIRE(vfs_delete(remove_idx), 16);
    uint32_t saved_generation = storage_get_generation();
    REQUIRE(saved_generation == 7, 17);

    /* Simulate a cold reboot: the block device stays, RAM VFS is rebuilt. */
    reset_boot();
    REQUIRE(storage_get_state() == STORAGE_STATE_MOUNTED, 18);
    REQUIRE(storage_get_generation() == saved_generation, 19);
    text_idx = vfs_resolve("/home/user/persist.txt", 0);
    const vfs_node_t* text_node = vfs_get_node(text_idx);
    REQUIRE(text_node && text_node->size == sizeof(saved_text) - 1U, 20);
    REQUIRE(memcmp(text_node->data, saved_text, sizeof(saved_text)) == 0, 21);
    const vfs_node_t* locale_node = vfs_get_node(vfs_resolve("/etc/locale.conf", 0));
    REQUIRE(locale_node && locale_node->size == sizeof(saved_locale) - 1U, 22);
    REQUIRE(memcmp(locale_node->data, saved_locale, sizeof(saved_locale)) == 0, 23);
    const vfs_node_t* theme_node = vfs_get_node(vfs_resolve("/etc/appearance.conf", 0));
    REQUIRE(theme_node && theme_node->size == sizeof(saved_theme) - 1U, 24);
    REQUIRE(memcmp(theme_node->data, saved_theme, sizeof(saved_theme)) == 0, 25);
    REQUIRE(vfs_resolve("/home/user/SavedData", 0) >= 0, 26);
    blob_idx = vfs_resolve("/home/user/SavedData/payload.bin", 0);
    const vfs_node_t* blob_node = vfs_get_node(blob_idx);
    REQUIRE(blob_node && blob_node->size == sizeof(saved_blob), 27);
    REQUIRE((blob_node->flags & VFS_NODE_FLAG_BINARY) != 0, 28);
    REQUIRE(memcmp(blob_node->data, saved_blob, sizeof(saved_blob)) == 0, 29);
    REQUIRE(vfs_resolve("/home/user/remove-on-reboot.txt", 0) < 0, 30);

    /* A torn newest slot must fall back to the previous committed snapshot. */
    text_idx = vfs_resolve("/home/user/persist.txt", 0);
    REQUIRE(text_idx >= 0 && vfs_write_file(text_idx, updated_text, sizeof(updated_text) - 1U), 31);
    REQUIRE(storage_get_generation() == saved_generation + 1U, 32);
    const uint32_t slot_b_start = 3U + (TEST_DISK_SECTORS - 3U) / 2U;
    g_disk[(size_t)slot_b_start * ATA_SECTOR_SIZE] ^= 0x80U; /* Break newest slot CRC. */
    reset_boot();
    REQUIRE(storage_get_state() == STORAGE_STATE_MOUNTED, 33);
    REQUIRE(storage_get_generation() == saved_generation, 34);
    text_idx = vfs_resolve("/home/user/persist.txt", 0);
    text_node = vfs_get_node(text_idx);
    REQUIRE(text_node && text_node->size == sizeof(saved_text) - 1U, 35);
    REQUIRE(memcmp(text_node->data, saved_text, sizeof(saved_text)) == 0, 36);

    /* Unrecognized data anywhere on the bounded blank-disk scan is never overwritten. */
    memset(g_disk, 0, sizeof(g_disk));
    g_disk[0] = 0xEB;
    reset_boot();
    REQUIRE(storage_get_state() == STORAGE_STATE_UNRECOGNIZED, 37);
    uint8_t first_byte = g_disk[0];
    home = vfs_resolve("/home/user", 0);
    REQUIRE(vfs_create_file(home, "ram-only.txt", "not written") >= 0, 38);
    REQUIRE(!vfs_sync() && vfs_is_dirty(), 39);
    REQUIRE(g_disk[0] == first_byte, 40);

    /* A disk with an empty partition-table area but data later is not blank. */
    memset(g_disk, 0, sizeof(g_disk));
    g_disk[2048U * ATA_SECTOR_SIZE + 19U] = 0x5A;
    reset_boot();
    REQUIRE(storage_get_state() == STORAGE_STATE_UNRECOGNIZED, 41);
    REQUIRE(g_disk[2048U * ATA_SECTOR_SIZE + 19U] == 0x5A, 42);
    REQUIRE(!storage_can_persist(), 43);

    /* Large blank disks are left untouched rather than scanned at boot. */
    memset(g_disk, 0, sizeof(g_disk));
    g_reported_sector_count = (64U * 1024U * 1024U) / ATA_SECTOR_SIZE + 1U;
    reset_boot();
    REQUIRE(storage_get_state() == STORAGE_STATE_UNRECOGNIZED, 44);
    REQUIRE(!storage_can_persist(), 45);

    /* Device absence and undersized ATA media remain non-writable. */
    g_device_present = false;
    reset_boot();
    REQUIRE(storage_get_state() == STORAGE_STATE_NO_DEVICE, 46);
    REQUIRE(!storage_can_persist(), 47);
    g_device_present = true;
    g_reported_sector_count = 128;
    reset_boot();
    REQUIRE(storage_get_state() == STORAGE_STATE_UNSUPPORTED_DEVICE, 48);
    REQUIRE(!storage_can_persist(), 49);

    return 0;
}
