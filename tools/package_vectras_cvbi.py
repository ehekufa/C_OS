#!/usr/bin/env python3
"""Create a Vectras Community ROM (.cvbi) package for C_OS.

Vectras .cvbi files are ZIP packages containing rom-data.json and the files
referenced by that config. The package imports a VM configured to boot the
C_OS GRUB ISO as its CD-ROM and includes a fresh, blank IDE data disk.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import tempfile
import zipfile

DATA_DISK_SIZE_MIB = 64
DATA_DISK_NAME = "c_os-data.img"
ISO_NAME = "c_os.iso"
CONFIG_NAME = "rom-data.json"


def vectras_rom_config() -> dict[str, object]:
    """Return the Vectras Community DataMainRoms-compatible config."""
    return {
        "title": "C_OS 25.10",
        "icon": "",
        "machine": 1,            # i440FX / QEMU `pc` in Vectras Community.
        "cpu": 2,                # qemu32 in the x86 CPU selector.
        "cores": 0,              # First selector entry: one vCPU.
        "threads": 0,            # Vectras stores the selector index; zero means one thread.
        "nvirt": False,
        "memory": 256,  # Leave more physical RAM for the Android host and QEMU itself.
        "battery": False,
        "mouse": 0,              # Default PS/2 mouse.
        "keyboard": 0,           # Default PS/2 keyboard.
        "drive": DATA_DISK_NAME,
        "hd1": "",
        "cdrom": ISO_NAME,
        "cdrom1": "",
        "fda": "",
        "fdb": "",
        "sharedFolder": False,
        "graphicCard": 2,        # Explicit Standard VGA for VBE / Bochs DISPI compatibility.
        "networkCard": 0,
        "wifi": False,
        "soundCard": 0,
        "bootFrom": 2,           # Vectras boot selector: CD-ROM (`d`).
        "isShowBootMenu": False,
        "isUseLocalTime": True,
        "isUseUefi": False,
        "isUseDefaultBios": True,
        "accel": 1,              # TCG single-threaded for broad device compatibility.
        "qemu": "",
        "arch": "i386",
        "author": "C_OS",
        "desc": "C_OS 25.10 x86 boot media with a blank 64 MiB IDE data disk.",
        # Vectras Community currently checks for this field's presence on import.
        "versioncode": 157,
    }


def validate_cvbi(path: Path) -> None:
    """Check the archive shape and config fields expected by Vectras import."""
    required_names = {CONFIG_NAME, ISO_NAME, DATA_DISK_NAME}
    with zipfile.ZipFile(path, "r") as archive:
        names = set(archive.namelist())
        missing = required_names - names
        if missing:
            raise ValueError(f"CVBI is missing required entries: {', '.join(sorted(missing))}")
        if names != required_names:
            extra = names - required_names
            raise ValueError(f"CVBI has unexpected entries: {', '.join(sorted(extra))}")
        if archive.testzip() is not None:
            raise ValueError("CVBI ZIP integrity check failed")

        config = json.loads(archive.read(CONFIG_NAME))
        expected_values = {
            "arch": "i386",
            "drive": DATA_DISK_NAME,
            "cdrom": ISO_NAME,
            "bootFrom": 2,
            "graphicCard": 2,
            "isUseUefi": False,
        }
        for key, expected in expected_values.items():
            if config.get(key) != expected:
                raise ValueError(f"CVBI config {key!r} must be {expected!r}")

        if archive.getinfo(ISO_NAME).file_size <= 0:
            raise ValueError("The packaged C_OS ISO is empty")
        expected_disk_size = DATA_DISK_SIZE_MIB * 1024 * 1024
        if archive.getinfo(DATA_DISK_NAME).file_size != expected_disk_size:
            raise ValueError(f"The IDE data disk must be exactly {DATA_DISK_SIZE_MIB} MiB")


def build_cvbi(iso_path: Path, output_path: Path) -> None:
    iso_path = iso_path.resolve()
    output_path = output_path.resolve()
    if not iso_path.is_file() or iso_path.stat().st_size == 0:
        raise ValueError(f"Input ISO is missing or empty: {iso_path}")
    if iso_path == output_path:
        raise ValueError("Output CVBI path must differ from the input ISO path")

    output_path.parent.mkdir(parents=True, exist_ok=True)
    config_bytes = (json.dumps(vectras_rom_config(), indent=2) + "\n").encode("utf-8")
    disk_size = DATA_DISK_SIZE_MIB * 1024 * 1024

    with tempfile.TemporaryDirectory(prefix="c_os-vectras-", dir=output_path.parent) as temp_dir:
        data_disk = Path(temp_dir) / DATA_DISK_NAME
        with data_disk.open("wb") as disk_file:
            disk_file.truncate(disk_size)

        with zipfile.ZipFile(
            output_path,
            mode="w",
            compression=zipfile.ZIP_DEFLATED,
            compresslevel=6,
        ) as archive:
            archive.writestr(CONFIG_NAME, config_bytes)
            archive.write(iso_path, ISO_NAME)
            archive.write(data_disk, DATA_DISK_NAME)

    validate_cvbi(output_path)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso", type=Path, default=Path("c_os.iso"), help="C_OS GRUB ISO")
    parser.add_argument(
        "--output",
        type=Path,
        default=Path("build/c_os-vectras.cvbi"),
        help="output Vectras Community .cvbi package",
    )
    args = parser.parse_args()

    try:
        build_cvbi(args.iso, args.output)
    except (OSError, ValueError, zipfile.BadZipFile, json.JSONDecodeError) as exc:
        parser.error(str(exc))

    print(f"Created Vectras Community package: {args.output}")
    print(f"Contains {ISO_NAME}, {DATA_DISK_NAME} ({DATA_DISK_SIZE_MIB} MiB), and {CONFIG_NAME}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
