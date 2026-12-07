#!/usr/bin/env python3
"""Mark a GRUB hybrid ISO for safe C_OS raw-disk installation."""

from __future__ import annotations

import argparse
from pathlib import Path
import sys

PVD_OFFSET = 16 * 2048
PVD_VOLUME_ID_OFFSET = 40
PVD_VOLUME_ID_SIZE = 32
PVD_SIGNATURE = b"CD001"
INSTALL_VOLUME_ID = b"COS_INST_V1"
ARCH_DEFAULT_LINE = b"set default=0\n"
MAX_IMAGE_BYTES = 64 * 1024 * 1024
SECTOR_SIZE = 512


def _check_boot_area_size(size: int) -> None:
    if size >= MAX_IMAGE_BYTES:
        raise ValueError(
            f"boot image is {size} bytes; it must be smaller than "
            f"the {MAX_IMAGE_BYTES}-byte boot area"
        )


def prepare(source: Path, destination: Path) -> None:
    _check_boot_area_size(source.stat().st_size)
    image = bytearray(source.read_bytes())
    if len(image) <= PVD_OFFSET + 2048:
        raise ValueError("input is too small to be an ISO9660 image")
    _check_boot_area_size(len(image))
    if len(image) % SECTOR_SIZE:
        image.extend(b"\0" * (SECTOR_SIZE - len(image) % SECTOR_SIZE))

    pvd = PVD_OFFSET
    if image[pvd] != 1 or image[pvd + 1 : pvd + 6] != PVD_SIGNATURE or image[pvd + 6] != 1:
        raise ValueError("GRUB did not produce a valid ISO9660 primary volume descriptor")
    volume_id = INSTALL_VOLUME_ID.ljust(PVD_VOLUME_ID_SIZE, b" ")
    image[pvd + PVD_VOLUME_ID_OFFSET : pvd + PVD_VOLUME_ID_OFFSET + PVD_VOLUME_ID_SIZE] = volume_id

    if image[510:512] != b"\x55\xaa":
        raise ValueError("GRUB image is missing the hybrid MBR signature; it cannot be installed as a disk")
    if image.count(ARCH_DEFAULT_LINE) != 1:
        raise ValueError("installed GRUB config must contain exactly one 'set default=0' line")

    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_bytes(image)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, required=True, help="grub-mkrescue output")
    parser.add_argument("--output", type=Path, required=True, help="marked install image")
    args = parser.parse_args()
    try:
        prepare(args.input, args.output)
    except (OSError, ValueError) as exc:
        print(f"prepare_install_image: {exc}", file=sys.stderr)
        return 1
    print(f"Prepared install image: {args.output} ({args.output.stat().st_size} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
