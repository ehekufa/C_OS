#include "system_install.h"
#include "install_layout.h"
#include "multiboot.h"
#include "pmm.h"
#include "string.h"
#if defined(SYSTEM_INSTALL_BOOT_TEST) || defined(VECTRAS_BOOT_TEST)
#include "serial.h"
#endif

#define INSTALL_SCAN_CHUNK_SECTORS 255U
#define INSTALL_SECTOR_BYTES ATA_SECTOR_SIZE
#define INSTALL_PVD_SIGNATURE "CD001"
#define INSTALL_ARCH_DEFAULT_LINE "set default=0\n"
#define INSTALL_ARCH_DEFAULT_VALUE_OFFSET (sizeof("set default=") - 1U)
#define INSTALL_MODULE_NAME "c_os-install-image"

typedef struct multiboot1_module {
    uint32_t start;
    uint32_t end;
    uint32_t command_line;
    uint32_t reserved;
} PACKED multiboot1_module_t;

typedef struct multiboot2_module_tag {
    uint32_t type;
    uint32_t size;
    uint32_t start;
    uint32_t end;
    char command_line[1];
} PACKED multiboot2_module_tag_t;

static const uint8_t* g_image;
static uint32_t g_image_size;
static uint32_t g_arch_default_offset;
static uintptr_t g_reserved_end;
static uint8_t* g_io_buffer;
static system_install_state_t g_state = SYSTEM_INSTALL_MEDIA_UNAVAILABLE;
static uint32_t g_progress;
static int g_drive_index = -1;
static uint32_t g_scan_lba;
static uint32_t g_scan_total_sectors;
static uint32_t g_write_next_lba;
static uint32_t g_write_total_sectors;
static uint8_t g_target_arch;

static bool module_name_matches(const char* command_line) {
    static const char expected[] = INSTALL_MODULE_NAME;
    if (!command_line) return false;
    for (size_t i = 0; i < sizeof(expected) - 1U; ++i) {
        if (command_line[i] != expected[i]) return false;
    }
    return command_line[sizeof(expected) - 1U] == '\0' ||
           command_line[sizeof(expected) - 1U] == ' ';
}

static bool find_default_patch(const uint8_t* bytes, uint32_t size, uint32_t* offset) {
    static const char pattern[] = INSTALL_ARCH_DEFAULT_LINE;
    if (!bytes || !offset || size < sizeof(pattern) - 1U) return false;
    /* grub-mkrescue may embed the config line in multiple boot-path copies. */
    bool found = false;
    uint32_t match = 0;
    for (uint32_t i = 0; i <= size - (uint32_t)(sizeof(pattern) - 1U); ++i) {
        if (bytes[i] == (uint8_t)pattern[0] &&
            memcmp(bytes + i, pattern, sizeof(pattern) - 1U) == 0) {
            if (!found) {
                match = i + (uint32_t)INSTALL_ARCH_DEFAULT_VALUE_OFFSET;
                found = true;
            }
        }
    }
    if (!found) return false;
    *offset = match;
    return true;
}

static bool validate_install_image(const uint8_t* bytes, uint32_t size,
                                   uint32_t* patch_offset) {
    if (!bytes || size < (COS_INSTALL_PVD_SECTOR + 1U) * 512U ||
        size > COS_INSTALL_BOOT_REGION_BYTES ||
        size % ATA_SECTOR_SIZE != 0 || !patch_offset) {
        return false;
    }

    const uint8_t* pvd = bytes + (size_t)COS_INSTALL_PVD_SECTOR * ATA_SECTOR_SIZE;
    if (pvd[0] != 1U || memcmp(pvd + 1, INSTALL_PVD_SIGNATURE, 5) != 0 ||
        pvd[6] != 1U ||
        memcmp(pvd + COS_INSTALL_PVD_ID_OFFSET, COS_INSTALL_VOLUME_ID,
               sizeof(COS_INSTALL_VOLUME_ID) - 1U) != 0) {
        return false;
    }
    return find_default_patch(bytes, size, patch_offset);
}

static bool register_media(uint32_t start, uint32_t end) {
    if (end <= start) return false;
    const uint8_t* bytes = (const uint8_t*)(uintptr_t)start;
    uint32_t size = end - start;
    uint32_t patch = 0;
    g_image = bytes;
    g_image_size = size;
    g_reserved_end = (uintptr_t)end;
    if (!validate_install_image(bytes, size, &patch)) {
        g_image = NULL;
        g_image_size = 0;
        g_arch_default_offset = 0;
        g_state = SYSTEM_INSTALL_MEDIA_UNAVAILABLE;
        return false;
    }
    g_arch_default_offset = patch;
    g_state = SYSTEM_INSTALL_IDLE;
    return true;
}

static bool command_line_has_module(const char* command_line) {
    return module_name_matches(command_line);
}

static bool capture_multiboot1_module(uint32_t mbi_addr) {
    const multiboot1_info_t* mbi = (const multiboot1_info_t*)(uintptr_t)mbi_addr;
    if ((mbi->flags & (1U << 3)) == 0 || !mbi->mods_addr || !mbi->mods_count) return false;
    const multiboot1_module_t* modules =
        (const multiboot1_module_t*)(uintptr_t)mbi->mods_addr;
    for (uint32_t i = 0; i < mbi->mods_count; ++i) {
        if (modules[i].end > modules[i].start &&
            command_line_has_module((const char*)(uintptr_t)modules[i].command_line)) {
            return register_media(modules[i].start, modules[i].end);
        }
    }
    return false;
}

static bool capture_multiboot2_module(uint32_t mbi_addr) {
    const uint8_t* info = (const uint8_t*)(uintptr_t)mbi_addr;
    uint32_t total_size = *(const uint32_t*)info;
    if (total_size < 16U || total_size > 64U * 1024U * 1024U) return false;
    const uint8_t* ptr = info + 8U;
    const uint8_t* end = info + total_size;
    while (ptr + sizeof(mb2_tag_t) <= end) {
        const mb2_tag_t* tag = (const mb2_tag_t*)ptr;
        if (tag->size < sizeof(mb2_tag_t) || ptr + tag->size > end) return false;
        if (tag->type == 0) break;
        if (tag->type == 3 && tag->size >= sizeof(multiboot2_module_tag_t)) {
            const multiboot2_module_tag_t* module = (const multiboot2_module_tag_t*)ptr;
            if (module->end > module->start && command_line_has_module(module->command_line)) {
                return register_media(module->start, module->end);
            }
        }
        uint32_t step = (tag->size + 7U) & ~7U;
        if (step == 0 || ptr + step > end) return false;
        ptr += step;
    }
    return false;
}

void system_install_capture_multiboot(uint32_t magic, uint32_t mbi_addr) {
    g_image = NULL;
    g_image_size = 0;
    g_arch_default_offset = 0;
    g_reserved_end = 0;
    g_state = SYSTEM_INSTALL_MEDIA_UNAVAILABLE;
    if (!mbi_addr) return;
    if (magic == MULTIBOOT1_BOOTLOADER_MAGIC) {
        (void)capture_multiboot1_module(mbi_addr);
    } else if (magic == MULTIBOOT2_BOOTLOADER_MAGIC) {
        (void)capture_multiboot2_module(mbi_addr);
    }
}

uintptr_t system_install_reserved_memory_end(void) {
    return g_reserved_end;
}

bool system_install_media_available(void) {
    return g_image != NULL && g_image_size != 0 &&
           g_arch_default_offset < g_image_size;
}

uint32_t system_install_media_size(void) {
    return g_image_size;
}

static void release_io_buffer(void) {
    if (g_io_buffer) {
        kfree(g_io_buffer);
        g_io_buffer = NULL;
    }
}

/* Patch every GRUB config copy, including lines that cross a write-buffer boundary. */
static void patch_architecture_defaults(uint32_t image_offset, uint32_t byte_count) {
    static const char pattern[] = INSTALL_ARCH_DEFAULT_LINE;
    const uint32_t line_bytes = (uint32_t)sizeof(pattern) - 1U;
    const uint32_t value_offset = (uint32_t)INSTALL_ARCH_DEFAULT_VALUE_OFFSET;
    const uint32_t image_end = image_offset + byte_count;
    const uint32_t first_start = image_offset > value_offset
        ? image_offset - value_offset : 0U;
    uint32_t last_start = image_end - 1U;
    const uint32_t max_start = g_image_size - line_bytes;
    if (last_start > max_start) last_start = max_start;

    for (uint32_t i = first_start; i <= last_start; ++i) {
        if (g_image[i] == (uint8_t)pattern[0] &&
            memcmp(g_image + i, pattern, line_bytes) == 0) {
            const uint32_t patch_offset = i + value_offset;
            if (patch_offset >= image_offset && patch_offset < image_end)
                g_io_buffer[patch_offset - image_offset] = g_target_arch ? '1' : '0';
        }
    }
}

static bool verify_buffer(uint32_t image_offset, uint32_t byte_count,
                          const uint8_t* actual) {
    static const char pattern[] = INSTALL_ARCH_DEFAULT_LINE;
    const uint32_t line_bytes = (uint32_t)sizeof(pattern) - 1U;
    const uint32_t value_offset = (uint32_t)INSTALL_ARCH_DEFAULT_VALUE_OFFSET;
    if (!actual || image_offset > g_image_size || byte_count > g_image_size - image_offset)
        return false;

    const uint32_t image_end = image_offset + byte_count;
    const uint32_t first_start = image_offset > value_offset
        ? image_offset - value_offset : 0U;
    uint32_t last_start = image_end - 1U;
    const uint32_t max_start = g_image_size - line_bytes;
    if (last_start > max_start) last_start = max_start;

    uint32_t verified_until = 0;
    const uint8_t expected_default = g_target_arch ? '1' : '0';
    for (uint32_t i = first_start; i <= last_start; ++i) {
        if (g_image[i] != (uint8_t)pattern[0] ||
            memcmp(g_image + i, pattern, line_bytes) != 0) {
            continue;
        }
        const uint32_t patch_offset = i + value_offset;
        if (patch_offset < image_offset || patch_offset >= image_end) continue;
        const uint32_t relative_patch = patch_offset - image_offset;
        if (relative_patch > verified_until &&
            memcmp(actual + verified_until, g_image + image_offset + verified_until,
                   relative_patch - verified_until) != 0) {
            return false;
        }
        if (actual[relative_patch] != expected_default) return false;
        verified_until = relative_patch + 1U;
    }
    return verified_until == byte_count ||
        memcmp(actual + verified_until, g_image + image_offset + verified_until,
               byte_count - verified_until) == 0;
}

static void set_error(system_install_state_t state) {
    g_state = state;
    release_io_buffer();
}

static void report_write_failure(const char* reason, uint32_t lba,
                                 bool has_ata_status, ata_status_t ata_status) {
#if defined(SYSTEM_INSTALL_BOOT_TEST) || defined(VECTRAS_BOOT_TEST)
    serial_write("[VECTRAS-BOOT] system-install-state-write-");
    serial_write(reason);
    serial_write(" lba=");
    serial_write_hex32(lba);
    if (has_ata_status) {
        serial_write(" ata=");
        serial_write(ata_status_string(ata_status));
    }
    serial_write("\r\n");
#else
    (void)reason;
    (void)lba;
    (void)has_ata_status;
    (void)ata_status;
#endif
}

void system_install_scan_start(int drive_index) {
    release_io_buffer();
    g_drive_index = drive_index;
    g_progress = 0;
    g_scan_lba = 0;
    g_scan_total_sectors = 0;
    g_write_next_lba = 0;
    g_write_total_sectors = 0;
    if (!system_install_media_available()) {
        g_state = SYSTEM_INSTALL_MEDIA_UNAVAILABLE;
        return;
    }
    const ata_drive_t* drive = ata_get_drive(drive_index);
    if (!drive) {
        g_state = SYSTEM_INSTALL_IO_ERROR;
        return;
    }
    if (drive->sector_count < COS_INSTALL_MIN_DISK_SECTORS) {
        g_state = SYSTEM_INSTALL_TOO_SMALL;
        return;
    }
    if (drive->capacity_sectors == 0 ||
        drive->capacity_sectors != drive->sector_count ||
        drive->capacity_sectors > ATA_LBA28_MAX_SECTORS) {
        g_state = SYSTEM_INSTALL_UNSUPPORTED_SIZE;
        return;
    }
    g_io_buffer = (uint8_t*)kmalloc(INSTALL_SCAN_CHUNK_SECTORS * INSTALL_SECTOR_BYTES);
    if (!g_io_buffer) {
        g_state = SYSTEM_INSTALL_IO_ERROR;
        return;
    }
    g_scan_total_sectors = drive->sector_count;
    g_state = SYSTEM_INSTALL_SCANNING;
}

void system_install_scan_cancel(void) {
    if (g_state == SYSTEM_INSTALL_SCANNING || g_state == SYSTEM_INSTALL_READY ||
        g_state == SYSTEM_INSTALL_NOT_BLANK || g_state == SYSTEM_INSTALL_TOO_SMALL ||
        g_state == SYSTEM_INSTALL_IO_ERROR || g_state == SYSTEM_INSTALL_MEDIA_UNAVAILABLE) {
        release_io_buffer();
        g_state = system_install_media_available() ? SYSTEM_INSTALL_IDLE
                                                   : SYSTEM_INSTALL_MEDIA_UNAVAILABLE;
        g_progress = 0;
        g_drive_index = -1;
        g_scan_lba = 0;
        g_scan_total_sectors = 0;
    }
}

void system_install_scan_step(void) {
    if (g_state != SYSTEM_INSTALL_SCANNING) return;
    const ata_drive_t* drive = ata_get_drive(g_drive_index);
    if (!drive || !g_io_buffer || g_scan_lba >= g_scan_total_sectors) {
        set_error(SYSTEM_INSTALL_IO_ERROR);
        return;
    }
    uint32_t remaining = g_scan_total_sectors - g_scan_lba;
    uint32_t count = remaining > INSTALL_SCAN_CHUNK_SECTORS
        ? INSTALL_SCAN_CHUNK_SECTORS : remaining;
    if (ata_read_sectors(g_drive_index, g_scan_lba, count, g_io_buffer) != ATA_STATUS_OK) {
        set_error(SYSTEM_INSTALL_IO_ERROR);
        return;
    }
    size_t bytes = (size_t)count * INSTALL_SECTOR_BYTES;
    for (size_t i = 0; i < bytes; ++i) {
        if (g_io_buffer[i] != 0) {
            set_error(SYSTEM_INSTALL_NOT_BLANK);
            return;
        }
    }
    g_scan_lba += count;
    g_progress = (uint32_t)(((uint64_t)g_scan_lba * 100U) / g_scan_total_sectors);
    if (g_scan_lba == g_scan_total_sectors) {
        g_state = SYSTEM_INSTALL_READY;
        g_progress = 100;
    }
}

system_install_state_t system_install_get_state(void) {
    return g_state;
}

uint32_t system_install_get_progress(void) {
    return g_progress;
}

int system_install_get_drive_index(void) {
    return g_drive_index;
}

bool system_install_begin(int drive_index, system_install_arch_t arch) {
    if (g_state != SYSTEM_INSTALL_READY || drive_index != g_drive_index ||
        !system_install_media_available() ||
        (arch != SYSTEM_INSTALL_ARCH_I386 && arch != SYSTEM_INSTALL_ARCH_X86_64)) {
        return false;
    }
    const ata_drive_t* drive = ata_get_drive(drive_index);
    /* The cached blank scan must have covered this exact device size. */
    if (!drive || drive->sector_count < COS_INSTALL_MIN_DISK_SECTORS ||
        drive->capacity_sectors == 0 ||
        drive->capacity_sectors != drive->sector_count ||
        drive->capacity_sectors > ATA_LBA28_MAX_SECTORS ||
        g_scan_total_sectors != drive->sector_count) {
        g_state = SYSTEM_INSTALL_FAILED;
        return false;
    }
    g_target_arch = (uint8_t)(arch == SYSTEM_INSTALL_ARCH_X86_64);
    g_write_total_sectors = g_image_size / INSTALL_SECTOR_BYTES;
    if (g_write_total_sectors < COS_INSTALL_PVD_SECTOR + 1U ||
        g_write_total_sectors >= COS_INSTALL_DATA_START_LBA) {
        g_state = SYSTEM_INSTALL_FAILED;
        return false;
    }
    if (!g_io_buffer) {
        g_io_buffer = (uint8_t*)kmalloc(INSTALL_SCAN_CHUNK_SECTORS * INSTALL_SECTOR_BYTES);
        if (!g_io_buffer) {
            g_state = SYSTEM_INSTALL_FAILED;
            return false;
        }
    }
    g_write_next_lba = 1U;
    g_progress = 0;
    g_state = SYSTEM_INSTALL_WRITING;
    return true;
}

static bool write_and_verify(uint32_t lba, uint32_t count, uint32_t image_offset,
                             bool flush_after_write) {
    if (!g_io_buffer || !count || count > INSTALL_SCAN_CHUNK_SECTORS ||
        image_offset > g_image_size || count * INSTALL_SECTOR_BYTES > g_image_size - image_offset) {
        report_write_failure("invalid-request", lba, false, ATA_STATUS_OK);
        return false;
    }
    uint32_t bytes = count * INSTALL_SECTOR_BYTES;
    ata_status_t status = ata_read_sectors(g_drive_index, lba, count, g_io_buffer);
    if (status != ATA_STATUS_OK) {
        report_write_failure("read-before-failed", lba, true, status);
        return false;
    }
    /* Recheck each destination immediately before writing to close scan/write races. */
    for (uint32_t i = 0; i < bytes; ++i) {
        if (g_io_buffer[i] != 0) {
            report_write_failure("destination-not-blank", lba, false, ATA_STATUS_OK);
            return false;
        }
    }
    memcpy(g_io_buffer, g_image + image_offset, bytes);
    patch_architecture_defaults(image_offset, bytes);
    status = flush_after_write
        ? ata_write_sectors(g_drive_index, lba, count, g_io_buffer)
        : ata_write_sectors_unflushed(g_drive_index, lba, count, g_io_buffer);
    if (status != ATA_STATUS_OK) {
        report_write_failure("write-command-failed", lba, true, status);
        return false;
    }
    status = ata_read_sectors(g_drive_index, lba, count, g_io_buffer);
    if (status != ATA_STATUS_OK) {
        report_write_failure("readback-failed", lba, true, status);
        return false;
    }
    if (!verify_buffer(image_offset, bytes, g_io_buffer)) {
        report_write_failure("verify-failed", lba, false, ATA_STATUS_OK);
        return false;
    }
    return true;
}

void system_install_write_step(void) {
    if (g_state != SYSTEM_INSTALL_WRITING) return;
    if (!g_io_buffer || !system_install_media_available()) {
        report_write_failure("precondition-failed", g_write_next_lba,
                             false, ATA_STATUS_OK);
        set_error(SYSTEM_INSTALL_FAILED);
        return;
    }

    if (g_write_next_lba < g_write_total_sectors) {
        uint32_t remaining = g_write_total_sectors - g_write_next_lba;
        uint32_t count = remaining > INSTALL_SCAN_CHUNK_SECTORS
            ? INSTALL_SCAN_CHUNK_SECTORS : remaining;
        uint32_t image_offset = g_write_next_lba * INSTALL_SECTOR_BYTES;
        if (!write_and_verify(g_write_next_lba, count, image_offset, false)) {
            set_error(SYSTEM_INSTALL_FAILED);
            return;
        }
        g_write_next_lba += count;
        g_progress = (uint32_t)(1U +
            ((uint64_t)(g_write_next_lba - 1U) * 98U) / (g_write_total_sectors - 1U));
        if (g_progress > 99U) g_progress = 99U;
        return;
    }

    /* Persist the verified image before publishing its boot sector. */
    ata_status_t flush_status = ata_flush_cache(g_drive_index);
    if (flush_status != ATA_STATUS_OK) {
        report_write_failure("flush-before-boot-failed", 0, true, flush_status);
        set_error(SYSTEM_INSTALL_FAILED);
        return;
    }

    /* Make the boot sector visible only after every other sector verified. */
    if (!write_and_verify(0, 1, 0, true)) {
        set_error(SYSTEM_INSTALL_FAILED);
        return;
    }
    release_io_buffer();
    g_progress = 100;
    g_state = SYSTEM_INSTALL_COMPLETE;
}

bool system_install_disk_layout(int drive_index, uint32_t* data_start_lba,
                                uint32_t* data_sector_count) {
    const ata_drive_t* drive = ata_get_drive(drive_index);
    if (!drive || drive->sector_count < COS_INSTALL_MIN_DISK_SECTORS ||
        !data_start_lba || !data_sector_count) {
        return false;
    }
    uint8_t sector[ATA_SECTOR_SIZE];
    if (ata_read_sectors(drive_index, COS_INSTALL_PVD_SECTOR, 1, sector) != ATA_STATUS_OK ||
        sector[0] != 1U || memcmp(sector + 1, INSTALL_PVD_SIGNATURE, 5) != 0 ||
        sector[6] != 1U ||
        memcmp(sector + COS_INSTALL_PVD_ID_OFFSET, COS_INSTALL_VOLUME_ID,
               sizeof(COS_INSTALL_VOLUME_ID) - 1U) != 0) {
        return false;
    }
    *data_start_lba = COS_INSTALL_DATA_START_LBA;
    uint32_t available = drive->sector_count - COS_INSTALL_DATA_START_LBA;
    *data_sector_count = available > COS_INSTALL_DATA_SECTORS
        ? COS_INSTALL_DATA_SECTORS : available;
    return *data_sector_count >= 2U * 64U + 3U;
}
