# CXE runtime roadmap: native C_OS, Windows EXE + Android APK

## Current state

- **CXE v2** is a single-payload envelope. `tools/cxe.py` writes target/runtime metadata for wrapped-only APK/EXE files or an explicitly selected flat native-i386 `.bin`, reads legacy v1/v2, verifies header/manifest/payload SHA-256, and restores original bytes.
- V2 Android and Windows packages remain `state: wrapped-only`. Native-i386 packages use `target: native-i386`, `runtime: c_os-cpl3`, `architecture: i386`, and `state: sandboxed`; `run-cxe file.cxe` validates the container and JSON routing fields, then passes only this flat image type to the experimental CPL3 runner. These labels and hashes do not validate the machine code or establish publisher trust; APK payloads remain non-executable. A kernel-side PE parser validates i386 PE32 and AMD64 PE32+ headers, section ranges/overlap, data-directory bounds, and executable console entrypoints. A bounded materializer copies headers/sections into a caller buffer and applies PE32 HIGHLOW or PE32+ DIR64 relocations; the import-aware variant is restricted to the named APIs described in the Windows milestone below. Hosted tests cover malformed images and rebasing. CXE/Files do not launch packages automatically; the explicit `run-pe32 file.exe` command runs only raw VFS PE files through the limited process runner. The default kernel remains i386, and the optional experimental x86_64 target is not connected to the PE loader; PE32+ parsing/materialization does not enable x64 execution. The in-memory APK reader validates single-disk, non-ZIP64 archives (up to 64 MiB, 4096 entries, 8 MiB per uncompressed entry), extracts stored/raw-DEFLATE entries with CRC checks, and reads a UTF-8 binary Android manifest subset (package, launcher activity, up to 64 declared permissions; manifest limit 1 MiB). A bounded DEX 035-039 metadata reader now checks the DEX header/map, bounds and cross-references for the core string/type/proto/field/method/class tables, and the Adler-32/SHA-1 integrity fields; MUTF-8 strings and class/method ID metadata are decoded on request. Those internal digests are not publisher signatures. Neither reader is connected to Files/CXE; APK signatures, DEX class-data/code/annotation/call-site payloads and bytecode are not parsed, and APK code is not run.
- C_OS defaults to a freestanding i386 kernel and now has an optional experimental `ARCH=x86_64` build. The x86_64 boot stub uses Multiboot2 to transition from protected mode to long mode, identity-maps the first 4 GiB with 2 MiB pages, and installs architecture-specific GDT/TSS/IDT and four-level paging. Its current CPL3 path is limited to flat i386 payloads running in compatibility mode; native AMD64 process ABI and PE32+ execution are not implemented. Both targets share an in-memory VFS that stores exact-length binary blobs and can persist VFS snapshots to a raw IDE disk through ATA PIO/LBA28 and C_OSFS. C_OSFS uses alternating CRC-checked snapshots (up to 8 MiB); it is not FAT/ext and has no host import path. The experimental synchronous `process_run_native` primitive creates a per-run address space, copies a flat i386 image and user stack, enters CPL3 after clearing general-purpose registers, and returns through `int 0x80` exit, a user fault, or a PIT tick budget. With the explicit output variant, syscall 4 (`EBX` fd 1/2, `ECX` buffer, `EDX` length up to 64 KiB) validates user ranges and streams output through a bounded callback; no callback means `-ENOSYS`. `run-cxe` validates CXE and JSON metadata and calls this path only for v2 native-i386 packages; it does not auto-launch packages. Unknown syscalls return `-ENOSYS`; `SYSENTER` is contained and inherited `SYSCALL` is temporarily disabled. It requires initialized GDT/TSS, IDT, paging, PIT, and enabled IRQs. `make test` includes a hosted, mocked process control-flow test and hosted paging regressions for both i386 and x86_64, but these do not exercise real privilege transitions. `make process-boot-test` and `make ARCH=x86_64 process-boot-test` build serial-reported exit, sanitized user-entry registers/selectors/IF-IOPL flags, ENOSYS, supervisor-page fault, I/O-denial, SYSENTER/SYSCALL, invalid-opcode, timeout, synthetic PE32 cases, and a native CXE fixture that checks manifest routing, `sys_write` output, exit, and payload-tamper rejection. CI now includes x86_64 Multiboot2/QEMU boot and compatibility-mode CPL3 tests; they have not run in this checkout because `grub-mkrescue`, `xorriso`, and QEMU are absent. Neither paging implementation enables NX/W^X, and current flat image pages are writable and executable, so this is a development foundation—not a production sandbox or evidence that any app format runs. There is still no host/USB/network import path, general-purpose partitioned filesystem, general-purpose foreign-format application loader, broad Windows API layer, or Android runtime; the only CXE launch path is the custom flat native-i386 subset described above. C_OSFS persists the VFS on supported blank raw IDE disks; it does not install the OS or provide any application runtime.

The goal is **bounded compatibility**, not a claim that every Windows or Android application will run. APK and EXE are different platforms and require separate runtimes.

## Ordered milestones

### 0. Keep CXE as an integrity-checked package container — done

- Keep `convert`, `inspect`, and `extract` host commands.
- Write CXE v2 target/runtime routing metadata while retaining a reader for v1 packages.
- Continue validating lengths and checksums before extracting.
- Never auto-execute a package just because its extension is `.cxe`.

### 1. Build the shared C_OS application foundation

This is a prerequisite for either foreign runtime.

- [x] Add CXE v2 routing fields: `target`, `runtime`, and `architecture`; keep APK/EXE explicitly `wrapped-only` while retaining v1 reading.
- [x] Add a kernel buffer validator for v1/v2 headers, exact lengths, and SHA-256; Files runs it for binary blobs with CXE magic and reports the result without launching the payload.
- [x] Add dynamically sized, exact-length binary blobs to the RAM VFS and prevent Files, the text editor, and the built-in HTML renderer from treating them as NUL-terminated text.
- [x] Add persistent VFS snapshots for text and binary files using ATA PIO/LBA28 and the bounded C_OSFS two-slot format; hosted tests cover remount, locale/theme configuration restore, fallback after snapshot corruption, and rejection of nonblank media. A two-boot QEMU test is wired into CI, but could not be run in this checkout because `grub-mkrescue`, `xorriso`, and `qemu-system-i386` are missing.
- [ ] Add a user-facing import path; blobs can be created through the VFS API but cannot yet be imported from a host, USB device, or network source.
- [ ] Extend v2 for native C_OS packages with an ABI version, entrypoint, required runtime version, resources, and requested capabilities.
- [x] Keep foreign APK/EXE payloads non-runnable through `run-cxe`; native routing does not imply ART/Dalvik or Win32 support.
- [x] Enable supervisor-only 4 MiB identity pages for i386 and attach the x86_64 bootstrap's 2 MiB identity pages; per-address-space 4 KiB mappings grant user access only to explicitly mapped pages in `0x40000000..0x7fffffff`, with map/unmap/destroy operations.
- [x] Add hosted page-table query/regressions for i386 and x86_64, including the supervisor-present identity page adjacent to a one-page user image; they check software mappings, not hardware page faults.
- [x] Load a 32-bit TSS for i386 and a 64-bit TSS for x86_64, each with a kernel entry stack and disabled user I/O bitmap; retain DPL3 selectors and use 32-bit compatibility code for the x86_64 payload path.
- [x] Add the first explicit native CXE route: kernel validation of CXE v1/v2 headers, exact lengths and SHA-256; bounded UTF-8 JSON manifest parsing; strict native-i386 target/runtime/state checks; `run-cxe file.cxe`; and output-enabled CPL3 launch. APK/EXE remain non-runnable through this command.
- [x] Add minimal native `sys_write` (`int 0x80`, EAX=4, fd 1/2, checked user buffer, 64 KiB maximum) and hosted tests for output chunking, invalid descriptors/pointers/lengths, no-callback ENOSYS, and package routing.
- [ ] Prove the path with an actual booted i386 CPL3 CXE fixture, including printed output, process exit, malformed-container rejection, and kernel responsiveness. Hosted mocks plus i386 and x86_64 serial QEMU smoke-test targets exist, and CI is configured for the x86_64 compatibility path, but the emulated CPL3 tests have not run in this checkout. Compilation and hosted mocks are not end-to-end proof.
- Keep package import and validation as separate prerequisites before installing APK/EXE files; C_OSFS only persists the current VFS snapshot and is not a foreign-package runtime or a general-purpose filesystem.
- [x] Add a synthetic static native-i386 CXE fixture to the CPL3 boot suite; running it in QEMU remains the pending end-to-end check above.

**Exit criterion (not yet demonstrated in this checkout):** a minimal native C_OS program can start, print output, exit, and leave the kernel responsive in a real CPL3 boot test; malformed containers/manifests are rejected before launch. Hosted tests cover the syscall and parser logic, not actual user-mode execution.

### 2. Windows path: PE32 process support, with PE32+ materialization and a separate AMD64 phase

Start with a narrow console subset, not arbitrary Windows software.

1. [x] Validate bounded DOS/COFF/PE32 (I386) and PE32+ (AMD64) headers, section tables, data-directory ranges, and executable entrypoints.
2. [x] Materialize import-free images into a caller-owned buffer with PE32 HIGHLOW / PE32+ DIR64 relocations; reject malformed relocation tables and unsupported imports. This is not a process mapping or execution loader.
3. [x] Integrate PE32 images with the current 32-bit i386-compatible CPL3 runner and test them with synthetic fixtures. It accepts PE32/i386 Windows CUI images up to 1 MiB, with no imports or only the named `KERNEL32.DLL!ExitProcess` import. Bound/delay imports, ordinals, GUI/PE32+, and other names are rejected. This runner is separate from `process_run_native` and is not connected to CXE.
4. Add native AMD64 process execution on the experimental x86_64 kernel, with a 64-bit user ABI, syscall entry/return, user-space memory policy, and a PE32+ loader; the current compatibility-mode runner executes only i386 instructions.
5. [x] Add a narrow C_OS exit/output shim. When an output callback is supplied, `KERNEL32.DLL!GetStdHandle` and `WriteFile` are additionally allowed. Only stdout/stderr pseudo-handles, synchronous writes with null `OVERLAPPED`, a writable bytes-written pointer, and validated user ranges are supported; each write is capped at 64 KiB and forwarded in bounded chunks. No stdin, `GetLastError`, Windows startup/CRT, file I/O, or broader Win32 behavior is provided.
6. [x] Reject unsupported imports, GUI/.NET requirements, and malformed files clearly; do not treat header recognition or buffer materialization as compatibility.

**AMD64 status:** PE32+ parsing and static materialization are implemented, and an experimental x86_64 long-mode kernel target now builds with 64-bit interrupt handling and four-level paging. However, `process_run_native` still accepts only flat i386 payloads in compatibility mode. Running PE32+ code requires a native 64-bit user ABI, process context/stack support, syscall policy, AMD64 image loader/relocations, and CPU/emulator end-to-end tests.

**Initial non-goals:** full Win32, drivers, .NET, graphics-heavy applications, Wine-level compatibility, and every `.exe`. AMD64 execution is deferred until the long-mode milestone is complete.

#### What would it take to run classic Notepad or Winamp 2.x?

These are later GUI compatibility targets, not a small extension to the PE parser. A realistic first target would be a specifically chosen **32-bit classic Win32 Notepad** build; 16-bit Windows Notepad and the current packaged/UWP Notepad are different targets. Even the classic 32-bit build needs a PE32 process loader with import/IAT binding, relocations, resources, CRT startup, command-line/environment support, process/thread and file handles, memory allocation, and a stable 32-bit user ABI. The compatibility layer then needs a USER32 message loop/window classes and edit control, keyboard/mouse messages, menus, GDI fonts/bitmaps, common dialogs, and the KERNEL32/USER32/GDI32/COMDLG32 calls that particular binary imports. Unsupported imports must be rejected explicitly; stubbing calls with success would risk data loss and hangs.

**Winamp 2.x is a much larger milestone.** In addition to a Windows windowing/GDI stack and filesystem/INI/registry behavior, it expects timers, threads/synchronization, shell/common-control APIs, plugin discovery/loading, and multimedia APIs such as `waveOut` or DirectSound, plus compatible input/codec plugins. C_OS currently has PC-speaker tones but no AC’97/Sound Blaster PCM driver or Win32 multimedia shim. A useful route is therefore: first a tiny purpose-built PE32 console fixture, then a tiny PE32 windowed fixture, then a narrowly versioned Notepad target; only after audio, DLL/plugin loading, and broader Win32 behavior should Winamp be attempted. Notepad is not currently close to runnable, and Winamp is farther away.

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
2. Windows PE32 console process subset in the i386/compatibility runner; native AMD64 process support remains a separate ABI and loader milestone on the x86_64 kernel.
3. Android DEX/APK subset (a much larger runtime and framework effort).
4. Broaden APIs only when tests and security boundaries are in place.

A `.cxe` can explicitly launch only the flat native-i386 C_OS subset through `run-cxe`. APK/EXE packages remain wrapped-only until their matching runtimes exist. Wrapping or renaming does not make an incompatible binary executable.
