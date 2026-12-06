#!/usr/bin/env python3
"""Verify C_OS ISO contents, BIOS/UEFI catalog, and the 150 MiB size ceiling."""

from __future__ import annotations

import argparse
import shutil
import subprocess
import sys
from pathlib import Path

MAX_ISO_BYTES = 150 * 1024 * 1024
REQUIRED_PATHS = {
    "BOOT/BZIMAGE",
    "BOOT/INITRD",
    "BOOT/GRUB/GRUB.CFG",
    "BOOT/GRUB/GRUB-ELTORITO.IMG",
    "BOOT/FAT.EFI",
}


def fail(message: str) -> int:
    print(f"ERROR: {message}", file=sys.stderr)
    return 1


def run_xorriso(xorriso: str, iso: Path, *args: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [xorriso, "-indev", str(iso), *args],
        text=True,
        capture_output=True,
        check=False,
    )


def normalize_path(value: str) -> str:
    path = value.strip().lstrip("./").split(";", maxsplit=1)[0]
    return path.strip("/").upper()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("iso", type=Path)
    parser.add_argument("--xorriso", help="xorriso executable (defaults to PATH lookup)")
    args = parser.parse_args()

    iso = args.iso.resolve()
    if not iso.is_file():
        return fail(f"ISO does not exist: {iso}")
    size = iso.stat().st_size
    if size > MAX_ISO_BYTES:
        return fail(
            f"ISO is {size} bytes ({size / 1048576:.2f} MiB), over the 150 MiB limit"
        )

    xorriso = args.xorriso or shutil.which("xorriso")
    if not xorriso:
        return fail("xorriso is required to inspect the generated ISO")

    listing = run_xorriso(xorriso, iso, "-find", "/", "-type", "f", "-exec", "echo")
    if listing.returncode:
        return fail(f"xorriso could not list {iso}:\n{listing.stderr.strip()}")
    paths = {
        normalize_path(line)
        for line in listing.stdout.splitlines()
        if line.strip().startswith("/")
    }
    missing = sorted(REQUIRED_PATHS - paths)
    if missing:
        return fail("ISO is missing required paths: " + ", ".join(missing))

    boot = run_xorriso(xorriso, iso, "-report_el_torito", "plain")
    report = boot.stdout + boot.stderr
    upper_report = report.upper()
    if boot.returncode or "EL TORITO" not in upper_report:
        return fail(f"ISO has no readable El Torito boot catalog:\n{report.strip()}")
    lower_report = report.lower()
    if "/boot/grub/grub-eltorito.img" not in lower_report or "/boot/fat.efi" not in lower_report:
        return fail(
            "ISO El Torito catalog must reference both the BIOS GRUB image and EFI FAT image:\n"
            + report.strip()
        )

    print(
        "C_OS ISO OK: BIOS + UEFI boot entries, Linux kernel, initrd, and GRUB files; "
        f"{size} bytes ({size / 1048576:.2f} MiB, limit 150 MiB)."
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
