#!/usr/bin/env python3
"""Install C_OS to a blank IDE disk, then boot both installed kernels."""

from __future__ import annotations

import argparse
from pathlib import Path
import subprocess
import sys
import tempfile
import time

SECTOR_SIZE = 512
BOOT_REGION_BYTES = 64 * 1024 * 1024
DATA_REGION_BYTES = 64 * 1024 * 1024
DATA_REGION_OFFSET = BOOT_REGION_BYTES
PVD_SECTOR = 64
PVD_ID_OFFSET = 40
INSTALL_VOLUME_ID = b"COS_INST_V1"
ARCH_DEFAULT_PREFIX = b"set default="
INSTALL_MARKER = "[VECTRAS-BOOT] system-install-complete"
ARCH_SELECTION_MARKERS = (
    "[VECTRAS-BOOT] system-install-target-x86_64-selected",
    "[VECTRAS-BOOT] system-install-target-i386-selected",
)
INSTALL_FAILURE_MARKERS = (
    "[VECTRAS-BOOT] system-install-start-failed",
    "[VECTRAS-BOOT] system-install-preflight-failed",
    "[VECTRAS-BOOT] system-install-failed",
)


def read_log(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8", errors="replace")
    except FileNotFoundError:
        return ""


def stop(process: subprocess.Popen[bytes]) -> None:
    if process.poll() is not None:
        return
    process.terminate()
    try:
        process.wait(timeout=5)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait(timeout=5)


def wait_for_markers(process: subprocess.Popen[bytes], log: Path,
                     markers: tuple[str, ...], timeout: float,
                     phase: str) -> str:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        text = read_log(log)
        failure = next((marker for marker in INSTALL_FAILURE_MARKERS if marker in text), None)
        if failure:
            raise RuntimeError(f"guest reported installation failure: {failure}\n{text[-12000:]}")
        if all(marker in text for marker in markers):
            return text
        status = process.poll()
        if status is not None:
            raise RuntimeError(
                f"QEMU exited during {phase} before reaching {markers!r} "
                f"(status {status})\nSerial log:\n{text[-12000:]}"
            )
        time.sleep(0.1)
    text = read_log(log)
    raise TimeoutError(
        f"Timed out during {phase} waiting for {markers!r}.\n"
        f"Serial log:\n{text[-12000:]}"
    )


def run_phase(command: list[str], log: Path, markers: tuple[str, ...],
              timeout: float, phase: str) -> str:
    stderr_path = log.with_suffix(".stderr")
    with stderr_path.open("w+b") as stderr:
        process = subprocess.Popen(
            command,
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=stderr,
        )
        try:
            text = wait_for_markers(process, log, markers, timeout, phase)
        except Exception as exc:
            stop(process)
            stderr.flush()
            stderr.seek(0)
            error_text = stderr.read()[-6000:].decode(errors="replace")
            if error_text:
                raise RuntimeError(f"{exc}\nQEMU stderr:\n{error_text}") from exc
            raise
        stop(process)
        return text


def _is_zero_region(disk_path: Path, offset: int, length: int) -> bool:
    with disk_path.open("rb") as disk:
        disk.seek(offset)
        remaining = length
        while remaining:
            chunk = disk.read(min(1024 * 1024, remaining))
            if not chunk or chunk.count(b"\0") != len(chunk):
                return False
            remaining -= len(chunk)
    return True


def verify_installed_image(disk_path: Path, expected_arch: str) -> bytes:
    if expected_arch not in ("i386", "x86_64"):
        raise ValueError(f"unsupported installed architecture: {expected_arch}")
    with disk_path.open("rb") as disk:
        boot_sector = disk.read(SECTOR_SIZE)
        if boot_sector[510:512] != b"\x55\xaa":
            raise RuntimeError("installed disk has no MBR boot signature")
        disk.seek(PVD_SECTOR * SECTOR_SIZE)
        pvd = disk.read(SECTOR_SIZE)
        if (len(pvd) != SECTOR_SIZE or pvd[0] != 1 or pvd[1:6] != b"CD001" or
                pvd[6] != 1 or pvd[PVD_ID_OFFSET:PVD_ID_OFFSET + len(INSTALL_VOLUME_ID)] != INSTALL_VOLUME_ID):
            raise RuntimeError("installed disk is missing the marked ISO9660 boot image")
        disk.seek(0)
        boot_area = disk.read(BOOT_REGION_BYTES)
    expected_default = b"set default=" + (b"0" if expected_arch == "i386" else b"1") + b"\n"
    other_default = b"set default=" + (b"1" if expected_arch == "i386" else b"0") + b"\n"
    if boot_area.count(expected_default) == 0 or boot_area.count(other_default) != 0:
        raise RuntimeError(
            f"installed GRUB configs do not consistently select {expected_arch} by default"
        )
    if not _is_zero_region(disk_path, DATA_REGION_OFFSET, DATA_REGION_BYTES):
        raise RuntimeError("install image wrote into the reserved C_OSFS data region")
    return boot_area


def set_installed_default_architecture(disk_path: Path, arch: str) -> bytes:
    if arch not in ("i386", "x86_64"):
        raise ValueError(f"unsupported installed architecture: {arch}")
    current = b"set default=" + (b"1" if arch == "i386" else b"0") + b"\n"
    new_value = b"0" if arch == "i386" else b"1"
    new_default = ARCH_DEFAULT_PREFIX + new_value + b"\n"
    with disk_path.open("r+b") as disk:
        boot_area = disk.read(BOOT_REGION_BYTES)
        if boot_area.count(current) == 0 or boot_area.count(new_default) != 0:
            raise RuntimeError(f"cannot select {arch}: installed GRUB defaults are inconsistent")
        updated_boot_area = bytearray(boot_area)
        offset = 0
        while True:
            line_offset = boot_area.find(current, offset)
            if line_offset < 0:
                break
            value_offset = line_offset + len(ARCH_DEFAULT_PREFIX)
            updated_boot_area[value_offset] = new_value[0]
            disk.seek(value_offset)
            disk.write(new_value)
            offset = line_offset + len(current)
        disk.flush()
    return bytes(updated_boot_area)


def run_installed_boot(qemu_x86_64: str, disk: Path, root: Path, firmware: str,
                       arch: str, timeout: float,
                       ovmf_code: Path | None, ovmf_vars: Path | None) -> None:
    if firmware not in ("bios", "uefi"):
        raise ValueError(f"unsupported firmware: {firmware}")
    log = root / f"installed-{firmware}-{arch}-serial.log"
    command = [
        qemu_x86_64,
        "-machine", "pc",
        "-cpu", "qemu64",
        "-m", "512M",
        "-vga", "std",
        "-display", "none",
        "-serial", f"file:{log}",
        "-no-reboot",
        "-boot", "order=c",
    ]
    if firmware == "uefi":
        if ovmf_code is None or ovmf_vars is None:
            raise ValueError("UEFI boot requested without both OVMF firmware files")
        vars_copy = root / f"OVMF_VARS_{arch}.fd"
        vars_copy.write_bytes(ovmf_vars.read_bytes())
        command.extend([
            "-drive", f"if=pflash,format=raw,readonly=on,file={ovmf_code}",
            "-drive", f"if=pflash,format=raw,file={vars_copy}",
        ])
    command.extend(["-drive", f"file={disk},format=raw,if=ide,index=0"])

    firmware_name = "SeaBIOS" if firmware == "bios" else "UEFI/OVMF"
    markers = (
        f"[C_OS:BOOT] arch-{arch}",
        "[C_OS:BOOT] installed-system-detected",
        "[C_OS:BOOT] installer-start",
    )
    run_phase(command, log, markers, timeout,
              f"booting the installed {arch} system through {firmware_name}")


def run_test(iso: Path, disk: Path, qemu_live: str, qemu_x86_64: str,
             ovmf_code: Path | None, ovmf_vars: Path | None,
             timeout: float) -> None:
    iso = iso.resolve()
    disk = disk.resolve()
    if not iso.is_file() or iso.stat().st_size == 0:
        raise ValueError(f"install-test ISO is missing or empty: {iso}")
    if not disk.is_file() or disk.stat().st_size < 128 * 1024 * 1024:
        raise ValueError(f"test disk must be at least 128 MiB: {disk}")
    if (ovmf_code is None) != (ovmf_vars is None):
        raise ValueError("provide both --ovmf-code and --ovmf-vars for the UEFI phase")
    if ovmf_code is not None and (not ovmf_code.is_file() or not ovmf_vars.is_file()):
        raise ValueError("OVMF_CODE and OVMF_VARS must both be existing files")
    with disk.open("rb") as disk_file:
        while True:
            chunk = disk_file.read(1024 * 1024)
            if not chunk:
                break
            if chunk.count(b"\0") != len(chunk):
                raise ValueError(f"refusing to run against non-empty test disk: {disk}")

    with tempfile.TemporaryDirectory(prefix="c_os_system_install_") as temporary:
        root = Path(temporary)
        install_log = root / "install-serial.log"

        install_command = [
            qemu_live,
            "-machine", "pc",
            "-cpu", "qemu64",
            "-m", "256M",
            "-vga", "std",
            "-display", "none",
            "-serial", f"file:{install_log}",
            "-no-reboot",
            "-boot", "order=d",
            "-cdrom", str(iso),
            "-drive", f"file={disk},format=raw,if=ide,index=0",
        ]
        run_phase(install_command, install_log,
                  (*ARCH_SELECTION_MARKERS, INSTALL_MARKER), timeout,
                  "installing to the blank disk")
        installed_boot_area = verify_installed_image(disk, "x86_64")

        firmware_paths = ["bios"]
        if ovmf_code is not None and ovmf_vars is not None:
            firmware_paths.append("uefi")
        for firmware in firmware_paths:
            run_installed_boot(qemu_x86_64, disk, root, firmware, "x86_64",
                               timeout, ovmf_code, ovmf_vars)
        with disk.open("rb") as installed_disk:
            if installed_disk.read(BOOT_REGION_BYTES) != installed_boot_area:
                raise RuntimeError("x86_64 boot modified the installed boot region")

        # The install target is a GRUB default, so exercise the other bundled
        # kernel from the same byte-verified hybrid image as well.
        installed_boot_area = set_installed_default_architecture(disk, "i386")
        for firmware in firmware_paths:
            run_installed_boot(qemu_x86_64, disk, root, firmware, "i386",
                               timeout, ovmf_code, ovmf_vars)

        with disk.open("rb") as installed_disk:
            final_boot_area = installed_disk.read(BOOT_REGION_BYTES)
        if final_boot_area != installed_boot_area:
            raise RuntimeError("boot firmware changed the installed boot region")

    tested_firmware = "BIOS and UEFI/OVMF" if ovmf_code is not None else "BIOS"
    print("C_OS installed to an all-zero 128 MiB disk; both kernels booted via "
          f"{tested_firmware}, with C_OSFS kept beyond the boot region.")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso", type=Path, required=True, help="install-test live ISO")
    parser.add_argument("--disk", type=Path, required=True, help="blank 128 MiB IDE test disk")
    parser.add_argument("--qemu-live", default="qemu-system-x86_64",
                        help="QEMU executable for the i386 live installer (with a 64-bit CPU)")
    parser.add_argument("--qemu-x86_64", default="qemu-system-x86_64")
    parser.add_argument("--ovmf-code", type=Path,
                        help="OVMF_CODE firmware image for the optional UEFI boot phase")
    parser.add_argument("--ovmf-vars", type=Path,
                        help="OVMF_VARS template copied to a temporary writable file")
    parser.add_argument("--timeout", type=float, default=300.0,
                        help="maximum seconds allowed for each QEMU phase")
    args = parser.parse_args()
    try:
        run_test(args.iso, args.disk, args.qemu_live, args.qemu_x86_64,
                 args.ovmf_code, args.ovmf_vars, args.timeout)
    except Exception as exc:
        message = str(exc)
        print(message, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
