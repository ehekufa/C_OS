#!/usr/bin/env python3
"""Export the active native C_OS 32x32 app-icon atlas for the web preview.

The frame order follows cos_gfx::IconId after ICON_START in gui/include/cos_gfx.hpp:
SHOWCASE, BROWSER, FILES, MUSIC, EDITOR, STORE, SETTINGS, TERMINAL, MONITOR.
"""

from __future__ import annotations

import argparse
import struct
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "gui/assets/runtime/cos_app_icons.rgba"
OUTPUT = ROOT / "website/assets/icons"
WIDTH = HEIGHT = 32
FRAME_BYTES = WIDTH * HEIGHT * 4
ICONS = {
    "icon_showcase.png": 0,
    "icon_browser.png": 1,
    "icon_files.png": 2,
    "icon_music.png": 3,
    "icon_editor.png": 4,
    "icon_app_center.png": 5,
    "icon_settings.png": 6,
    "icon_terminal.png": 7,
    "icon_monitor.png": 8,
}


def _png_chunk(kind: bytes, data: bytes) -> bytes:
    return (struct.pack(">I", len(data)) + kind + data +
            struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF))


def _encode_rgba_png(pixels: bytes) -> bytes:
    scanlines = b"".join(
        b"\0" + pixels[y * WIDTH * 4:(y + 1) * WIDTH * 4]
        for y in range(HEIGHT)
    )
    header = struct.pack(">IIBBBBB", WIDTH, HEIGHT, 8, 6, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + _png_chunk(b"IHDR", header) +
            _png_chunk(b"IDAT", zlib.compress(scanlines, 9)) +
            _png_chunk(b"IEND", b""))


def _exported_icons() -> dict[str, bytes]:
    atlas = SOURCE.read_bytes()
    expected = FRAME_BYTES * len(ICONS)
    if len(atlas) != expected:
        raise SystemExit(f"Expected {expected} atlas bytes, found {len(atlas)}")

    output: dict[str, bytes] = {}
    for filename, frame_index in ICONS.items():
        start = frame_index * FRAME_BYTES
        output[filename] = _encode_rgba_png(atlas[start:start + FRAME_BYTES])
    return output


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--check", action="store_true",
        help="fail if the committed website icons do not match the native atlas",
    )
    args = parser.parse_args()

    icons = _exported_icons()
    if args.check:
        stale = [name for name, contents in icons.items()
                 if not (OUTPUT / name).is_file() or (OUTPUT / name).read_bytes() != contents]
        if stale:
            raise SystemExit("Stale or missing website icons: " + ", ".join(stale) +
                             ". Run python3 tools/export_website_app_icons.py")
        print(f"All {len(icons)} website icons match the native atlas")
        return

    OUTPUT.mkdir(parents=True, exist_ok=True)
    for filename, contents in icons.items():
        (OUTPUT / filename).write_bytes(contents)
    print(f"Exported {len(icons)} native C_OS icons to {OUTPUT}")


if __name__ == "__main__":
    main()
