# CXE v2 container format and native-i386 launch

`.cxe` (C_OS eXecutable container) is a single-payload package. CXE v2 adds a target/runtime record; the payload remains byte-for-byte unchanged. APK and EXE payloads are still wrapped-only. A `.bin` source can explicitly declare a flat native i386 C_OS image for the experimental CPL3 runner; this is not an ELF or Linux executable loader.

The host utility writes v2 and reads both v1 and v2. V1 packages remain verifiable/extractable but do not have an execution record and cannot be launched as native-i386.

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
| 84 | variable | Manifest bytes, then payload bytes |

The host reader verifies supported versions/flags, JSON metadata, exact file length, and both checksums. The kernel `cxe_open` validates the fixed header, exact length, and checksums; `cxe_manifest_target` parses the UTF-8 JSON and checks the routing fields against the header and payload digest. The complete file must end exactly after the payload. SHA-256 detects accidental or malicious modification when compared with the header; it is **not** a publisher signature or proof of trust.

## Manifest v2

Every v2 manifest contains `format`, `version`, and `application`. The `execution` object is a routing declaration, not a cryptographic capability or compatibility proof.

APK/EXE packages retain `state: "wrapped-only"`. A native flat i386 package has this metadata shape (hashes and sizes shown illustratively):

```json
{
  "format": "cxe",
  "version": 2,
  "application": {
    "name": "Hello native",
    "source_file": "hello.bin",
    "source_extension": ".bin",
    "source_platform": "native-i386",
    "payload_size": 42,
    "payload_sha256": "…"
  },
  "execution": {
    "target": "native-i386",
    "runtime": "c_os-cpl3",
    "architecture": "i386",
    "state": "sandboxed"
  }
}
```

The kernel rejects native metadata that does not match this target/runtime/architecture/state, has a mismatching payload size or digest, or is not CXE v2. `.apk`/Android and `.exe`/Windows retain their existing `android-apk` and `windows-exe` routing records and remain non-runnable through `run-cxe`.

## Host utility

The standard-library-only packer is `tools/cxe.py`:

```sh
python3 tools/cxe.py convert MyApp.apk -o MyApp.cxe
python3 tools/cxe.py convert Setup.exe -o Setup.cxe --name "Setup"
python3 tools/cxe.py convert hello.bin -o hello.cxe --name "Hello native"
python3 tools/cxe.py inspect hello.cxe
python3 tools/cxe.py extract hello.cxe -o restored.bin
make test-cxe
```

`.bin` explicitly means flat i386 C_OS code to this packer; the packer preserves the bytes but does not decode or validate machine instructions. Native images must be between 1 byte and 1 MiB. `inspect` verifies metadata and both SHA-256 checksums; `extract` verifies the package before atomically writing the payload. The tool never executes a payload.

## `run-cxe` native-i386 ABI

Put the binary CXE file in the C_OS VFS, then explicitly run it from Terminal:

```text
run-cxe hello.cxe
```

The command verifies the container and manifest before passing only a declared `native-i386` payload to `process_run_native_with_output`. It starts a **flat raw i386 image at entry offset 0**, with no ELF headers, dynamic linker, command-line arguments, environment, or Linux syscall ABI. `run-cxe` never launches APK or EXE packages; those must remain `wrapped-only` here. Files can inspect CXE metadata but does not auto-launch packages.

The current minimal `int 0x80` ABI is:

| EAX | Inputs | Result |
|---:|---|---|
| `1` | `EBX = exit status` | Stops the process |
| `4` | `EBX = 1` stdout or `2` stderr; `ECX = user buffer`; `EDX = byte count` | Returns bytes accepted, or a negative C_OS error |

Writes are capped at 64 KiB, user memory ranges are checked, and accepted bytes are delivered to the calling Terminal through a bounded kernel callback. Without an output callback, syscall 4 returns `-ENOSYS`. Unknown calls return `-ENOSYS`. Returning from the entrypoint also exits, using EAX as the status. The process is synchronous, has a 5000-PIT-tick execution budget, and has no filesystem, network, device, or GUI syscalls.

**Security and test limits:** the CPL3 process path is experimental, not a hardened production sandbox. Flat image pages are currently writable and executable (NX/W^X is not enabled). A checksum does not establish who created a package. Do not run untrusted native code expecting a security boundary. Hosted process tests mock the architecture and do not execute CPL3 instructions or prove real page-table/interrupt behavior; QEMU boot tests are separate and may not be available in every build environment.

## Other runtime status

C_OS does not provide general user-mode ELF/Linux, Windows PE/Wine, or Android ART/Dalvik/Bionic runtimes. The separate experimental `run-pe32` command accepts only a narrow raw PE32/i386 Windows CUI subset; it does not make arbitrary `.exe` or CXE-wrapped EXE files runnable. APK and DEX readers validate limited metadata but do not execute Android code. See [`cxe-runtime-roadmap.md`](cxe-runtime-roadmap.md).
