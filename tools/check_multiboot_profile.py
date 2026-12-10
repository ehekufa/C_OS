#!/usr/bin/env python3
"""Check the static Multiboot/video profile used by the Vectras QEMU target."""

from __future__ import annotations

import struct
import sys
from pathlib import Path

MB1_MAGIC = 0x1BADB002
MB2_MAGIC = 0xE85250D6
PROFILE_WIDTH = 1024
PROFILE_HEIGHT = 600
PROFILE_BPP = 32


def fail(message: str) -> None:
    raise SystemExit(f"C_OS boot-profile check failed: {message}")


def find_header(image: bytes, magic: int, alignment: int, limit: int) -> int:
    needle = struct.pack("<I", magic)
    end = min(len(image), limit)
    offset = image.find(needle, 0, end)
    while offset >= 0 and offset % alignment:
        offset = image.find(needle, offset + 1, end)
    if offset < 0:
        fail(f"Multiboot magic 0x{magic:08x} not found/aligned in first {limit} bytes")
    return offset


def check_elf_arch(image: bytes) -> int:
    if len(image) < 64 or image[:4] != b"\x7fELF":
        fail("kernel is not a complete ELF image")
    if image[5] != 1:
        fail("kernel must be little-endian")
    elf_class = image[4]
    machine = struct.unpack_from("<H", image, 18)[0]
    if elf_class == 1 and machine == 3:
        return 32
    if elf_class == 2 and machine == 62:
        return 64
    fail(f"unsupported ELF class/machine pair: class={elf_class}, machine={machine}")


def check_multiboot2(image: bytes) -> None:
    offset = find_header(image, MB2_MAGIC, 8, 32768)
    if offset + 16 > len(image):
        fail("truncated Multiboot2 header")

    magic, architecture, length, checksum = struct.unpack_from("<IIII", image, offset)
    if magic != MB2_MAGIC or architecture != 0:
        fail("Multiboot2 header has an unsupported architecture")
    if length < 24 or length % 8 != 0 or offset + length > len(image):
        fail("invalid Multiboot2 header length")
    if (magic + architecture + length + checksum) & 0xFFFFFFFF:
        fail("Multiboot2 header checksum is invalid")

    found_fb_request = False
    found_end = False
    cursor = offset + 16
    header_end = offset + length
    while cursor + 8 <= header_end:
        tag_type, tag_flags, tag_size = struct.unpack_from("<HHI", image, cursor)
        if tag_size < 8 or cursor + tag_size > header_end:
            fail("invalid Multiboot2 header tag bounds")
        if tag_type == 0:
            if tag_size != 8:
                fail("invalid Multiboot2 end tag")
            found_end = True
            break
        if tag_type == 5:
            if tag_size != 20:
                fail("invalid Multiboot2 framebuffer request size")
            width, height, bpp = struct.unpack_from("<III", image, cursor + 8)
            found_fb_request = (width, height, bpp) == (
                PROFILE_WIDTH,
                PROFILE_HEIGHT,
                PROFILE_BPP,
            )
        cursor += (tag_size + 7) & ~7

    if not found_end:
        fail("Multiboot2 header has no end tag")
    if not found_fb_request:
        fail(f"Multiboot2 framebuffer request is not {PROFILE_WIDTH}x{PROFILE_HEIGHT}x{PROFILE_BPP}")


def check_multiboot1(image: bytes) -> None:
    offset = find_header(image, MB1_MAGIC, 4, 8192)
    if offset + 48 > len(image):
        fail("truncated Multiboot1 header")
    fields = struct.unpack_from("<12I", image, offset)
    magic, flags, checksum = fields[:3]
    if magic != MB1_MAGIC or (magic + flags + checksum) & 0xFFFFFFFF:
        fail("Multiboot1 header checksum is invalid")
    if (flags & 0x7) != 0x7:
        fail("Multiboot1 must request alignment, memory info and video info")
    mode_type, width, height, bpp = fields[8:12]
    if (mode_type, width, height, bpp) != (
        0,
        PROFILE_WIDTH,
        PROFILE_HEIGHT,
        PROFILE_BPP,
    ):
        fail(f"Multiboot1 video request is not linear {PROFILE_WIDTH}x{PROFILE_HEIGHT}x{PROFILE_BPP}")


def check_grub_config(root: Path, bits: int) -> None:
    config_name = "grub-x86_64.cfg" if bits == 64 else "grub.cfg"
    config_path = root / "iso/boot/grub" / config_name
    try:
        config = config_path.read_text(encoding="utf-8")
    except OSError as exc:
        fail(f"cannot read {config_path}: {exc}")
    if "set gfxmode=1024x600x32,1024x768x32,1280x720x32,auto" not in config:
        fail("GRUB mode order does not prefer the low-overhead 1024x600 mode")
    if "set gfxpayload=keep" not in config:
        fail("GRUB must keep its graphics mode for the kernel")
    if "multiboot2 /boot/kernel.elf" not in config:
        fail(f"{config_name} must load the kernel with Multiboot2")


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit(f"usage: {Path(sys.argv[0]).name} KERNEL.ELF")
    kernel_path = Path(sys.argv[1])
    try:
        image = kernel_path.read_bytes()
    except OSError as exc:
        fail(f"cannot read {kernel_path}: {exc}")

    root = Path(__file__).resolve().parents[1]
    bits = check_elf_arch(image)
    if bits == 32:
        check_multiboot1(image)
    check_multiboot2(image)
    check_grub_config(root, bits)
    protocols = "Multiboot1/2" if bits == 32 else "Multiboot2"
    print(f"ELF{bits} {protocols} and {PROFILE_WIDTH}x{PROFILE_HEIGHT}x{PROFILE_BPP} GRUB requests verified (static check only).")


if __name__ == "__main__":
    main()
