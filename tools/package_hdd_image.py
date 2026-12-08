#!/usr/bin/env python3
"""Package the prepared C_OS boot image as a complete, blank 128 MiB HDD."""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import shutil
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


def package(boot_image: Path, destination: Path) -> None:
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
            output.flush()
            os.fsync(output.fileno())

        os.replace(temp_path, destination)
        temp_path = None
    finally:
        if temp_path is not None:
            temp_path.unlink(missing_ok=True)

    if destination.stat().st_size != DISK_SIZE_BYTES:
        raise OSError(f"created disk image has an unexpected size: {destination}")

    print(
        f"Created bootable C_OS HDD image: {destination} "
        f"({DISK_SIZE_BYTES} bytes; boot image {boot_size} bytes, "
        f"reserved C_OSFS area {DATA_REGION_BYTES} bytes)"
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--boot-image", type=Path, required=True,
                        help="prepared hybrid install image to write at LBA 0")
    parser.add_argument("--output", type=Path, required=True,
                        help="destination 128 MiB RAW HDD image")
    args = parser.parse_args()
    try:
        package(args.boot_image, args.output)
    except (OSError, ValueError) as exc:
        print(f"package_hdd_image: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
