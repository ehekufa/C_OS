# CXE runtime roadmap: Windows EXE + Android APK

## Current state

- **CXE v2** is a single-payload envelope. `tools/cxe.py` writes v2 target/runtime metadata, reads legacy v1 and v2, verifies header/manifest/payload SHA-256, and restores the original bytes.
- V2 records Android or Windows routing with `state: wrapped-only`. The labels do not validate the payload; its bytes remain unchanged, neither runtime is implemented, and the current C_OS build cannot execute it. A kernel-side PE parser validates i386 PE32 and AMD64 PE32+ headers, section ranges/overlap, data-directory bounds, and executable console entrypoints. A bounded static-image materializer copies headers/sections into a caller buffer, applies PE32 HIGHLOW or PE32+ DIR64 relocations, and rejects imports; hosted tests cover malformed images and rebasing. It is not connected to Files/CXE, does not create a process, and does not execute the image. The kernel remains 32-bit, so PE32+ parsing/materialization does not enable x64 execution. The in-memory APK reader validates single-disk, non-ZIP64 archives (up to 64 MiB, 4096 entries, 8 MiB per uncompressed entry), extracts stored/raw-DEFLATE entries with CRC checks, and reads a UTF-8 binary Android manifest subset (package, launcher activity, up to 64 declared permissions; manifest limit 1 MiB). A bounded DEX 035-039 metadata reader now checks the DEX header/map, bounds and cross-references for the core string/type/proto/field/method/class tables, and the Adler-32/SHA-1 integrity fields; MUTF-8 strings and class/method ID metadata are decoded on request. Those internal digests are not publisher signatures. Neither reader is connected to Files/CXE; APK signatures, DEX class-data/code/annotation/call-site payloads and bytecode are not parsed, and APK code is not run.
- C_OS is a freestanding 32-bit x86 kernel with an in-memory VFS that supports exact-length binary blobs and can persist VFS snapshots to a raw IDE disk through ATA PIO/LBA28 and the custom C_OSFS format. C_OSFS uses alternating CRC-checked snapshots (up to 8 MiB), and Files keeps binary blobs out of the text editor. It is not FAT/ext and does not provide a host import path. An experimental synchronous `process_run_native` primitive now creates a per-run page directory, copies a flat i386 image and user stack, enters CPL3 with `iret` after clearing the general-purpose registers, and returns via `int 0x80` exit, a user fault, or a PIT tick budget. Unknown syscalls return `-ENOSYS` and take no user pointers; `SYSENTER` is contained and inherited `SYSCALL` is temporarily disabled. The primitive requires initialized GDT/TSS, IDT, paging, PIT, and enabled IRQs; it is not called by Files/CXE and has not been boot-tested. `make test` includes a hosted, mocked process control-flow test, but that does not exercise CPL3, real page tables, or privilege transitions. A hosted paging-table regression now verifies the exact fault-test setup: mapping a one-page image at `0x40000000` leaves `0x40001000` present but supervisor-only, so a CPL3 read should produce #PF error `5`; this tests the page-table construction logic, not the processor's CPL3 behavior. Optional `make process-boot-iso` / `make process-boot-test` targets build and run serial-reported exit, sanitized user-entry registers/selectors/IF-IOPL flags, ENOSYS, supervisor-page fault, I/O-denial, SYSENTER/SYSCALL, invalid-opcode, and timeout smoke cases. `make process-boot-iso` was attempted but stopped because `grub-mkrescue` is missing; QEMU/xorriso are also absent, so no hardware/emulator boot result exists. This non-PAE setup has no NX/W^X, and the current flat image pages are writable and executable, so this is a development foundation—not a production sandbox or evidence that any app format runs. Paging is compiled and unit-tested but has not been boot-tested in an emulator here. There is still no host/USB/network import path, general-purpose partitioned filesystem, application loader, Windows API layer, or Android runtime. The present C_OSFS snapshot store persists the VFS on supported blank raw IDE disks; it does not install the OS or make package payloads runnable.

The goal is **bounded compatibility**, not a claim that every Windows or Android application will run. APK and EXE are different platforms and require separate runtimes.

## Ordered milestones

### 0. Keep CXE as a safe transport container — done

- Keep `convert`, `inspect`, and `extract` host commands.
- Write CXE v2 target/runtime routing metadata while retaining a reader for v1 packages.
- Continue validating lengths and checksums before extracting.
- Never auto-execute a package just because its extension is `.cxe`.

### 1. Build the shared C_OS application foundation

This is a prerequisite for either foreign runtime.

- [x] Add the first CXE v2 routing fields: `target`, `runtime`, `architecture`, and explicit `wrapped-only` state; retain v1 reading.
- [x] Add a kernel buffer validator for v1/v2 headers, exact lengths, and SHA-256; Files runs it for binary blobs with CXE magic and reports the result without launching the payload.
- [x] Add dynamically sized, exact-length binary blobs to the RAM VFS and prevent Files, the text editor, and the built-in HTML renderer from treating them as NUL-terminated text.
- [x] Add persistent VFS snapshots for text and binary files using ATA PIO/LBA28 and the bounded C_OSFS two-slot format; hosted tests cover remount, locale/theme configuration restore, fallback after snapshot corruption, and rejection of nonblank media. A two-boot QEMU test is wired into CI, but could not be run in this checkout because `grub-mkrescue`, `xorriso`, and `qemu-system-i386` are missing.
- [ ] Add a user-facing import path; blobs can be created through the VFS API but cannot yet be imported from a host, USB device, or network source.
- [ ] Extend v2 for native C_OS packages with an ABI version, entrypoint, required runtime version, resources, and requested capabilities.
- [ ] Mark foreign APK/EXE payloads as non-runnable until their runtime is actually present.
- [x] Enable supervisor-only 4 MiB identity pages when CPU PSE support is present; per-address-space 4 KiB mappings grant user access only to explicitly mapped pages in `0x40000000..0x7fffffff`, with map/unmap/destroy operations.
- [x] Add a hosted page-table query/regression for the supervisor-present identity page adjacent to a one-page user image; it checks the software mapping and is not a hardware page-fault test.
- [x] Load a 32-bit TSS with a kernel entry stack and a disabled user I/O bitmap; retain DPL3 code/data selectors.
- [ ] Finish and boot-test the experimental synchronous `process_run_native` path: controlled CPL3 entry/return, `int 0x80` exit/`-ENOSYS`, fault capture/recovery, and PIT timeout are implemented. Hosted mocks and an optional serial QEMU smoke-test build exist, but the emulator test has not run; there is no argument/output ABI and no caller in the UI/CXE path. Do not treat this as usable process support or launch package payloads until end-to-end tests pass.
- Keep package import and validation as separate prerequisites before installing APK/EXE files; C_OSFS only persists the current VFS snapshot and is not a foreign-package runtime or a general-purpose filesystem.
- Prove the loader with a tiny static i386 C_OS-native application before loading foreign formats.

**Exit criterion:** a minimal, isolated native C_OS program can start, print output, exit, and leave the kernel responsive; malformed binaries are rejected safely.

### 2. Windows path: PE32 process support, with PE32+ materialization and a separate AMD64 phase

Start with a narrow console subset, not arbitrary Windows software.

1. [x] Validate bounded DOS/COFF/PE32 (I386) and PE32+ (AMD64) headers, section tables, data-directory ranges, and executable entrypoints.
2. [x] Materialize import-free images into a caller-owned buffer with PE32 HIGHLOW / PE32+ DIR64 relocations; reject malformed relocation tables and unsupported imports. This is not a process mapping or execution loader.
3. Integrate PE32 images with the current 32-bit process runner and prove it using a purpose-built console fixture; add a small, explicit import table only after that works.
4. Add AMD64 execution only after a deliberate long-mode architecture milestone; the current 32-bit protected-mode kernel and `process_run_native` cannot execute x64 instructions.
5. Add first compatibility calls (for example, process exit and console output) behind a C_OS-owned API shim.
6. Reject unsupported imports, GUI/.NET requirements, and malformed files clearly; do not treat header recognition or buffer materialization as compatibility.

**AMD64 status:** PE32+ parsing is implemented, but the 32-bit protected-mode kernel and `process_run_native` cannot execute x64 instructions. Running AMD64 code requires a separate long-mode milestone (PAE/long-mode paging, 64-bit entry/interrupt handling, process ABI, and an AMD64 loader), followed by CPU/emulator end-to-end tests.

**Initial non-goals:** full Win32, drivers, .NET, graphics-heavy applications, Wine-level compatibility, and every `.exe`. AMD64 execution is deferred until the long-mode milestone is complete.

**Exit criterion:** first, a purpose-built PE32 console app runs in a confined process and passes loader and syscall-boundary tests; AMD64 requires its own 64-bit end-to-end criterion.

### 3. Android runtime: a documented APK/DEX subset

APK is a ZIP package containing a manifest, DEX bytecode, resources, and possibly native libraries. An APK wrapper alone is not an Android runtime.

1. [x] Add bounded ZIP/raw-DEFLATE reading, path/record validation, and CRC-checked extraction for a limited in-memory APK subset (single-disk, non-ZIP64; stored/DEFLATE; explicit archive/entry/count limits).
2. [x] Parse the UTF-8 binary Android manifest subset and report package ID, launcher activity, and declared permissions. UTF-16 string pools and unsupported XML chunks are rejected; APK signatures are not verified.
3. [x] Add a bounded DEX 035-039 metadata reader for headers, maps, ID references, integrity fields, MUTF-8 string lookup, class definitions, and method IDs. It does not parse class-data/code items or execute instructions.
4. Implement a small DEX interpreter/runtime and only the core Java/Android APIs needed by a published test subset.
5. Map a minimal Activity/view lifecycle to the native C_OS framebuffer GUI. Start with offline, simple apps; explicitly reject APIs and features that are not implemented.
6. Initially exclude JNI/native Android libraries and ARM-only APKs. Supporting those would require a separate native ABI/translation strategy.

**Initial non-goals:** full Android framework/ART compatibility, Google Play services, JNI, arbitrary device services, DRM-protected apps, and every APK from the Play Store.

**Exit criterion:** a tiny, purpose-built DEX/APK test app can be validated, started, rendered through the native C_OS GUI adapter, and stopped without destabilizing the kernel.

### 4. Package installation, trust, and user experience

- Add a file-manager package details/install flow only after at least one runtime is usable.
- Show the target/runtime, architecture, permissions, and unsupported requirements before installation.
- Keep checksum validation, add a signed-publisher/trust model before enabling untrusted application execution, and require explicit user action to launch.
- Publish a compatibility matrix and test each supported API/import; do not label an app type “supported” based only on its file extension.

## Recommended order

1. Shared process, isolation, loader, and binary-file infrastructure.
2. Windows PE32 console process subset on the current kernel, alongside PE32+ parsing/materialization; AMD64 execution remains a separate long-mode milestone.
3. Android DEX/APK subset (a much larger runtime and framework effort).
4. Broaden APIs only when tests and security boundaries are in place.

A `.cxe` file can package an APK or EXE today, but actual launching must wait for the matching runtime milestone. Wrapping or renaming does not make an incompatible binary executable.
