#include "ata.h"

#include <stdio.h>

#define TEST_DISK_SECTORS 1024U
#define ATA_DRQ 0x08U
#define ATA_READY 0x40U
#define ATA_ERROR 0x01U
#define ATA_BUSY 0x80U

static uint8_t g_disk[TEST_DISK_SECTORS * ATA_SECTOR_SIZE];
static uint16_t g_identify[256];
static bool g_present = true;
static bool g_fail_next_command;
static uint8_t g_selected_device;
static uint8_t g_registers[8];
static uint8_t g_status;
static uint8_t g_command;
static uint32_t g_flush_count;
static uint32_t g_flush_busy_polls;
static uint32_t g_next_flush_busy_polls;
static uint32_t g_current_lba;
static uint32_t g_sectors_left;
static uint32_t g_word_index;

static void bytes_set(uint8_t* bytes, uint8_t value, uint32_t size) {
    for (uint32_t i = 0; i < size; ++i) bytes[i] = value;
}

static bool bytes_equal(const uint8_t* a, const uint8_t* b, uint32_t size) {
    for (uint32_t i = 0; i < size; ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

static void load_lba(void) {
    g_current_lba = (uint32_t)g_registers[3] |
        ((uint32_t)g_registers[4] << 8) |
        ((uint32_t)g_registers[5] << 16) |
        ((uint32_t)(g_registers[6] & 0x0FU) << 24);
    g_sectors_left = g_registers[2];
    if (g_sectors_left == 0) g_sectors_left = 256;
    g_word_index = 0;
}

static void finish_sector(void) {
    ++g_current_lba;
    --g_sectors_left;
    g_word_index = 0;
    if (g_sectors_left == 0) g_status = ATA_READY;
    else g_status = ATA_READY | ATA_DRQ;
}

uint8_t ata_test_inb(uint16_t port) {
    if (port == 0x1F7U || port == 0x3F6U) {
        if (!g_present || g_selected_device != 0) return 0;
        if (g_flush_busy_polls) {
            --g_flush_busy_polls;
            if (!g_flush_busy_polls) g_status = ATA_READY;
            return ATA_BUSY;
        }
        return g_status;
    }
    return 0;
}

uint16_t ata_test_inw(uint16_t port) {
    if (port != 0x1F0U || !g_present || g_selected_device != 0) return 0;
    if (g_command == 0xECU) {
        if (g_word_index >= 256U) return 0;
        uint16_t value = g_identify[g_word_index++];
        if (g_word_index == 256U) g_status = ATA_READY;
        return value;
    }
    if (g_command == 0x20U && (g_status & ATA_DRQ) &&
        g_current_lba < TEST_DISK_SECTORS && g_word_index < ATA_SECTOR_SIZE / 2U) {
        uint32_t offset = g_current_lba * ATA_SECTOR_SIZE + g_word_index * 2U;
        uint16_t value = (uint16_t)g_disk[offset] |
            (uint16_t)((uint16_t)g_disk[offset + 1U] << 8);
        if (++g_word_index == ATA_SECTOR_SIZE / 2U) finish_sector();
        return value;
    }
    return 0;
}

void ata_test_outb(uint16_t port, uint8_t value) {
    if (port < 0x1F0U || port > 0x1F7U) return;
    uint8_t reg = (uint8_t)(port - 0x1F0U);
    if (reg == 6U) {
        g_registers[6] = value;
        g_selected_device = (value & 0x10U) ? 1U : 0U;
        g_status = (g_present && g_selected_device == 0) ? ATA_READY : 0;
        return;
    }
    if (reg == 7U) {
        g_command = value;
        if (!g_present || g_selected_device != 0) {
            g_status = 0;
            return;
        }
        if (g_fail_next_command) {
            g_fail_next_command = false;
            g_status = ATA_READY | ATA_ERROR;
            return;
        }
        if (value == 0xECU) {
            g_word_index = 0;
            g_status = ATA_READY | ATA_DRQ;
        } else if (value == 0x20U || value == 0x30U) {
            load_lba();
            if (g_current_lba >= TEST_DISK_SECTORS ||
                g_sectors_left > TEST_DISK_SECTORS - g_current_lba) {
                g_status = ATA_READY | ATA_ERROR;
            } else {
                g_status = ATA_READY | ATA_DRQ;
            }
        } else if (value == 0xE7U) {
            ++g_flush_count;
            g_status = ATA_READY;
            g_flush_busy_polls = g_next_flush_busy_polls;
            g_next_flush_busy_polls = 0;
        } else {
            g_status = ATA_READY | ATA_ERROR;
        }
        return;
    }
    g_registers[reg] = value;
}

void ata_test_outw(uint16_t port, uint16_t value) {
    if (port != 0x1F0U || !g_present || g_selected_device != 0 ||
        g_command != 0x30U || !(g_status & ATA_DRQ) ||
        g_current_lba >= TEST_DISK_SECTORS || g_word_index >= ATA_SECTOR_SIZE / 2U) {
        return;
    }
    uint32_t offset = g_current_lba * ATA_SECTOR_SIZE + g_word_index * 2U;
    g_disk[offset] = (uint8_t)value;
    g_disk[offset + 1U] = (uint8_t)(value >> 8);
    if (++g_word_index == ATA_SECTOR_SIZE / 2U) finish_sector();
}

void ata_test_io_wait(void) {}

#define REQUIRE(condition, code) do { if (!(condition)) return (code); } while (0)

int main(void) {
    uint8_t write_buffer[3U * ATA_SECTOR_SIZE];
    uint8_t read_buffer[3U * ATA_SECTOR_SIZE];
    static uint8_t large_write[256U * ATA_SECTOR_SIZE];
    static uint8_t large_read[256U * ATA_SECTOR_SIZE];

    for (uint32_t i = 0; i < 256U; ++i) g_identify[i] = 0;
    g_identify[49] = (1U << 9);
    g_identify[60] = TEST_DISK_SECTORS;
    g_identify[61] = 0;
    g_identify[83] = (1U << 14) | (1U << 12);
    g_identify[27] = 0x5145U;
    g_identify[28] = 0x4D55U;
    g_identify[29] = 0x2020U;

    for (uint32_t i = 0; i < sizeof(write_buffer); ++i) {
        write_buffer[i] = (uint8_t)(i * 13U + 7U);
    }
    for (uint32_t i = 0; i < sizeof(large_write); ++i) {
        large_write[i] = (uint8_t)(i * 29U + (i >> 8));
    }

    ata_init();
    REQUIRE(ata_get_drive_count() == 1, 1);
    const ata_drive_t* drive = ata_get_drive(0);
    REQUIRE(drive != NULL && drive->sector_count == TEST_DISK_SECTORS, 2);
    REQUIRE(drive->capacity_sectors == TEST_DISK_SECTORS, 3);
    REQUIRE(drive->flush_cache_supported, 4);

    /* Keep the full ATA IDENTIFY capacity so installers can refuse an
       unscannable LBA48 tail instead of treating it as a blank disk. */
    g_identify[83] |= (1U << 10);
    g_identify[100] = 0x3456U;
    g_identify[101] = 1U;
    ata_init();
    drive = ata_get_drive(0);
    REQUIRE(drive != NULL && drive->sector_count == TEST_DISK_SECTORS, 5);
    REQUIRE(drive->capacity_sectors == 0x00013456ULL, 6);
    g_identify[83] &= (uint16_t)~(1U << 10);
    g_identify[100] = TEST_DISK_SECTORS + 1U;
    g_identify[101] = 0;
    ata_init();
    drive = ata_get_drive(0);
    REQUIRE(drive != NULL && drive->capacity_sectors == 0, 7);
    g_identify[100] = 0;
    ata_init();

    ata_status_t write_status = ata_write_sectors(0, 17, 3, write_buffer);
    if (write_status != ATA_STATUS_OK) {
        fprintf(stderr, "ATA write status: %s\\n", ata_status_string(write_status));
        return 4;
    }
    REQUIRE(g_flush_count == 1, 5);
    bytes_set(read_buffer, 0, sizeof(read_buffer));
    REQUIRE(ata_read_sectors(0, 17, 3, read_buffer) == ATA_STATUS_OK, 6);
    REQUIRE(bytes_equal(write_buffer, read_buffer, sizeof(read_buffer)), 7);

    /* Bulk writes defer the potentially slow cache flush until the transaction is ready. */
    REQUIRE(ata_write_sectors_unflushed(0, 20, 3, write_buffer) == ATA_STATUS_OK, 8);
    REQUIRE(g_flush_count == 1, 9);
    /* Flushes can remain BSY longer than ordinary data phases. */
    g_next_flush_busy_polls = 1000001U;
    REQUIRE(ata_flush_cache(0) == ATA_STATUS_OK, 10);
    REQUIRE(g_flush_busy_polls == 0, 24);
    REQUIRE(g_flush_count == 2, 11);
    REQUIRE(ata_read_sectors(0, 20, 3, read_buffer) == ATA_STATUS_OK, 12);
    REQUIRE(bytes_equal(write_buffer, read_buffer, sizeof(read_buffer)), 13);

    /* The public API splits a 256-sector transfer into legal LBA28 commands. */
    REQUIRE(ata_write_sectors(0, 100, 256, large_write) == ATA_STATUS_OK, 14);
    REQUIRE(g_flush_count == 3, 15);
    REQUIRE(ata_read_sectors(0, 100, 256, large_read) == ATA_STATUS_OK, 16);
    REQUIRE(bytes_equal(large_write, large_read, sizeof(large_write)), 17);
    REQUIRE(ata_read_sectors(0, TEST_DISK_SECTORS, 1, read_buffer) == ATA_STATUS_OUT_OF_RANGE, 18);
    REQUIRE(ata_read_sectors(0, 0, 0, read_buffer) == ATA_STATUS_INVALID_ARGUMENT, 19);
    REQUIRE(ata_write_sectors(0, 0, 1, NULL) == ATA_STATUS_INVALID_ARGUMENT, 20);

    g_fail_next_command = true;
    REQUIRE(ata_read_sectors(0, 1, 1, read_buffer) == ATA_STATUS_DEVICE_ERROR, 21);

    g_present = false;
    ata_init();
    REQUIRE(ata_get_drive_count() == 0, 22);
    REQUIRE(ata_read_sectors(0, 0, 1, read_buffer) == ATA_STATUS_NO_DEVICE, 23);
    return 0;
}
