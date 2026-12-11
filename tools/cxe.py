#!/usr/bin/env python3
"""Create, inspect, verify, and extract C_OS .cxe application containers.

CXE v2 adds explicit target-runtime metadata. APK/EXE payloads stay wrapped-only;
a .bin is an explicitly selected flat i386 C_OS image, copied byte-for-byte.
This tool does not validate or execute machine code.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import struct
import sys
import tempfile
from pathlib import Path
from typing import BinaryIO, Dict, List, Optional, Tuple

MAGIC = b"CXE\0"
VERSION = 2
SUPPORTED_VERSIONS = (1, VERSION)
FLAGS = 0
# magic, version, flags, manifest size, payload size, manifest SHA-256, payload SHA-256
HEADER = struct.Struct("<4sHHIQ32s32s")
MAX_MANIFEST_SIZE = 64 * 1024
COPY_CHUNK_SIZE = 1024 * 1024
SUPPORTED_TYPES = {
    ".apk": "android",
    ".exe": "windows",
    ".bin": "native-i386",
}
RUNTIME_IDS = {
    "android": "android-apk",
    "windows": "windows-exe",
    "native-i386": "c_os-cpl3",
}
NATIVE_I386_MAX_BYTES = 1024 * 1024


class CxeError(Exception):
    """Raised for invalid or unsupported CXE containers and inputs."""


def _sha256_file(path: Path) -> Tuple[int, bytes]:
    digest = hashlib.sha256()
    size = 0
    with path.open("rb") as stream:
        while True:
            block = stream.read(COPY_CHUNK_SIZE)
            if not block:
                break
            size += len(block)
            digest.update(block)
    return size, digest.digest()


def _make_temp_file(destination: Path) -> Tuple[Path, BinaryIO]:
    destination.parent.mkdir(parents=True, exist_ok=True)
    fd, temp_name = tempfile.mkstemp(
        prefix=f".{destination.name}.", suffix=".tmp", dir=str(destination.parent)
    )
    return Path(temp_name), os.fdopen(fd, "wb")


def _source_metadata(source: Path, name: Optional[str]) -> Tuple[str, str, str]:
    extension = source.suffix.lower()
    platform = SUPPORTED_TYPES.get(extension)
    if platform is None:
        supported = ", ".join(sorted(SUPPORTED_TYPES))
        raise CxeError(f"unsupported input type {extension or '(no extension)'}; use {supported}")

    app_name = (name if name is not None else source.stem).strip()
    if not app_name:
        raise CxeError("application name cannot be empty")
    if len(app_name) > 128 or "\0" in app_name:
        raise CxeError("application name must be at most 128 characters and contain no NUL")
    return extension, platform, app_name


def pack_file(source_path: Path, output_path: Optional[Path] = None,
              app_name: Optional[str] = None) -> Tuple[Path, Dict[str, object]]:
    """Wrap an APK, EXE, or flat i386 .bin image in CXE v2 without changing its bytes.

    A .bin is explicitly routed as C_OS native code; packaging does not validate
    machine instructions, and the kernel currently assumes entry offset zero.
    """
    source = Path(source_path)
    if not source.is_file():
        raise CxeError(f"input file does not exist or is not a regular file: {source}")

    extension, platform, resolved_name = _source_metadata(source, app_name)
    output = Path(output_path) if output_path is not None else source.with_suffix(".cxe")
    if output.suffix.lower() != ".cxe":
        raise CxeError("output filename must use the .cxe extension")
    if source.resolve() == output.resolve():
        raise CxeError("input and output paths must be different")

    payload_size, payload_digest = _sha256_file(source)
    if platform == "native-i386" and not 1 <= payload_size <= NATIVE_I386_MAX_BYTES:
        raise CxeError("flat native-i386 images must be between 1 byte and 1 MiB")
    is_native = platform == "native-i386"
    manifest: Dict[str, object] = {
        "format": "cxe",
        "version": VERSION,
        "application": {
            "name": resolved_name,
            "source_file": source.name,
            "source_extension": extension,
            "source_platform": platform,
            "payload_size": payload_size,
            "payload_sha256": payload_digest.hex(),
        },
        "execution": {
            "target": platform,
            "runtime": RUNTIME_IDS[platform],
            "architecture": "i386" if is_native else "declared-by-payload",
            "state": "sandboxed" if is_native else "wrapped-only",
        },
    }
    manifest_bytes = json.dumps(
        manifest, ensure_ascii=False, sort_keys=True, separators=(",", ":")
    ).encode("utf-8")
    if len(manifest_bytes) > MAX_MANIFEST_SIZE:
        raise CxeError("manifest is too large")

    header = HEADER.pack(
        MAGIC,
        VERSION,
        FLAGS,
        len(manifest_bytes),
        payload_size,
        hashlib.sha256(manifest_bytes).digest(),
        payload_digest,
    )

    temp_path, output_stream = _make_temp_file(output)
    copied_size = 0
    copied_digest = hashlib.sha256()
    try:
        with output_stream, source.open("rb") as input_stream:
            output_stream.write(header)
            output_stream.write(manifest_bytes)
            while True:
                block = input_stream.read(COPY_CHUNK_SIZE)
                if not block:
                    break
                output_stream.write(block)
                copied_size += len(block)
                copied_digest.update(block)
            output_stream.flush()
            os.fsync(output_stream.fileno())

        if copied_size != payload_size or copied_digest.digest() != payload_digest:
            raise CxeError("input changed while it was being packaged; retry the conversion")
        os.replace(temp_path, output)
    except Exception:
        try:
            temp_path.unlink()
        except FileNotFoundError:
            pass
        raise

    return output, manifest


def _read_manifest(package_path: Path) -> Tuple[Dict[str, object], int, int, bytes]:
    package = Path(package_path)
    try:
        package_size = package.stat().st_size
    except OSError as exc:
        raise CxeError(f"cannot access package: {exc}") from exc

    with package.open("rb") as stream:
        raw_header = stream.read(HEADER.size)
        if len(raw_header) != HEADER.size:
            raise CxeError("file is too short to contain a CXE header")
        magic, version, flags, manifest_size, payload_size, manifest_digest, payload_digest = HEADER.unpack(raw_header)

        if magic != MAGIC:
            raise CxeError("not a CXE file (bad magic)")
        if version not in SUPPORTED_VERSIONS:
            supported = ", ".join(str(item) for item in SUPPORTED_VERSIONS)
            raise CxeError(f"unsupported CXE version {version}; supported versions: {supported}")
        if flags != FLAGS:
            raise CxeError(f"unsupported CXE flags 0x{flags:04x}")
        if manifest_size == 0 or manifest_size > MAX_MANIFEST_SIZE:
            raise CxeError("invalid manifest size")
        expected_size = HEADER.size + manifest_size + payload_size
        if package_size != expected_size:
            raise CxeError(
                f"container length mismatch (header says {expected_size} bytes, file has {package_size})"
            )

        manifest_bytes = stream.read(manifest_size)
        if len(manifest_bytes) != manifest_size:
            raise CxeError("truncated manifest")
        if hashlib.sha256(manifest_bytes).digest() != manifest_digest:
            raise CxeError("manifest SHA-256 mismatch")

    try:
        manifest = json.loads(manifest_bytes.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError) as exc:
        raise CxeError(f"invalid UTF-8 JSON manifest: {exc}") from exc

    if (not isinstance(manifest, dict) or manifest.get("format") != "cxe"
            or type(manifest.get("version")) is not int or manifest.get("version") != version):
        raise CxeError("manifest format or version does not match the CXE header")
    application = manifest.get("application")
    if not isinstance(application, dict):
        raise CxeError("manifest is missing the application object")

    name = application.get("name")
    extension = application.get("source_extension")
    platform = application.get("source_platform")
    source_name = application.get("source_file")
    if not isinstance(name, str) or not name.strip() or len(name) > 128 or "\0" in name:
        raise CxeError("manifest contains an invalid application name")
    if not isinstance(extension, str) or extension not in SUPPORTED_TYPES:
        raise CxeError("manifest declares an unsupported source type")
    if not isinstance(platform, str) or platform != SUPPORTED_TYPES[extension]:
        raise CxeError("manifest declares an inconsistent source platform")
    if version >= 2:
        execution = manifest.get("execution")
        if not isinstance(execution, dict):
            raise CxeError("CXE v2 manifest is missing its execution target")
        if execution.get("target") != platform or execution.get("runtime") != RUNTIME_IDS[platform]:
            raise CxeError("manifest runtime does not match the source platform")
        architecture = execution.get("architecture")
        state = execution.get("state")
        if not isinstance(architecture, str) or not architecture.strip():
            raise CxeError("manifest contains invalid runtime architecture")
        if platform == "native-i386":
            if architecture != "i386" or state != "sandboxed":
                raise CxeError("native-i386 packages require i386 architecture and sandboxed state")
        elif state != "wrapped-only":
            raise CxeError("foreign APK/EXE packages must remain wrapped-only")
    if (not isinstance(source_name, str) or not source_name or "\0" in source_name
            or "/" in source_name or "\\" in source_name or source_name in (".", "..")):
        raise CxeError("manifest contains an invalid source filename")
    manifest_payload_size = application.get("payload_size")
    if type(manifest_payload_size) is not int or manifest_payload_size != payload_size:
        raise CxeError("manifest payload size does not match the CXE header")
    if application.get("payload_sha256") != payload_digest.hex():
        raise CxeError("manifest payload digest does not match the CXE header")

    return manifest, HEADER.size + manifest_size, payload_size, payload_digest


def verify_package(package_path: Path) -> Dict[str, object]:
    """Validate header, manifest, exact file size, and payload checksum."""
    package = Path(package_path)
    manifest, payload_offset, payload_size, expected_digest = _read_manifest(package)
    digest = hashlib.sha256()
    remaining = payload_size
    with package.open("rb") as stream:
        stream.seek(payload_offset)
        while remaining:
            block = stream.read(min(COPY_CHUNK_SIZE, remaining))
            if not block:
                raise CxeError("truncated payload")
            digest.update(block)
            remaining -= len(block)
    if digest.digest() != expected_digest:
        raise CxeError("payload SHA-256 mismatch; package may be damaged")
    return manifest


def extract_file(package_path: Path, output_path: Optional[Path] = None) -> Path:
    """Verify and extract the original payload from a CXE package."""
    package = Path(package_path)
    manifest, payload_offset, payload_size, expected_digest = _read_manifest(package)
    application = manifest["application"]
    assert isinstance(application, dict)
    if output_path is None:
        # Treat manifest names as untrusted: only the basename is used.
        output = Path(Path(str(application["source_file"])).name)
    else:
        output = Path(output_path)
    if package.resolve() == output.resolve():
        raise CxeError("package and extracted output paths must be different")

    temp_path, output_stream = _make_temp_file(output)
    digest = hashlib.sha256()
    remaining = payload_size
    try:
        with output_stream, package.open("rb") as input_stream:
            input_stream.seek(payload_offset)
            while remaining:
                block = input_stream.read(min(COPY_CHUNK_SIZE, remaining))
                if not block:
                    raise CxeError("truncated payload while extracting")
                output_stream.write(block)
                digest.update(block)
                remaining -= len(block)
            output_stream.flush()
            os.fsync(output_stream.fileno())
        if digest.digest() != expected_digest:
            raise CxeError("payload SHA-256 mismatch; refusing to extract corrupted data")
        os.replace(temp_path, output)
    except Exception:
        try:
            temp_path.unlink()
        except FileNotFoundError:
            pass
        raise
    return output


def _cmd_convert(args: argparse.Namespace) -> int:
    output, manifest = pack_file(args.input, args.output, args.name)
    application = manifest["application"]
    assert isinstance(application, dict)
    print(f"Created {output} ({application['payload_size']} payload bytes; {application['source_platform']} {application['source_extension']})")
    if application["source_platform"] == "native-i386":
        print("Flat C_OS i386 code is packaged unchanged (entry offset 0); instructions are not validated.")
    else:
        print("The original binary is preserved; this is packaging, not a compatibility translation.")
    return 0


def _cmd_inspect(args: argparse.Namespace) -> int:
    manifest = verify_package(args.package)
    print(json.dumps(manifest, ensure_ascii=False, indent=2, sort_keys=True))
    print("Integrity: OK (manifest and payload SHA-256 verified)")
    return 0


def _cmd_extract(args: argparse.Namespace) -> int:
    output = extract_file(args.package, args.output)
    print(f"Verified and extracted payload to {output}")
    return 0


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Pack and verify C_OS .cxe containers (APK/EXE payloads are not translated; .bin means flat i386 C_OS code)."
    )
    subparsers = parser.add_subparsers(dest="command", required=True)

    convert = subparsers.add_parser("convert", aliases=["pack"], help="wrap .apk/.exe or flat i386 .bin as .cxe")
    convert.add_argument("input", type=Path, help="source .apk, .exe, or flat native-i386 .bin")
    convert.add_argument("-o", "--output", type=Path, help="output .cxe path (default: input name with .cxe)")
    convert.add_argument("--name", help="display name stored in the manifest")
    convert.set_defaults(func=_cmd_convert)

    inspect = subparsers.add_parser("inspect", help="verify a .cxe and print its manifest")
    inspect.add_argument("package", type=Path)
    inspect.set_defaults(func=_cmd_inspect)

    extract = subparsers.add_parser("extract", help="verify and restore the original APK/EXE/flat-i386 payload")
    extract.add_argument("package", type=Path)
    extract.add_argument("-o", "--output", type=Path, help="destination (default: original filename in current directory)")
    extract.set_defaults(func=_cmd_extract)
    return parser


def main(argv: Optional[List[str]] = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    try:
        return args.func(args)
    except (CxeError, OSError) as exc:
        print(f"cxe: error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
