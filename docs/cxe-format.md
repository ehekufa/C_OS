# CXE v2 container format

`.cxe` (C_OS eXecutable container) is a single-payload application package. CXE v2 adds an explicit target/runtime record; the payload remains byte-for-byte unchanged. `.apk` and `.exe` inputs are **wrapped**, not translated into C_OS machine code, and are not executable in the current C_OS kernel.

The host utility writes v2 and reads both v1 and v2. V1 packages remain extractable; they do not have the v2 execution record.

## Binary layout

All integers in the fixed header are unsigned little-endian values. V1 and v2 use the same 84-byte header (`struct.Struct("<4sHHIQ32s32s")`):

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | Magic bytes `CXE\0` |
| 4 | 2 | Format version (`1` or `2`) |
| 6 | 2 | Flags (must be `0` in v1/v2) |
| 8 | 4 | UTF-8 JSON manifest length |
| 12 | 8 | Payload length in bytes |
| 20 | 32 | SHA-256 of the manifest bytes |
| 52 | 32 | SHA-256 of the payload bytes |
| 84 | variable | Manifest bytes, then the payload bytes |

The host reader rejects unsupported versions/flags, malformed JSON, inconsistent lengths, unsupported source metadata, and either checksum mismatch. The kernel `cxe_open` buffer API also validates v1/v2 header fields, exact length, and both SHA-256 digests, then exposes manifest/payload slices; JSON semantics and package-to-runtime policy remain the caller's responsibility. The file must end exactly after the payload. Payloads are streamed in bounded chunks; no decompression or execution occurs.

## Manifest v2

The manifest is UTF-8 JSON. `application` describes the exact wrapped input; `execution` is a routing hint for a future runtime, not proof that a runtime exists:

```json
{
  "format": "cxe",
  "version": 2,
  "application": {
    "name": "Example",
    "source_file": "Example.apk",
    "source_extension": ".apk",
    "source_platform": "android",
    "payload_size": 1234,
    "payload_sha256": "…"
  },
  "execution": {
    "target": "android",
    "runtime": "android-apk",
    "architecture": "declared-by-payload",
    "state": "wrapped-only"
  }
}
```

For an `.exe`, the v2 execution record uses `target: "windows"`, `runtime: "windows-exe"`, and `state: "wrapped-only"`. `architecture` is left to the payload because an APK can contain multiple ABIs and the packer does not yet inspect PE/APK internals. These runtime IDs are routing labels only; they do not assert that the payload is valid or compatible.

The legacy v1 manifest has `version: 1` and the `application` object above, without an `execution` object.

## Host utility

The standard-library-only packer is `tools/cxe.py`:

```sh
python3 tools/cxe.py convert MyApp.apk -o MyApp.cxe
python3 tools/cxe.py convert Setup.exe -o Setup.cxe --name "Setup"
python3 tools/cxe.py inspect MyApp.cxe
python3 tools/cxe.py extract MyApp.cxe -o MyApp-restored.apk
make test-cxe
```

`convert` (alias `pack`) writes v2 and wraps the original bytes; `inspect` verifies both SHA-256 checksums; `extract` verifies the package before atomically writing the original bytes back out. The payload is untrusted input and the tool never executes it.

## Runtime status

C_OS currently has no general user-mode ELF application loader, host/USB/network package import path, general Windows PE/Wine runtime, or Android ART/Dalvik/Bionic runtime. It does have an experimental `run-pe32` path for raw PE32/i386 Windows CUI files in the VFS, limited to no imports or `KERNEL32.DLL!ExitProcess`; the terminal runner additionally enables restricted `GetStdHandle`/`WriteFile` output. This is not broad Windows compatibility, and the CPL3 QEMU execution tests have not been run in this environment. The command does not launch a CXE container. No APK or arbitrary `.exe` can run, and wrapping or renaming a payload as `.cxe` does not make it executable. C_OS also has a bounded ATA PIO/LBA28 driver and a custom C_OSFS snapshot store for the in-memory VFS on blank raw IDE disks; C_OSFS is not FAT/ext and does not install the OS. CXE v2 records the intended runtime so a future launcher can route packages explicitly; `state: "wrapped-only"` must not be treated as runnable. See [`cxe-runtime-roadmap.md`](cxe-runtime-roadmap.md).
