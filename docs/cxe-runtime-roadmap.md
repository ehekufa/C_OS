# C_OS executable runtime roadmap

## Scope and image budget

The project goal is a documented, incrementally expanded subset of Windows EXE and Android applications that fits inside a **300 MB total C_OS image budget**, including the operating system, runtimes, and bundled applications. This is not a promise to run arbitrary desktop EXEs or APKs. Keep optional runtimes and apps measurable and opt-in where practical; report the built ISO size using the existing `ISO_MAX_BYTES` guard.

Packaging an EXE/APK in CXE is transport only. It does not imply that the guest can load or execute it (`docs/cxe-format.md`). PE parsing/materialization, ZIP/manifest/DEX inspection, and mocked process tests are not execution support by themselves.

## Implemented milestone: limited PE32 console ABI

The first runnable Windows-format path is wired into the existing i386-compatible CPL3 sandbox:

- `process_run_pe32_console()` validates PE32/i386 Windows CUI executables, maps the materialized image into the user address space, and enters at its PE entry RVA.
- The mapped image is limited to 1 MiB and placed at `PAGING_USER_BASE`. The loader applies the existing HIGHLOW relocations when required.
- The import allowlist consists of **no imports**, `KERNEL32.DLL!ExitProcess`, or—when the caller provides an output callback—`KERNEL32.DLL!GetStdHandle` and `KERNEL32.DLL!WriteFile`, optionally together with `ExitProcess`. Bound/delay imports, ordinals and all other names are rejected.
- `ExitProcess` follows 32-bit `stdcall` argument placement and exits through the C_OS `int 0x80` ABI. `GetStdHandle` supports only `STD_OUTPUT_HANDLE` and `STD_ERROR_HANDLE`, mapped to private C_OS handles 1 and 2; stdin is unavailable. `WriteFile` supports synchronous writes to those handles, no `OVERLAPPED`, a required writable bytes-written pointer, and at most 64 KiB per call. The kernel validates the whole user buffer before output and forwards bytes in bounded chunks. No `GetLastError` behavior or Windows console/terminal semantics are provided.
- `run-pe32 file.exe` supplies a terminal output callback and renders printable ASCII plus tab/newline/carriage return; all other byte values are replaced with `?`. The lower-level `process_run_pe32_console()` has no output callback and therefore does not resolve `GetStdHandle`/`WriteFile`. A returning entrypoint is still handled by the C_OS return trampoline. `run-native` remains a separate raw flat-i386 interface.
- The executable is **not** running under Windows: there is no Windows process startup state, CRT, filesystem, general DLL loader, or general Win32 API. Normal compiler output that imports CRT functions such as `mainCRTStartup`, `memset`, `printf`, or other Win32 functions is rejected. A purpose-built PE entrypoint can call the small allowlist directly.
- This is a narrow execution milestone, not broad application compatibility. It does not support PE32+, native AMD64, GUI subsystem images, DLLs, arbitrary imports, or dynamically linked programs.

Validation is layered. `make test-process` checks import/IAT resolution, pointer validation, bounded output forwarding and cleanup with mocked paging/architecture hooks; it does **not** execute user instructions. The i386 and x86_64 `PROCESS_BOOT_TEST` kernels include QEMU cases for a returning PE32, an `ExitProcess` import, and a `GetStdHandle`/`WriteFile` PE that emits `Hello PE32!` and exits with status 7. Those boot-test kernels compile, but QEMU execution has not yet been performed in this environment because QEMU and ISO packaging tools are unavailable. Do not count the mocked test or compilation as end-to-end proof or third-party EXE compatibility.

## Next milestones

1. **Validate the console subset on QEMU, then choose a small real PE32 target.** Add further imports only when the selected program requires them, including any required memory/string/startup functions; do not infer CRT or general Win32 support. Add a legally distributable fixture and explicit ABI assumptions for each new function.
2. **AMD64 PE32+:** first implement and test a native 64-bit CPL3 process ABI and address-space transitions. Then add a PE32+ loader and a separate explicit runner. Do not treat parsing PE32+ headers as execution support, or attempt to run a 64-bit image in the i386-compatible sandbox.
3. **Android:** a distinct, much larger project: ART/Dalvik-compatible DEX execution, Android framework/API behavior, graphics/input, storage, and application lifecycle. APK ZIP parsing or DEX metadata validation is not sufficient. Select a specific app and quantify its runtime/image cost before choosing an implementation strategy.

At each milestone, publish the exact supported machine type, subsystem, imports/APIs, startup/ABI assumptions, and known unsupported features. Measure the complete ISO (OS + runtime + apps) against 300 MB; do not infer image size from source or APK/EXE size.
