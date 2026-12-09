#!/usr/bin/env python3
"""Boot a packaged C_OS HDD image directly from BIOS in QEMU."""

from __future__ import annotations

import argparse
from pathlib import Path
import subprocess
import sys
import tempfile
import time

BOOT_MARKERS = (
    "[C_OS:BOOT] arch-i386",
    "[C_OS:BOOT] installed-system-detected",
    "[C_OS:BOOT] installer-start",
)


def _read_log(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8", errors="replace")
    except FileNotFoundError:
        return ""


def boot_disk(disk: Path, qemu: str, timeout: float) -> None:
    disk = disk.resolve()
    if not disk.is_file() or disk.stat().st_size != 128 * 1024 * 1024:
        raise ValueError(f"expected a 128 MiB raw HDD image: {disk}")

    with tempfile.TemporaryDirectory(prefix="c_os_hdd_boot_") as temporary:
        root = Path(temporary)
        log_path = root / "serial.log"
        stderr_path = root / "qemu.stderr"
        command = [
            qemu,
            "-machine", "pc",
            "-cpu", "qemu64",
            "-m", "512M",
            "-vga", "std",
            "-display", "none",
            "-serial", f"file:{log_path}",
            "-no-reboot",
            "-boot", "order=c",
            "-drive", f"file={disk},format=raw,if=ide,index=0",
        ]
        with stderr_path.open("w+b") as stderr:
            process = subprocess.Popen(
                command,
                stdin=subprocess.DEVNULL,
                stdout=subprocess.DEVNULL,
                stderr=stderr,
            )
            deadline = time.monotonic() + timeout
            failure: Exception | None = None
            try:
                while time.monotonic() < deadline:
                    log = _read_log(log_path)
                    if all(marker in log for marker in BOOT_MARKERS):
                        print("C_OS HDD image booted directly from BIOS in QEMU.")
                        return
                    status = process.poll()
                    if status is not None:
                        raise RuntimeError(
                            f"QEMU exited with status {status} before boot markers.\n"
                            f"Serial log:\n{log[-12000:]}"
                        )
                    time.sleep(0.1)
                log = _read_log(log_path)
                raise TimeoutError(
                    f"timed out waiting for installed-system boot markers.\n"
                    f"Serial log:\n{log[-12000:]}"
                )
            except Exception as exc:
                failure = exc
            finally:
                if process.poll() is None:
                    process.terminate()
                    try:
                        process.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        process.kill()
                        process.wait(timeout=5)

            if failure is not None:
                stderr.seek(0)
                error_text = stderr.read()[-6000:].decode(errors="replace")
                if error_text:
                    raise RuntimeError(f"{failure}\nQEMU stderr:\n{error_text}") from failure
                raise failure


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--disk", type=Path, required=True,
                        help="packaged 128 MiB C_OS HDD image")
    parser.add_argument("--qemu", default="qemu-system-x86_64",
                        help="QEMU executable used for BIOS boot")
    parser.add_argument("--timeout", type=float, default=45.0,
                        help="maximum seconds to wait for the guest boot markers")
    args = parser.parse_args()
    try:
        boot_disk(args.disk, args.qemu, args.timeout)
    except Exception as exc:
        print(f"hdd_image_boot_test: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
