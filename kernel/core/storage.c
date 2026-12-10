#include "storage.h"
#include "system_install.h"
#include "vfs.h"
#include "pmm.h"
#include "string.h"

#define COFS_SECTOR_SIZE       ATA_SECTOR_SIZE
#define COFS_SB_A_LBA          1U
#define COFS_SB_B_LBA          2U
#define COFS_FIRST_SLOT_LBA    3U
#define COFS_MIN_SLOT_SECTORS  64U
#define COFS_SB_VERSION        1U
#define COFS_SB_HEADER_SIZE    44U
#define COFS_SB_CRC_OFFSET     40U
#define COFS_VERIFY_CHUNK      8U
#define COFS_BLANK_SCAN_MAX_SECTORS ((64U * 1024U * 1024U) / COFS_SECTOR_SIZE)
/* Keep synchronous PIO reads short so background blank-disk checks do not
 * freeze pointer/keyboard handling on slow emulated CPUs. */
#define COFS_BLANK_SCAN_CHUNK   16U

static const uint8_t g_superblock_magic[8] = {'C', '_', 'O', 'S', 'F', 'S', '1', 0};

typedef struct cofs_candidate {
    bool valid;
    uint8_t superblock_index;
    uint8_t slot_index;
    uint32_t generation;
    uint32_t slot_start;
    uint32_t slot_sectors;
    uint32_t payload_size;
    uint32_t payload_crc;
} cofs_candidate_t;

static storage_state_t g_state = STORAGE_STATE_NO_DEVICE;
static int g_drive_index = -1;
static uint32_t g_volume_base_lba;
static uint32_t g_volume_sectors;
static uint32_t g_slot_a_start;
static uint32_t g_slot_b_start;
static uint32_t g_slot_sectors;
static bool g_installed_system;
static bool g_volume_writable;
static bool g_has_volume;
static uint8_t g_active_slot;
static uint8_t g_active_superblock;
static uint32_t g_generation;
static bool g_blank_scan_pending;
static uint32_t g_blank_scan_lba;
static uint8_t* g_blank_scan_buffer;

static uint32_t get_le32(const uint8_t* in) {
    return (uint32_t)in[0] | ((uint32_t)in[1] << 8) |
        ((uint32_t)in[2] << 16) | ((uint32_t)in[3] << 24);
}

static void put_le32(uint8_t* out, uint32_t value) {
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8);
    out[2] = (uint8_t)(value >> 16);
    out[3] = (uint8_t)(value >> 24);
}

static uint32_t crc32_update(uint32_t crc, const uint8_t* data, size_t size) {
    for (size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (unsigned int bit = 0; bit < 8; ++bit) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1U);
            crc = (crc >> 1) ^ (0xEDB88320U & mask);
        }
    }
    return crc;
}

static uint32_t crc32(const uint8_t* data, size_t size) {
    return ~crc32_update(0xFFFFFFFFU, data, size);
}

static uint32_t slot_start_for(uint8_t slot_index) {
    return slot_index == 0 ? g_slot_a_start : g_slot_b_start;
}

static bool is_newer_generation(uint32_t a, uint32_t b) {
    return (int32_t)(a - b) > 0;
}

static bool read_candidate(uint8_t superblock_index, cofs_candidate_t* candidate,
                           bool* io_error) {
    uint8_t sector[COFS_SECTOR_SIZE];
    if (!candidate || !io_error || superblock_index > 1) return false;
    memset(candidate, 0, sizeof(*candidate));

    ata_status_t status = ata_read_sectors(g_drive_index,
        g_volume_base_lba +
            (superblock_index == 0 ? COFS_SB_A_LBA : COFS_SB_B_LBA),
        1, sector);
    if (status != ATA_STATUS_OK) {
        *io_error = true;
        return false;
    }
    if (memcmp(sector, g_superblock_magic, sizeof(g_superblock_magic)) != 0 ||
        get_le32(sector + 8) != COFS_SB_VERSION ||
        get_le32(sector + 12) != COFS_SB_HEADER_SIZE) {
        return false;
    }

    uint32_t stored_crc = get_le32(sector + COFS_SB_CRC_OFFSET);
    put_le32(sector + COFS_SB_CRC_OFFSET, 0);
    if (stored_crc != crc32(sector, sizeof(sector))) return false;
    for (size_t i = COFS_SB_HEADER_SIZE; i < sizeof(sector); ++i) {
        if (sector[i] != 0) return false;
    }

    uint32_t generation = get_le32(sector + 16);
    uint32_t slot_index = get_le32(sector + 20);
    uint32_t slot_start = get_le32(sector + 24);
    uint32_t slot_sectors = get_le32(sector + 28);
    uint32_t payload_size = get_le32(sector + 32);
    uint32_t payload_crc = get_le32(sector + 36);
    if (generation == 0 || slot_index > 1 ||
        slot_start != slot_start_for((uint8_t)slot_index) ||
        slot_sectors != g_slot_sectors ||
        payload_size < VFS_SNAPSHOT_HEADER_SIZE ||
        payload_size > STORAGE_MAX_SNAPSHOT_BYTES ||
        (uint64_t)((payload_size + COFS_SECTOR_SIZE - 1U) / COFS_SECTOR_SIZE) > slot_sectors) {
        return false;
    }

    candidate->valid = true;
    candidate->superblock_index = superblock_index;
    candidate->slot_index = (uint8_t)slot_index;
    candidate->generation = generation;
    candidate->slot_start = slot_start;
    candidate->slot_sectors = slot_sectors;
    candidate->payload_size = payload_size;
    candidate->payload_crc = payload_crc;
    return true;
}

static bool load_candidate(const cofs_candidate_t* candidate, bool* io_error,
                           bool* memory_error) {
    if (!candidate || !candidate->valid || !io_error || !memory_error) return false;
    uint32_t sectors = (candidate->payload_size + COFS_SECTOR_SIZE - 1U) / COFS_SECTOR_SIZE;
    uint32_t padded_size = sectors * COFS_SECTOR_SIZE;
    uint8_t* payload = (uint8_t*)kmalloc(padded_size);
    if (!payload) {
        *memory_error = true;
        return false;
    }

    ata_status_t status = ata_read_sectors(g_drive_index, candidate->slot_start,
                                            sectors, payload);
    if (status != ATA_STATUS_OK) {
        *io_error = true;
        kfree(payload);
        return false;
    }
    if (crc32(payload, candidate->payload_size) != candidate->payload_crc ||
        !vfs_snapshot_import(payload, candidate->payload_size)) {
        kfree(payload);
        return false;
    }

    kfree(payload);
    g_has_volume = true;
    g_active_slot = candidate->slot_index;
    g_active_superblock = candidate->superblock_index;
    g_generation = candidate->generation;
    return true;
}

static void release_blank_scan_buffer(void) {
    if (g_blank_scan_buffer) kfree(g_blank_scan_buffer);
    g_blank_scan_buffer = NULL;
}

static bool begin_blank_scan(bool* memory_error) {
    const ata_drive_t* drive = ata_get_drive(g_drive_index);
    if (!memory_error || !drive || g_volume_sectors < 8U ||
        g_volume_sectors > COFS_BLANK_SCAN_MAX_SECTORS ||
        g_volume_base_lba > drive->sector_count ||
        g_volume_sectors > drive->sector_count - g_volume_base_lba) {
        /* Bound blank checks to the selected C_OSFS data region. */
        return false;
    }

    g_blank_scan_buffer = (uint8_t*)kmalloc(COFS_BLANK_SCAN_CHUNK * COFS_SECTOR_SIZE);
    if (!g_blank_scan_buffer) {
        *memory_error = true;
        return false;
    }
    g_blank_scan_lba = 0;
    g_blank_scan_pending = true;
    return true;
}

static bool verify_slot_crc(uint32_t lba, uint32_t payload_size, uint32_t expected_crc) {
    uint8_t buffer[COFS_VERIFY_CHUNK * COFS_SECTOR_SIZE];
    uint32_t sectors_left = (payload_size + COFS_SECTOR_SIZE - 1U) / COFS_SECTOR_SIZE;
    uint32_t bytes_left = payload_size;
    uint32_t crc = 0xFFFFFFFFU;
    while (sectors_left != 0) {
        uint32_t chunk = sectors_left > COFS_VERIFY_CHUNK ? COFS_VERIFY_CHUNK : sectors_left;
        if (ata_read_sectors(g_drive_index, lba, chunk, buffer) != ATA_STATUS_OK) return false;
        uint32_t chunk_bytes = chunk * COFS_SECTOR_SIZE;
        if (chunk_bytes > bytes_left) chunk_bytes = bytes_left;
        crc = crc32_update(crc, buffer, chunk_bytes);
        bytes_left -= chunk_bytes;
        sectors_left -= chunk;
        lba += chunk;
    }
    return bytes_left == 0 && ~crc == expected_crc;
}

static bool storage_commit(void) {
    if (!g_volume_writable || g_drive_index < 0) return false;

    uint32_t snapshot_size = 0;
    if (!vfs_snapshot_measure(&snapshot_size) ||
        snapshot_size > STORAGE_MAX_SNAPSHOT_BYTES) {
        g_state = STORAGE_STATE_NO_SPACE;
        return false;
    }
    uint32_t sectors = (snapshot_size + COFS_SECTOR_SIZE - 1U) / COFS_SECTOR_SIZE;
    if (sectors == 0 || sectors > g_slot_sectors) {
        g_state = STORAGE_STATE_NO_SPACE;
        return false;
    }
    uint32_t padded_size = sectors * COFS_SECTOR_SIZE;
    uint8_t* payload = (uint8_t*)kmalloc(padded_size);
    if (!payload) {
        g_state = STORAGE_STATE_IO_ERROR;
        return false;
    }
    memset(payload, 0, padded_size);
    uint32_t exported_size = 0;
    if (!vfs_snapshot_export(payload, padded_size, &exported_size) ||
        exported_size != snapshot_size) {
        kfree(payload);
        g_state = STORAGE_STATE_IO_ERROR;
        return false;
    }

    uint8_t target_slot = g_has_volume ? (uint8_t)(g_active_slot ^ 1U) : 0;
    uint8_t target_superblock = g_has_volume ? (uint8_t)(g_active_superblock ^ 1U) : 0;
    uint32_t target_lba = slot_start_for(target_slot);
    uint32_t payload_crc = crc32(payload, snapshot_size);
    ata_status_t status = ata_write_sectors(g_drive_index, target_lba, sectors, payload);
    kfree(payload);
    if (status != ATA_STATUS_OK || !verify_slot_crc(target_lba, snapshot_size, payload_crc)) {
        g_state = STORAGE_STATE_IO_ERROR;
        return false;
    }

    uint32_t next_generation = g_has_volume ? g_generation + 1U : 1U;
    if (next_generation == 0) next_generation = 1;
    uint8_t superblock[COFS_SECTOR_SIZE];
    memset(superblock, 0, sizeof(superblock));
    memcpy(superblock, g_superblock_magic, sizeof(g_superblock_magic));
    put_le32(superblock + 8, COFS_SB_VERSION);
    put_le32(superblock + 12, COFS_SB_HEADER_SIZE);
    put_le32(superblock + 16, next_generation);
    put_le32(superblock + 20, target_slot);
    put_le32(superblock + 24, target_lba);
    put_le32(superblock + 28, g_slot_sectors);
    put_le32(superblock + 32, snapshot_size);
    put_le32(superblock + 36, payload_crc);
    put_le32(superblock + COFS_SB_CRC_OFFSET, 0);
    put_le32(superblock + COFS_SB_CRC_OFFSET, crc32(superblock, sizeof(superblock)));

    uint32_t superblock_lba = g_volume_base_lba +
        (target_superblock == 0 ? COFS_SB_A_LBA : COFS_SB_B_LBA);
    status = ata_write_sectors(g_drive_index, superblock_lba, 1, superblock);
    if (status != ATA_STATUS_OK) {
        g_state = STORAGE_STATE_IO_ERROR;
        return false;
    }
    uint8_t readback[COFS_SECTOR_SIZE];
    if (ata_read_sectors(g_drive_index, superblock_lba, 1, readback) != ATA_STATUS_OK ||
        memcmp(readback, superblock, sizeof(superblock)) != 0) {
        g_state = STORAGE_STATE_IO_ERROR;
        return false;
    }

    g_has_volume = true;
    g_active_slot = target_slot;
    g_active_superblock = target_superblock;
    g_generation = next_generation;
    g_state = STORAGE_STATE_MOUNTED;
    return true;
}

void storage_init(void) {
    release_blank_scan_buffer();
    g_blank_scan_pending = false;
    g_blank_scan_lba = 0;
    g_state = STORAGE_STATE_NO_DEVICE;
    g_drive_index = -1;
    g_volume_base_lba = 0;
    g_volume_sectors = 0;
    g_slot_a_start = 0;
    g_slot_b_start = 0;
    g_slot_sectors = 0;
    g_installed_system = false;
    g_volume_writable = false;
    g_has_volume = false;
    g_active_slot = 0;
    g_active_superblock = 0;
    g_generation = 0;
    vfs_set_sync_hook(NULL);

    int count = ata_get_drive_count();
    bool saw_drive = count > 0;
    /* Prefer the installed system's C_OSFS area over unrelated blank disks. */
    for (int pass = 0; pass < 2 && g_drive_index < 0; ++pass) {
        const bool want_installed = pass == 0;
        for (int i = 0; i < count; ++i) {
            const ata_drive_t* drive = ata_get_drive(i);
            if (!drive || drive->sector_count <= COFS_FIRST_SLOT_LBA) continue;

            uint32_t base_lba = 0;
            uint32_t region_sectors = drive->sector_count;
            bool installed_system = system_install_disk_layout(
                i, &base_lba, &region_sectors);
            if (installed_system != want_installed ||
                base_lba > drive->sector_count ||
                region_sectors > drive->sector_count - base_lba ||
                region_sectors <= COFS_FIRST_SLOT_LBA) {
                continue;
            }
            uint32_t slot_sectors = (region_sectors - COFS_FIRST_SLOT_LBA) / 2U;
            if (slot_sectors < COFS_MIN_SLOT_SECTORS) continue;

            g_drive_index = i;
            g_volume_base_lba = base_lba;
            g_volume_sectors = region_sectors;
            g_installed_system = installed_system;
            g_slot_sectors = slot_sectors;
            g_slot_a_start = base_lba + COFS_FIRST_SLOT_LBA;
            g_slot_b_start = g_slot_a_start + slot_sectors;
            break;
        }
    }
    if (g_drive_index < 0) {
        g_state = saw_drive ? STORAGE_STATE_UNSUPPORTED_DEVICE : STORAGE_STATE_NO_DEVICE;
        return;
    }

    cofs_candidate_t candidates[2];
    bool io_error = false;
    bool candidate_io_error = false;
    read_candidate(0, &candidates[0], &candidate_io_error);
    io_error = io_error || candidate_io_error;
    candidate_io_error = false;
    read_candidate(1, &candidates[1], &candidate_io_error);
    io_error = io_error || candidate_io_error;

    int order[2] = {0, 1};
    if (candidates[0].valid && candidates[1].valid &&
        is_newer_generation(candidates[1].generation, candidates[0].generation)) {
        order[0] = 1;
        order[1] = 0;
    } else if (!candidates[0].valid && candidates[1].valid) {
        order[0] = 1;
        order[1] = 0;
    }

    bool any_candidate = candidates[0].valid || candidates[1].valid;
    bool memory_error = false;
    for (int attempt = 0; attempt < 2; ++attempt) {
        cofs_candidate_t* candidate = &candidates[order[attempt]];
        if (!candidate->valid) continue;
        candidate_io_error = false;
        if (load_candidate(candidate, &candidate_io_error, &memory_error)) {
            g_state = STORAGE_STATE_MOUNTED;
            g_volume_writable = true;
            vfs_set_sync_hook(storage_commit);
            return;
        }
        io_error = io_error || candidate_io_error;
    }

    if (!any_candidate && !io_error) {
        if (begin_blank_scan(&memory_error)) {
            /* Do not scan a potentially 64 MiB blank disk before the first frame. */
            g_state = STORAGE_STATE_SCANNING;
            return;
        }
    }
    if (io_error || memory_error) g_state = STORAGE_STATE_IO_ERROR;
    else g_state = STORAGE_STATE_UNRECOGNIZED;
}

void storage_poll(void) {
    if (!g_blank_scan_pending) return;
    const ata_drive_t* drive = ata_get_drive(g_drive_index);
    if (!drive || !g_blank_scan_buffer || g_blank_scan_lba >= g_volume_sectors) {
        g_blank_scan_pending = false;
        g_volume_writable = false;
        g_state = STORAGE_STATE_IO_ERROR;
        release_blank_scan_buffer();
        return;
    }

    const uint32_t remaining = g_volume_sectors - g_blank_scan_lba;
    const uint32_t sectors = remaining > COFS_BLANK_SCAN_CHUNK
        ? COFS_BLANK_SCAN_CHUNK : remaining;
    if (ata_read_sectors(g_drive_index, g_volume_base_lba + g_blank_scan_lba,
                         sectors, g_blank_scan_buffer) != ATA_STATUS_OK) {
        g_blank_scan_pending = false;
        g_volume_writable = false;
        g_state = STORAGE_STATE_IO_ERROR;
        release_blank_scan_buffer();
        return;
    }

    const size_t bytes = (size_t)sectors * COFS_SECTOR_SIZE;
    for (size_t i = 0; i < bytes; ++i) {
        if (g_blank_scan_buffer[i] != 0) {
            g_blank_scan_pending = false;
            g_volume_writable = false;
            g_state = STORAGE_STATE_UNRECOGNIZED;
            release_blank_scan_buffer();
            return;
        }
    }

    g_blank_scan_lba += sectors;
    if (g_blank_scan_lba < g_volume_sectors) return;

    g_blank_scan_pending = false;
    g_volume_writable = true;
    g_state = STORAGE_STATE_BLANK;
    release_blank_scan_buffer();
    vfs_set_sync_hook(storage_commit);
    /* Preserve writes made while the safety scan was running. */
    if (vfs_is_dirty()) (void)vfs_sync();
}

storage_state_t storage_get_state(void) {
    return g_state;
}

const char* storage_state_string(storage_state_t state) {
    switch (state) {
        case STORAGE_STATE_NO_DEVICE: return "no ATA disk";
        case STORAGE_STATE_UNSUPPORTED_DEVICE: return "unsupported disk size";
        case STORAGE_STATE_BLANK: return "blank disk, ready for C_OSFS";
        case STORAGE_STATE_MOUNTED: return "C_OSFS mounted";
        case STORAGE_STATE_UNRECOGNIZED: return "unrecognized disk left untouched";
        case STORAGE_STATE_IO_ERROR: return "disk I/O error";
        case STORAGE_STATE_NO_SPACE: return "C_OSFS volume is full";
        case STORAGE_STATE_SCANNING: return "checking blank disk";
        default: return "unknown storage state";
    }
}

bool storage_can_persist(void) {
    return g_volume_writable && g_drive_index >= 0;
}

bool storage_is_installed_system(void) {
    return g_installed_system;
}

const ata_drive_t* storage_get_drive(void) {
    return g_drive_index >= 0 ? ata_get_drive(g_drive_index) : NULL;
}

uint32_t storage_get_generation(void) {
    return g_generation;
}
