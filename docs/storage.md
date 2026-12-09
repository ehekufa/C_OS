# ATA PIO and C_OSFS storage

C_OS keeps the live VFS in memory and can synchronously persist complete VFS snapshots to a legacy IDE/ATA disk. A full install writes a separate hybrid boot image to a blank disk and reserves a 64 MiB C_OSFS region immediately after that image. C_OSFS stores VFS snapshots; it is not a partition table or general-purpose filesystem.

## Device support and write-safety policy

- The driver probes the primary and secondary legacy IDE channels, master and slave, with polling ATA PIO commands. It supports 512-byte sectors, IDENTIFY, LBA28 reads/writes, and FLUSH CACHE when the device advertises it.
- There is no DMA, AHCI/SATA, NVMe, ATAPI, partition parser, FAT, or ext support. C_OSFS uses a raw device, not a partition.
- C_OS mounts a disk only when a C_OSFS superblock and its referenced snapshot pass validation. For a standalone Live session, C_OS creates a new volume only when the raw device is at most 64 MiB and every sector reads as zero. A larger blank disk, a disk with any nonzero data, and an unrecognized disk are left untouched; the session remains RAM-only.
- On an installed disk, the kernel recognizes the `COS_INST_V1` ISO9660 marker and confines C_OSFS to the reserved 64 MiB region starting at LBA 131072. The full installer—not the Live snapshot path—requires an all-zero disk of at least 128 MiB and scans every sector before writing.
- When multiple ATA devices are present, storage prefers an installed system's C_OSFS region over unrelated blank disks. Existing valid C_OSFS volumes are mounted subject to the LBA28 and snapshot limits.
- The installer checks the full capacity from ATA IDENTIFY and refuses unknown or LBA48 capacities that exceed the LBA28-addressable range. Keep valuable or partitioned disks disconnected; this experimental format is not a substitute for backups.

## On-disk layout and commit protocol

C_OSFS LBAs are relative to its base. A standalone Live volume uses base LBA 0; an installed system uses base LBA 131072, after the 64 MiB boot area.

| Relative LBA / region | Purpose |
|---|---|
| 0 | Must be zero for new-volume creation; otherwise unused by C_OSFS |
| 1 | C_OSFS superblock A |
| 2 | C_OSFS superblock B |
| 3 onward | Two equal, alternating snapshot slots covering the remaining reserved region |

Each superblock stores the `C_OSFS1` signature, format version, header size, generation, active slot index and range, payload length, payload CRC32, and superblock CRC32. The maximum VFS snapshot is 8 MiB. Mount validates both superblocks and snapshots, then selects the newest valid generation; if its payload is corrupt, it falls back to the older valid generation.

A commit serializes the current VFS, writes the inactive slot, reads it back and verifies CRC32, then writes and verifies the alternate superblock. The previous committed slot remains intact until the new superblock is valid. ATA writes flush the drive cache when supported. If a write fails, VFS changes remain dirty in memory and the storage state reports an error; they are not claimed as durable.

## VFS snapshot and GUI preferences

The snapshot stream has a 20-byte `COVFSNAP` version-1 header, followed by 16-byte records and their name/data bytes. Records preserve VFS node indexes, parent indexes, file/directory type, binary flags, names, and exact file lengths; binary blobs are not treated as NUL-terminated text.

The installer/OOBE stores `LANG`, `REGION`, `KEYBOARD`, and `PROFILE_NAME` in `/etc/locale.conf` and `/home/user/first-run.txt`. Settings stores `DARK_MODE`, `ACCENT`, and `WALLPAPER` in `/etc/appearance.conf`. These files use the same VFS snapshot path as ordinary files. On boot, C_OSFS restores the VFS before the installer and desktop load those preferences. Without a writable C_OSFS volume, the UI indicates that data is RAM-only.

## Tests and QEMU

- `make test-ata` covers ATA PIO protocol behavior with mocked ports, including preservation of full LBA48 capacity for installer safety checks.
- `make test-vfs` and `make test-storage` cover snapshot encoding, text/binary file restore, locale/theme file restore, alternating commits, corrupt-newest fallback, bounded Live-volume blank detection, and refusal to write unknown media.
- `make test-system-install` covers full-device blank scans, last-sector detection, scan/write race protection, refusing unsupported capacities, architecture-specific GRUB selection, image read-back verification, the C_OSFS data-area layout, and the boot-test harness's default-selection/data-boundary checks.
- `make run` creates `build/c_os-data.raw` as a 64 MiB disk if it does not exist, and connects it as IDE primary master.
- `make storage-boot-test` builds a test ISO, starts QEMU on a fresh blank 64 MiB raw IDE disk, commits a file plus locale/theme preferences, then boots again from the same disk and verifies their restoration.
- `make system-install-boot-test` builds a test ISO, runs the real installer path against a fresh 128 MiB disk, checks that the reserved C_OSFS region remains untouched, and boots both installed kernels through BIOS and UEFI/OVMF. This end-to-end target requires `grub-mkrescue`, `xorriso`, QEMU, and OVMF.
