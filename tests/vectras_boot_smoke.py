#!/usr/bin/env python3
"""Drive C_OS first-run setup in QEMU using the Vectras Community profile."""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time
from typing import Any

DATA_DISK_SIZE = 64 * 1024 * 1024


class QMPClient:
    def __init__(self, sock: socket.socket):
        self.sock = sock
        self.reader = sock.makefile("rb")
        greeting = self._read_message(time.monotonic() + 10)
        if "QMP" not in greeting:
            raise RuntimeError(f"unexpected QMP greeting: {greeting!r}")
        self.command("qmp_capabilities")

    def _read_message(self, deadline: float) -> dict[str, Any]:
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            raise TimeoutError("timed out waiting for QMP response")
        self.sock.settimeout(remaining)
        line = self.reader.readline()
        if not line:
            raise ConnectionError("QEMU closed the QMP connection")
        message = json.loads(line)
        if not isinstance(message, dict):
            raise RuntimeError(f"invalid QMP message: {message!r}")
        return message

    def command(self, name: str, arguments: dict[str, Any] | None = None,
                timeout: float = 10) -> Any:
        request: dict[str, Any] = {"execute": name}
        if arguments is not None:
            request["arguments"] = arguments
        self.sock.sendall(json.dumps(request).encode("ascii") + b"\r\n")
        deadline = time.monotonic() + timeout
        while True:
            response = self._read_message(deadline)
            if "event" in response:
                continue
            if "error" in response:
                raise RuntimeError(f"QMP {name} failed: {response['error']!r}")
            if "return" in response:
                return response["return"]

    def send_key(self, qcode: str = "enter") -> None:
        self.command("send-key", {
            "keys": [{"type": "qcode", "data": qcode}],
            "hold-time": 100,
        })

    def close(self) -> None:
        try:
            self.reader.close()
        finally:
            self.sock.close()


def connect_qmp(path: Path, process: subprocess.Popen[bytes], timeout: float) -> QMPClient:
    deadline = time.monotonic() + timeout
    last_error: OSError | None = None
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError(f"QEMU exited before opening QMP (status {process.returncode})")
        sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        try:
            sock.connect(os.fspath(path))
            return QMPClient(sock)
        except (OSError, TimeoutError, ConnectionError, json.JSONDecodeError) as exc:
            last_error = exc if isinstance(exc, OSError) else OSError(str(exc))
            sock.close()
            time.sleep(0.1)
    raise TimeoutError(f"could not connect to QMP at {path}: {last_error}")


def read_text(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8", errors="replace")
    except FileNotFoundError:
        return ""


def wait_for_marker(marker: str, serial_log: Path, process: subprocess.Popen[bytes],
                    timeout: float) -> None:
    expected = f"[VECTRAS-BOOT] {marker}"
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if expected in read_text(serial_log):
            print(f"  reached {marker}", flush=True)
            return
        if process.poll() is not None:
            raise RuntimeError(
                f"QEMU exited before {marker} (status {process.returncode})"
            )
        time.sleep(0.1)
    raise TimeoutError(f"timed out waiting for serial marker {marker!r}")


def stop_process(process: subprocess.Popen[bytes] | None) -> None:
    if process is None or process.poll() is not None:
        return
    process.terminate()
    try:
        process.wait(timeout=5)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait(timeout=5)


def run_test(iso: Path, qemu: str, timeout: float) -> None:
    iso = iso.resolve()
    if not iso.is_file() or iso.stat().st_size == 0:
        raise ValueError(f"boot-test ISO is missing or empty: {iso}")

    with tempfile.TemporaryDirectory(prefix="c_os_vb_") as temp_dir:
        root = Path(temp_dir)
        qmp_path = root / "qmp.sock"
        serial_log = root / "serial.log"
        stderr_log = root / "qemu.stderr"
        disk_path = root / "data.img"
        with disk_path.open("wb") as disk:
            disk.truncate(DATA_DISK_SIZE)

        command = [
            qemu,
            "-machine", "pc",
            "-cpu", "qemu32",
            "-smp", "sockets=1,cores=1,threads=1",
            "-m", "512M",
            "-vga", "std",
            "-display", "none",
            "-serial", f"file:{serial_log}",
            "-qmp", f"unix:{qmp_path},server=on,wait=off",
            "-no-reboot",
            "-boot", "order=d",
            "-cdrom", os.fspath(iso),
            "-drive", f"file={disk_path},format=raw,if=ide,index=0",
        ]

        process: subprocess.Popen[bytes] | None = None
        qmp: QMPClient | None = None
        error: Exception | None = None
        passed = False
        try:
            with stderr_log.open("wb") as stderr:
                process = subprocess.Popen(
                    command,
                    stdin=subprocess.DEVNULL,
                    stdout=subprocess.DEVNULL,
                    stderr=stderr,
                )
                try:
                    qmp = connect_qmp(qmp_path, process, min(timeout, 20.0))
                    wait_for_marker("installer-page-0", serial_log, process, timeout)

                    qmp.send_key()
                    wait_for_marker("keyboard-irq", serial_log, process, min(timeout, 5.0))
                    wait_for_marker("keyboard-scancode=", serial_log, process, min(timeout, 5.0))
                    wait_for_marker("keyboard-enter-scan", serial_log, process, min(timeout, 5.0))
                    wait_for_marker("keyboard-enter-polled", serial_log, process, min(timeout, 5.0))
                    wait_for_marker("installer-page-1", serial_log, process, timeout)
                    qmp.send_key()
                    wait_for_marker("installer-terms-accepted", serial_log, process, timeout)
                    qmp.send_key()
                    wait_for_marker("installer-page-2", serial_log, process, timeout)
                    qmp.send_key()
                    wait_for_marker("installer-done", serial_log, process, timeout)

                    wait_for_marker("oobe-page-0", serial_log, process, timeout)
                    qmp.send_key()
                    wait_for_marker("oobe-page-1", serial_log, process, timeout)
                    qmp.send_key()
                    wait_for_marker("oobe-page-2", serial_log, process, timeout)
                    qmp.send_key()
                    wait_for_marker("oobe-done", serial_log, process, timeout)
                    wait_for_marker("desktop-first-frame", serial_log, process, timeout)

                    status = qmp.command("query-status")
                    if not isinstance(status, dict) or status.get("status") != "running":
                        raise RuntimeError(f"QEMU did not stay running at the desktop: {status!r}")
                    time.sleep(1)
                    if process.poll() is not None:
                        raise RuntimeError(
                            f"QEMU exited after reaching the desktop (status {process.returncode})"
                        )
                    passed = True
                except Exception as exc:
                    error = exc
                finally:
                    if qmp is not None:
                        if passed:
                            try:
                                qmp.command("quit", timeout=2)
                            except Exception:
                                pass
                        qmp.close()
                    stop_process(process)

        except OSError as exc:
            error = error or exc
            stop_process(process)

        if error is not None:
            serial = read_text(serial_log)
            stderr = read_text(stderr_log)
            details = [f"Vectras-profile QEMU UI smoke test failed: {error}"]
            if serial:
                details.append("Guest serial log:\n" + serial[-12000:])
            if stderr:
                details.append("QEMU stderr:\n" + stderr[-6000:])
            raise RuntimeError("\n\n".join(details)) from error

    print("Vectras-profile first-run UI reached the desktop and remained running.")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iso", type=Path, required=True, help="boot-test C_OS ISO")
    parser.add_argument("--qemu", default="qemu-system-i386", help="QEMU system emulator")
    parser.add_argument("--timeout", type=float, default=120.0,
                        help="maximum seconds to wait for each boot/UI stage")
    args = parser.parse_args()
    try:
        run_test(args.iso, args.qemu, args.timeout)
    except Exception as exc:
        message = str(exc)
        print(message, file=sys.stderr)
        annotation = message[-4000:].replace("%", "%25").replace("\r", "%0D").replace("\n", "%0A")
        print(f"::error title=Vectras QEMU boot diagnostic::{annotation}", file=sys.stderr)
        summary_path = os.environ.get("GITHUB_STEP_SUMMARY")
        if summary_path:
            with open(summary_path, "a", encoding="utf-8") as summary:
                summary.write("### Vectras-profile QEMU UI boot test failed\n\n")
                summary.write("```text\n" + message[-12000:] + "\n```\n")
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
