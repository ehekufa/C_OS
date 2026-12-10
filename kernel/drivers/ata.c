#include "ata.h"

#ifdef ATA_PIO_TEST
extern uint8_t ata_test_inb(uint16_t port);
extern uint16_t ata_test_inw(uint16_t port);
extern void ata_test_outb(uint16_t port, uint8_t value);
extern void ata_test_outw(uint16_t port, uint16_t value);
extern void ata_test_io_wait(void);
#define inb       ata_test_inb
#define inw       ata_test_inw
#define outb      ata_test_outb
#define outw      ata_test_outw
#define io_wait   ata_test_io_wait
#else
#include "io.h"
#endif

#define ATA_REG_DATA       0U
#define ATA_REG_ERROR      1U
#define ATA_REG_FEATURES   1U
#define ATA_REG_SECCOUNT0  2U
#define ATA_REG_LBA0       3U
#define ATA_REG_LBA1       4U
#define ATA_REG_LBA2       5U
#define ATA_REG_HDDEVSEL   6U
#define ATA_REG_COMMAND    7U
#define ATA_REG_STATUS     7U

#define ATA_SR_ERR   0x01U
#define ATA_SR_DRQ   0x08U
#define ATA_SR_DF    0x20U
#define ATA_SR_DRDY  0x40U
#define ATA_SR_BSY   0x80U

#define ATA_CMD_READ_PIO       0x20U
#define ATA_CMD_WRITE_PIO      0x30U
#define ATA_CMD_IDENTIFY       0xECU
#define ATA_CMD_FLUSH_CACHE    0xE7U

#define ATA_CONTROL_NIEN       0x02U
#define ATA_POLL_LIMIT         1000000U
/* Flushing a host-backed QEMU disk can take much longer than a data phase. */
#define ATA_FLUSH_POLL_LIMIT   30000000U
#define ATA_SECTORS_PER_CMD    255U

struct ata_channel_ports {
    uint16_t io_base;
    uint16_t control_base;
};

static const struct ata_channel_ports g_channels[2] = {
    {0x1F0U, 0x3F6U},
    {0x170U, 0x376U}
};

static ata_drive_t g_drives[ATA_MAX_DRIVES];
static int g_drive_count;
static bool g_initialized;
static volatile bool g_io_busy;

static void delay_400ns(const ata_drive_t* drive) {
    (void)inb(drive->control_base);
    (void)inb(drive->control_base);
    (void)inb(drive->control_base);
    (void)inb(drive->control_base);
}

static ata_status_t wait_not_busy_with_limit(const ata_drive_t* drive,
                                             uint8_t* last_status,
                                             uint32_t poll_limit) {
    for (uint32_t spins = 0; spins < poll_limit; ++spins) {
        uint8_t status = inb((uint16_t)(drive->io_base + ATA_REG_STATUS));
        if (status == 0 || status == 0xFFU) return ATA_STATUS_NO_DEVICE;
        if (status & ATA_SR_BSY) continue;
        if (last_status) *last_status = status;
        if (status & (ATA_SR_ERR | ATA_SR_DF)) return ATA_STATUS_DEVICE_ERROR;
        return ATA_STATUS_OK;
    }
    return ATA_STATUS_TIMEOUT;
}

static ata_status_t wait_not_busy(const ata_drive_t* drive, uint8_t* last_status) {
    return wait_not_busy_with_limit(drive, last_status, ATA_POLL_LIMIT);
}

static ata_status_t wait_data_request(const ata_drive_t* drive) {
    for (uint32_t spins = 0; spins < ATA_POLL_LIMIT; ++spins) {
        uint8_t status = inb((uint16_t)(drive->io_base + ATA_REG_STATUS));
        if (status == 0 || status == 0xFFU) return ATA_STATUS_NO_DEVICE;
        if (status & ATA_SR_BSY) continue;
        if (status & (ATA_SR_ERR | ATA_SR_DF)) return ATA_STATUS_DEVICE_ERROR;
        if (status & ATA_SR_DRQ) return ATA_STATUS_OK;
    }
    return ATA_STATUS_TIMEOUT;
}

static ata_status_t wait_command_complete_with_limit(const ata_drive_t* drive,
                                                     uint32_t poll_limit) {
    uint8_t status = 0;
    ata_status_t result = wait_not_busy_with_limit(drive, &status, poll_limit);
    if (result != ATA_STATUS_OK) return result;
    if (status & ATA_SR_DRQ) return ATA_STATUS_DEVICE_ERROR;
    return ATA_STATUS_OK;
}

static ata_status_t wait_command_complete(const ata_drive_t* drive) {
    return wait_command_complete_with_limit(drive, ATA_POLL_LIMIT);
}

static void select_device(const ata_drive_t* drive, bool lba, uint32_t address) {
    uint8_t value = (uint8_t)(0xA0U | (drive->device ? 0x10U : 0U));
    if (lba) {
        value = (uint8_t)(0xE0U | (drive->device ? 0x10U : 0U) |
                          ((address >> 24) & 0x0FU));
    }
    outb((uint16_t)(drive->io_base + ATA_REG_HDDEVSEL), value);
    delay_400ns(drive);
}

static void set_lba28_task_file(const ata_drive_t* drive, uint32_t lba,
                                uint8_t sector_count) {
    outb((uint16_t)(drive->io_base + ATA_REG_SECCOUNT0), sector_count);
    outb((uint16_t)(drive->io_base + ATA_REG_LBA0), (uint8_t)lba);
    outb((uint16_t)(drive->io_base + ATA_REG_LBA1), (uint8_t)(lba >> 8));
    outb((uint16_t)(drive->io_base + ATA_REG_LBA2), (uint8_t)(lba >> 16));
}

static void identify_model(const uint16_t identify[256], char model[41]) {
    size_t out = 0;
    for (unsigned int i = 27; i <= 46 && out + 1U < 41U; ++i) {
        model[out++] = (char)(identify[i] >> 8);
        model[out++] = (char)(identify[i] & 0xFFU);
    }
    while (out && model[out - 1U] == ' ') --out;
    model[out] = '\0';

    size_t first = 0;
    while (model[first] == ' ') ++first;
    if (first != 0) {
        size_t i = 0;
        while (model[first + i]) {
            model[i] = model[first + i];
            ++i;
        }
        model[i] = '\0';
    }
}

static bool probe_drive(uint8_t channel, uint8_t device, ata_drive_t* result) {
    if (!result || channel >= 2 || device >= 2) return false;

    ata_drive_t candidate;
    candidate.io_base = g_channels[channel].io_base;
    candidate.control_base = g_channels[channel].control_base;
    candidate.channel = channel;
    candidate.device = device;
    candidate.sector_count = 0;
    candidate.flush_cache_supported = false;
    candidate.model[0] = '\0';
    candidate.capacity_sectors = 0;

    uint16_t identify[256];
    for (unsigned int i = 0; i < 256; ++i) identify[i] = 0;

    outb(candidate.control_base, ATA_CONTROL_NIEN);
    select_device(&candidate, false, 0);
    outb((uint16_t)(candidate.io_base + ATA_REG_SECCOUNT0), 0);
    outb((uint16_t)(candidate.io_base + ATA_REG_LBA0), 0);
    outb((uint16_t)(candidate.io_base + ATA_REG_LBA1), 0);
    outb((uint16_t)(candidate.io_base + ATA_REG_LBA2), 0);
    outb((uint16_t)(candidate.io_base + ATA_REG_COMMAND), ATA_CMD_IDENTIFY);

    uint8_t status = inb((uint16_t)(candidate.io_base + ATA_REG_STATUS));
    if (status == 0 || status == 0xFFU) return false;

    ata_status_t wait_result = wait_data_request(&candidate);
    if (wait_result != ATA_STATUS_OK) return false; /* ATAPI and non-ATA devices are not used. */

    for (unsigned int i = 0; i < 256; ++i) {
        identify[i] = inw((uint16_t)(candidate.io_base + ATA_REG_DATA));
    }
    if (wait_command_complete(&candidate) != ATA_STATUS_OK) return false;

    /* Word 49 bit 9 advertises LBA; words 60-61 contain the LBA28 sector count. */
    if ((identify[49] & (1U << 9)) == 0) return false;
    uint32_t sectors = (uint32_t)identify[60] | ((uint32_t)identify[61] << 16);
    if (sectors == 0) return false;
    if (sectors > ATA_LBA28_MAX_SECTORS) sectors = ATA_LBA28_MAX_SECTORS;

    candidate.sector_count = sectors;
    const bool identify_83_valid = (identify[83] & 0xC000U) == 0x4000U;
    uint64_t lba48_sectors = (uint64_t)identify[100] |
        ((uint64_t)identify[101] << 16) |
        ((uint64_t)identify[102] << 32) |
        ((uint64_t)identify[103] << 48);
    if (identify_83_valid && (identify[83] & (1U << 10)) != 0) {
        /* A zero LBA48 count is unknown; the installer must not assume it is LBA28-sized. */
        candidate.capacity_sectors = lba48_sectors;
    } else if (lba48_sectors != 0) {
        /* Reserved/inconsistent capacity words are treated as unknown for write safety. */
        candidate.capacity_sectors = 0;
    } else {
        candidate.capacity_sectors = sectors;
    }
    /* ATA word 83 bit 12 is FLUSH CACHE support when the word is valid. */
    candidate.flush_cache_supported =
        identify_83_valid && (identify[83] & (1U << 12)) != 0;
    identify_model(identify, candidate.model);
    *result = candidate;
    return true;
}

void ata_init(void) {
    g_drive_count = 0;
    g_initialized = false;
    g_io_busy = false;
    for (int i = 0; i < ATA_MAX_DRIVES; ++i) {
        g_drives[i].io_base = 0;
        g_drives[i].control_base = 0;
        g_drives[i].channel = 0;
        g_drives[i].device = 0;
        g_drives[i].sector_count = 0;
        g_drives[i].flush_cache_supported = false;
        g_drives[i].model[0] = '\0';
        g_drives[i].capacity_sectors = 0;
    }

    for (uint8_t channel = 0; channel < 2; ++channel) {
        for (uint8_t device = 0; device < 2; ++device) {
            if (g_drive_count >= ATA_MAX_DRIVES) break;
            ata_drive_t drive;
            if (probe_drive(channel, device, &drive)) {
                g_drives[g_drive_count++] = drive;
            }
        }
    }
    g_initialized = true;
}

int ata_get_drive_count(void) {
    return g_drive_count;
}

const ata_drive_t* ata_get_drive(int index) {
    if (index < 0 || index >= g_drive_count) return NULL;
    return &g_drives[index];
}

static ata_status_t validate_request(int drive_index, uint32_t lba, uint32_t count,
                                     const ata_drive_t** drive_out) {
    if (!g_initialized) return ATA_STATUS_NO_DEVICE;
    if (drive_index < 0 || drive_index >= g_drive_count) return ATA_STATUS_NO_DEVICE;
    if (count == 0 || !drive_out) return ATA_STATUS_INVALID_ARGUMENT;

    const ata_drive_t* drive = &g_drives[drive_index];
    if (lba >= drive->sector_count || count > drive->sector_count - lba ||
        lba >= ATA_LBA28_MAX_SECTORS || count > ATA_LBA28_MAX_SECTORS - lba) {
        return ATA_STATUS_OUT_OF_RANGE;
    }
    *drive_out = drive;
    return ATA_STATUS_OK;
}

static ata_status_t begin_request(const ata_drive_t* drive) {
    if (g_io_busy) return ATA_STATUS_BUSY;
    g_io_busy = true;
    outb(drive->control_base, ATA_CONTROL_NIEN);
    return ATA_STATUS_OK;
}

static void end_request(void) {
    g_io_busy = false;
}

ata_status_t ata_read_sectors(int drive_index, uint32_t lba, uint32_t count,
                              void* buffer) {
    const ata_drive_t* drive = NULL;
    ata_status_t result = validate_request(drive_index, lba, count, &drive);
    if (result != ATA_STATUS_OK) return result;
    if (!buffer) return ATA_STATUS_INVALID_ARGUMENT;
    result = begin_request(drive);
    if (result != ATA_STATUS_OK) return result;

    uint8_t* output = (uint8_t*)buffer;
    uint32_t remaining = count;
    while (remaining != 0) {
        uint32_t chunk = remaining > ATA_SECTORS_PER_CMD ? ATA_SECTORS_PER_CMD : remaining;
        select_device(drive, true, lba);
        result = wait_not_busy(drive, NULL);
        if (result != ATA_STATUS_OK) break;

        set_lba28_task_file(drive, lba, (uint8_t)chunk);
        outb((uint16_t)(drive->io_base + ATA_REG_COMMAND), ATA_CMD_READ_PIO);
        for (uint32_t sector = 0; sector < chunk; ++sector) {
            result = wait_data_request(drive);
            if (result != ATA_STATUS_OK) break;
            for (uint32_t word = 0; word < ATA_SECTOR_SIZE / 2U; ++word) {
                uint16_t value = inw((uint16_t)(drive->io_base + ATA_REG_DATA));
                output[word * 2U] = (uint8_t)value;
                output[word * 2U + 1U] = (uint8_t)(value >> 8);
            }
            output += ATA_SECTOR_SIZE;
            lba++;
        }
        if (result != ATA_STATUS_OK) break;
        result = wait_command_complete(drive);
        if (result != ATA_STATUS_OK) break;
        remaining -= chunk;
    }

    end_request();
    return result;
}

static ata_status_t flush_cache_device(const ata_drive_t* drive) {
    if (!drive || !drive->flush_cache_supported) return ATA_STATUS_OK;

    select_device(drive, false, 0);
    ata_status_t result = wait_not_busy_with_limit(drive, NULL,
                                                   ATA_FLUSH_POLL_LIMIT);
    if (result != ATA_STATUS_OK) return result;
    outb((uint16_t)(drive->io_base + ATA_REG_COMMAND), ATA_CMD_FLUSH_CACHE);
    return wait_command_complete_with_limit(drive, ATA_FLUSH_POLL_LIMIT);
}

ata_status_t ata_flush_cache(int drive_index) {
    if (!g_initialized) return ATA_STATUS_NO_DEVICE;
    if (drive_index < 0 || drive_index >= g_drive_count) return ATA_STATUS_NO_DEVICE;
    const ata_drive_t* drive = &g_drives[drive_index];
    ata_status_t result = begin_request(drive);
    if (result != ATA_STATUS_OK) return result;
    result = flush_cache_device(drive);
    end_request();
    return result;
}

static ata_status_t write_sectors(int drive_index, uint32_t lba, uint32_t count,
                                  const void* buffer, bool flush_after) {
    const ata_drive_t* drive = NULL;
    ata_status_t result = validate_request(drive_index, lba, count, &drive);
    if (result != ATA_STATUS_OK) return result;
    if (!buffer) return ATA_STATUS_INVALID_ARGUMENT;
    result = begin_request(drive);
    if (result != ATA_STATUS_OK) return result;

    const uint8_t* input = (const uint8_t*)buffer;
    uint32_t remaining = count;
    while (remaining != 0) {
        uint32_t chunk = remaining > ATA_SECTORS_PER_CMD ? ATA_SECTORS_PER_CMD : remaining;
        select_device(drive, true, lba);
        result = wait_not_busy(drive, NULL);
        if (result != ATA_STATUS_OK) break;

        set_lba28_task_file(drive, lba, (uint8_t)chunk);
        outb((uint16_t)(drive->io_base + ATA_REG_COMMAND), ATA_CMD_WRITE_PIO);
        for (uint32_t sector = 0; sector < chunk; ++sector) {
            result = wait_data_request(drive);
            if (result != ATA_STATUS_OK) break;
            for (uint32_t word = 0; word < ATA_SECTOR_SIZE / 2U; ++word) {
                uint16_t value = (uint16_t)input[word * 2U] |
                    (uint16_t)((uint16_t)input[word * 2U + 1U] << 8);
                outw((uint16_t)(drive->io_base + ATA_REG_DATA), value);
            }
            input += ATA_SECTOR_SIZE;
            lba++;
        }
        if (result != ATA_STATUS_OK) break;
        result = wait_command_complete(drive);
        if (result != ATA_STATUS_OK) break;
        remaining -= chunk;
    }

    if (result == ATA_STATUS_OK && flush_after)
        result = flush_cache_device(drive);

    end_request();
    return result;
}

ata_status_t ata_write_sectors(int drive_index, uint32_t lba, uint32_t count,
                               const void* buffer) {
    return write_sectors(drive_index, lba, count, buffer, true);
}

ata_status_t ata_write_sectors_unflushed(int drive_index, uint32_t lba, uint32_t count,
                                         const void* buffer) {
    return write_sectors(drive_index, lba, count, buffer, false);
}

const char* ata_status_string(ata_status_t status) {
    switch (status) {
        case ATA_STATUS_OK: return "ok";
        case ATA_STATUS_INVALID_ARGUMENT: return "invalid argument";
        case ATA_STATUS_NO_DEVICE: return "no device";
        case ATA_STATUS_UNSUPPORTED_DEVICE: return "unsupported device";
        case ATA_STATUS_OUT_OF_RANGE: return "out of range";
        case ATA_STATUS_BUSY: return "busy";
        case ATA_STATUS_TIMEOUT: return "timeout";
        case ATA_STATUS_DEVICE_ERROR: return "device error";
        default: return "unknown ATA error";
    }
}
