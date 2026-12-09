#!/usr/bin/env python3
"""Package the prepared C_OS boot image as a complete, blank 128 MiB HDD."""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import shutil
import struct
import sys
import tempfile

from tools.prepare_install_image import (
    INSTALL_VOLUME_ID,
    MAX_IMAGE_BYTES,
    PVD_OFFSET,
    PVD_SIGNATURE,
    PVD_VOLUME_ID_OFFSET,
    PVD_VOLUME_ID_SIZE,
)

SECTOR_SIZE = 512
DATA_REGION_BYTES = 64 * 1024 * 1024
DISK_SIZE_BYTES = MAX_IMAGE_BYTES + DATA_REGION_BYTES
PVD_SIZE = 2048
MBR_SIGNATURE = b"\x55\xaa"
PARTITION_TABLE_OFFSET = 446
PARTITION_ENTRY_SIZE = 16
PARTITION_TABLE_SIZE = 64
V86_BOOT_PARTITION_START_LBA = 1
V86_DATA_PARTITION_START_LBA = MAX_IMAGE_BYTES // SECTOR_SIZE


def _chs_for_lba(lba: int) -> bytes:
    """Encode a conventional 255-head, 63-sector CHS address."""
    sectors_per_cylinder = 255 * 63
    cylinder, remainder = divmod(lba, sectors_per_cylinder)
    if cylinder > 1023:
        return b"\xfe\xff\xff"
    head, sector_index = divmod(remainder, 63)
    sector = sector_index + 1
    return bytes((head, sector | ((cylinder >> 2) & 0xC0), cylinder & 0xFF))


def _partition_entry(*, bootable: bool, partition_type: int,
                     start_lba: int, sector_count: int) -> bytes:
    entry = bytearray(PARTITION_ENTRY_SIZE)
    entry[0] = 0x80 if bootable else 0
    entry[1:4] = _chs_for_lba(start_lba)
    entry[4] = partition_type
    entry[5:8] = _chs_for_lba(start_lba + sector_count - 1)
    struct.pack_into("<II", entry, 8, start_lba, sector_count)
    return bytes(entry)


def _add_v86_partition_boot_sector(disk) -> None:
    """Expose the raw C_OS layout as MBR partitions for partition-based loaders.

    The v86 frontend used by some browsers boots the first MBR partition rather
    than the hybrid ISO boot record. Keep the GRUB MBR code at LBA 0, add an
    active boot-region entry and a C_OSFS data entry, and mirror the GRUB boot
    code into the first partition sector so both loading paths see 0x55AA.
    """
    disk.seek(0)
    mbr = bytearray(disk.read(SECTOR_SIZE))
    if len(mbr) != SECTOR_SIZE or mbr[510:512] != MBR_SIGNATURE:
        raise ValueError("cannot add v86 partition table: invalid hybrid MBR sector")

    boot_sectors = V86_DATA_PARTITION_START_LBA - V86_BOOT_PARTITION_START_LBA
    data_sectors = DISK_SIZE_BYTES // SECTOR_SIZE - V86_DATA_PARTITION_START_LBA
    mbr[PARTITION_TABLE_OFFSET:PARTITION_TABLE_OFFSET + PARTITION_TABLE_SIZE] = bytes(PARTITION_TABLE_SIZE)
    first_entry = _partition_entry(
        bootable=True, partition_type=0x83,
        start_lba=V86_BOOT_PARTITION_START_LBA, sector_count=boot_sectors,
    )
    second_entry = _partition_entry(
        bootable=False, partition_type=0x83,
        start_lba=V86_DATA_PARTITION_START_LBA, sector_count=data_sectors,
    )
    mbr[PARTITION_TABLE_OFFSET:PARTITION_TABLE_OFFSET + PARTITION_ENTRY_SIZE] = first_entry
    second_offset = PARTITION_TABLE_OFFSET + PARTITION_ENTRY_SIZE
    mbr[second_offset:second_offset + PARTITION_ENTRY_SIZE] = second_entry
    mbr[510:512] = MBR_SIGNATURE

    disk.seek(0)
    disk.write(mbr)

    # LBA 1 is in ISO9660's reserved system area. Reuse the GRUB bootstrap
    # there as a partition VBR without the MBR partition table bytes.
    vbr = bytearray(SECTOR_SIZE)
    vbr[:PARTITION_TABLE_OFFSET] = mbr[:PARTITION_TABLE_OFFSET]
    vbr[510:512] = MBR_SIGNATURE
    disk.seek(V86_BOOT_PARTITION_START_LBA * SECTOR_SIZE)
    disk.write(vbr)


def _validate_boot_image(source: Path) -> int:
    size = source.stat().st_size
    if size <= PVD_OFFSET + PVD_SIZE:
        raise ValueError("input is too small to be a C_OS hybrid install image")
    if size >= MAX_IMAGE_BYTES:
        raise ValueError(
            f"boot image is {size} bytes; it must be smaller than the "
            f"{MAX_IMAGE_BYTES}-byte boot region"
        )
    if size % SECTOR_SIZE:
        raise ValueError("boot image size must be a multiple of 512 bytes")

    with source.open("rb") as image:
        image.seek(510)
        if image.read(2) != MBR_SIGNATURE:
            raise ValueError("boot image is missing the hybrid MBR signature")

        image.seek(PVD_OFFSET)
        descriptor = image.read(7)
        if (len(descriptor) != 7 or descriptor[0] != 1
                or descriptor[1:6] != PVD_SIGNATURE or descriptor[6] != 1):
            raise ValueError("boot image does not contain a valid ISO9660 primary volume descriptor")

        image.seek(PVD_OFFSET + PVD_VOLUME_ID_OFFSET)
        volume_id = image.read(PVD_VOLUME_ID_SIZE)
        expected_id = INSTALL_VOLUME_ID.ljust(PVD_VOLUME_ID_SIZE, b" ")
        if volume_id != expected_id:
            raise ValueError("boot image does not have the C_OS install volume marker")

    return size


def package(boot_image: Path, destination: Path, *, v86_compat: bool = False) -> None:
    """Create a 128 MiB raw disk with the hybrid boot image at LBA 0."""
    boot_size = _validate_boot_image(boot_image)
    destination.parent.mkdir(parents=True, exist_ok=True)

    temp_path: Path | None = None
    try:
        with tempfile.NamedTemporaryFile(
            mode="w+b",
            prefix=f".{destination.name}.",
            suffix=".tmp",
            dir=destination.parent,
            delete=False,
        ) as output:
            temp_path = Path(output.name)
            with boot_image.open("rb") as source:
                shutil.copyfileobj(source, output, length=1024 * 1024)
            output.truncate(DISK_SIZE_BYTES)
            if v86_compat:
                _add_v86_partition_boot_sector(output)
            output.flush()
            os.fsync(output.fileno())

        os.replace(temp_path, destination)
        temp_path = None
    finally:
        if temp_path is not None:
            temp_path.unlink(missing_ok=True)

    if destination.stat().st_size != DISK_SIZE_BYTES:
        raise OSError(f"created disk image has an unexpected size: {destination}")

    profile = "v86 MBR-partitioned" if v86_compat else "hybrid MBR"
    print(
        f"Created bootable C_OS HDD image: {destination} "
        f"({DISK_SIZE_BYTES} bytes; {profile}; boot image {boot_size} bytes, "
        f"reserved C_OSFS area {DATA_REGION_BYTES} bytes)"
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--boot-image", type=Path, required=True,
                        help="prepared hybrid install image to write at LBA 0")
    parser.add_argument("--output", type=Path, required=True,
                        help="destination 128 MiB RAW HDD image")
    parser.add_argument("--v86-compat", action="store_true",
                        help="add an MBR partition table and partition boot sector for v86 frontends")
    args = parser.parse_args()
    try:
        package(args.boot_image, args.output, v86_compat=args.v86_compat)
    except (OSError, ValueError) as exc:
        print(f"package_hdd_image: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
