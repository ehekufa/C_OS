#!/usr/bin/env python3
"""Boot the C_OS ISO under QEMU and run a small live-session smoke test."""

from __future__ import annotations

import argparse
import os
import re
import select
import shutil
import subprocess
import sys
import time
from pathlib import Path

LOGIN_MARKER = b"C_OS> "
SUCCESS_MARKER = re.compile(rb"(?:^|\r?\n)C_OS_SMOKE_OK(?:\r?\n|$)")
SMOKE_COMMAND = (
    "set -e; "
    "printf '\nC_OS_SMOKE_BEGIN\n'; "
    "uname -m; "
    "test -x /usr/bin/c-os-gui; /usr/bin/c-os-gui --version; "
    "singularity --version; "
    "singularity check /usr/share/c-os/examples/hello.rn; "
    "cos list; "
    "printf 'C_OS_SMOKE_OK\n'\n"
)


def fail(message: str, output: bytes = b"") -> int:
    print(f"ERROR: {message}", file=sys.stderr)
    if output:
        print(output.decode("utf-8", errors="replace")[-6000:], file=sys.stderr)
    return 1


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("iso", type=Path)
    parser.add_argument("--timeout", type=int, default=150)
    args = parser.parse_args()

    iso = args.iso.resolve()
    if not iso.is_file():
        return fail(f"ISO does not exist: {iso}")
    qemu = shutil.which("qemu-system-x86_64")
    if not qemu:
        return fail("qemu-system-x86_64 is required for the boot smoke test")

    command = [
        qemu,
        "-machine",
        "accel=tcg",
        "-m",
        "1024",
        "-cdrom",
        str(iso),
        "-boot",
        "order=d",
        "-display",
        "none",
        "-serial",
        "stdio",
        "-monitor",
        "none",
        "-no-reboot",
    ]
    proc = subprocess.Popen(
        command,
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        bufsize=0,
    )
    assert proc.stdin is not None and proc.stdout is not None
    os.set_blocking(proc.stdout.fileno(), False)
    output = bytearray()
    sent = False
    deadline = time.monotonic() + args.timeout

    try:
        while time.monotonic() < deadline:
            if proc.poll() is not None:
                return fail(f"QEMU exited with status {proc.returncode}", bytes(output))
            readable, _, _ = select.select([proc.stdout], [], [], 1.0)
            if readable:
                chunk = os.read(proc.stdout.fileno(), 8192)
                if chunk:
                    output.extend(chunk)
                    if len(output) > 1_000_000:
                        del output[:-500_000]
            if not sent and LOGIN_MARKER in output:
                proc.stdin.write(SMOKE_COMMAND.encode("utf-8"))
                proc.stdin.flush()
                sent = True
            if SUCCESS_MARKER.search(output):
                text = output.decode("utf-8", errors="replace")
                required_markers = (
                    "x86_64",
                    "C_OS Framebuffer Workspace 1.0",
                    "Singularity standalone",
                )
                if any(marker not in text for marker in required_markers):
                    return fail("live session started, but the architecture/GUI/Ran checks failed", bytes(output))
                print("C_OS QEMU smoke test passed: autologin, framebuffer UI binary, shell, Ran SDK, and live helper started.")
                return 0
        reason = "QEMU timed out before autologin" if not sent else "live-session smoke command timed out"
        return fail(reason, bytes(output))
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait(timeout=5)


if __name__ == "__main__":
    raise SystemExit(main())
