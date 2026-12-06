#!/usr/bin/env python3
"""Check that an Archiso output contains the expected BIOS/UEFI boot payloads."""

from __future__ import annotations

import shutil
import subprocess
import sys
from pathlib import Path


REQUIRED_ISO_PATHS = {
    "BOOT/SYSLINUX/SYSLINUX.CFG",
    "EFI/BOOT/BOOTX64.EFI",
    "COS/BOOT/X86_64/VMLINUZ-LINUX",
    "COS/BOOT/X86_64/INITRAMFS-LINUX.IMG",
    "COS/X86_64/AIROOTFS.SFS",
}


def normalize_iso_path(value: str) -> str:
    path = value.strip().lstrip("./").split(";", maxsplit=1)[0]
    return path.rstrip("/").upper()


def main() -> int:
    if len(sys.argv) != 2:
        print(f"Usage: {Path(sys.argv[0]).name} <c-os-live.iso>", file=sys.stderr)
        return 2

    iso = Path(sys.argv[1])
    if not iso.is_file():
        print(f"ERROR: ISO does not exist: {iso}", file=sys.stderr)
        return 1

    bsdtar = shutil.which("bsdtar")
    if not bsdtar:
        print("ERROR: bsdtar is required to inspect the ISO (install libarchive).", file=sys.stderr)
        return 1

    listing = subprocess.run([bsdtar, "-tf", str(iso)], text=True, capture_output=True)
    if listing.returncode:
        print(f"ERROR: bsdtar could not read {iso}:\n{listing.stderr.strip()}", file=sys.stderr)
        return listing.returncode

    paths = {normalize_iso_path(line) for line in listing.stdout.splitlines() if line.strip()}
    missing = sorted(REQUIRED_ISO_PATHS.difference(paths))
    if missing:
        print("ERROR: ISO is missing required files:", file=sys.stderr)
        for item in missing:
            print(f"  {item}", file=sys.stderr)
        return 1

    xorriso = shutil.which("xorriso")
    if not xorriso:
        print("ERROR: xorriso is required to check the El Torito boot catalog.", file=sys.stderr)
        return 1
    boot_report = subprocess.run(
        [xorriso, "-indev", str(iso), "-report_el_torito", "plain"],
        text=True,
        capture_output=True,
    )
    report = boot_report.stdout + boot_report.stderr
    if boot_report.returncode or "El Torito" not in report:
        print(f"ERROR: no valid El Torito boot catalog was reported for {iso}:\n{report.strip()}", file=sys.stderr)
        return boot_report.returncode or 1

    print(f"Archiso image OK: {iso} contains BIOS/UEFI loaders, x86_64 kernel, initramfs and squashfs rootfs.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
