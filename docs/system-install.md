# C_OS installation to a blank disk

C_OS has a real disk-install path: the installer writes a bootable hybrid GRUB image to a selected legacy IDE/ATA disk. The installed image contains both the i386 and x86_64 kernels; the architecture choice in setup sets the default GRUB entry. The same raw image is intended to boot through BIOS or UEFI. After a successful write, reboot and remove/disconnect the live ISO so firmware starts from the installed disk.

## Safety policy

The installer is deliberately destructive only after an explicit, two-step confirmation, and only for a disk that passes all checks:

1. It obtains the device's full capacity from ATA IDENTIFY. A disk must be at least 128 MiB, and its full capacity must fit the driver's LBA28 addressable range. Disks with a larger or unknown LBA48 capacity are rejected rather than partially scanned.
2. It reads every sector from LBA 0 through the last addressable sector. Any nonzero byte or read error refuses installation.
3. Immediately before each image write, it checks that the destination sectors are still zero. This catches data that appeared after the full-disk scan.
4. It writes the image in chunks, reads every chunk back for byte-for-byte verification, and writes LBA 0 last so an incomplete install is not exposed as bootable.

No partition, filesystem, or existing data is preserved on an accepted disk: a successful install replaces the whole disk image. Do not select a disk that contains data you need. Disks with any data, unrecognized media, read errors, unsupported capacity, or insufficient size are left unchanged. If verification fails after writing starts, the disk may contain a partial image; boot the live ISO again and replace it only after confirming that the disk is disposable.

## Disk layout

| Range | Size | Contents |
|---|---:|---|
| LBA 0 through the first 64 MiB | 64 MiB | Hybrid BIOS/UEFI boot image, GRUB, i386 and x86_64 kernels |
| LBA 131072 onward | 64 MiB | Reserved C_OSFS snapshot area |

The minimum install target is 128 MiB (262144 512-byte sectors). The C_OSFS area is a dedicated raw region after the boot image; it is not a FAT/ext partition. The kernel detects the installed image by its `COS_INST_V1` ISO9660 volume marker and mounts C_OSFS only in the reserved data region. On multiple disks, storage prefers the installed system's data region.

The current block driver supports legacy IDE/ATA PIO with 512-byte sectors and LBA28. SATA/AHCI, NVMe, USB storage, GPT/MBR partition management, and general-purpose filesystems are not implemented. A device whose complete capacity cannot be scanned through LBA28 is rejected by the installer.

## Build and use

Install the toolchain and image utilities listed in the README. To create the bootable HDD image directly, run:

```sh
make hdd-image
```

This writes `build/c_os-hdd.raw`, a 128 MiB raw disk with the prepared hybrid C_OS boot image at LBA 0 and a zeroed 64 MiB C_OSFS area after it. It is distinct from `build/c_os-data.raw`, which is only a blank data disk for the live-ISO development target. The default HDD image offers both installed kernels in GRUB and can be attached to QEMU as an IDE raw drive:

```sh
qemu-system-x86_64 -drive file=build/c_os-hdd.raw,format=raw,if=ide,index=0 -m 512M -vga std
```

The image uses the same prepared boot media written by the graphical installer. The ISO build is still available with `make iso`; it embeds this prepared install image as a Multiboot module in the live ISO.

Some browser-based v86 frontends require a conventional MBR partition table and inspect the first partition's boot-sector signature instead of booting the hybrid image directly. For those frontends, build the compatibility image with:

```sh
make hdd-image-v86
```

This writes `build/c_os-hdd-v86.raw`, with an active boot-region entry, a C_OSFS data-region entry, and a signed partition boot sector. Use that file when the emulator reports that a partition lacks the `0x55AA` signature; keep using `c_os-hdd.raw` for normal QEMU/BIOS/UEFI use. In the graphical setup, choose i386 or x86_64 (the x86_64 choice is disabled if CPUID reports no long-mode support), select a disk, wait for the full blank-sector scan, check the confirmation box, and choose **Install now**. **Continue Live** exits without writing the disk. The installer shows scan/write progress and the reason for any refusal.

The hosted system-install safety tests run with:

```sh
make test-system-install
```

With `grub-mkrescue`, `xorriso`, `qemu-system-x86_64`, and OVMF installed, run the BIOS and UEFI end-to-end test:

```sh
make system-install-boot-test
```

It creates an isolated, all-zero 128 MiB IDE disk, drives the installer test flow, verifies the selected x86_64 default and the untouched C_OSFS region, then boots both installed kernels through SeaBIOS and OVMF. Each firmware/kernel combination must reach the C_OS setup flow and detect the separate C_OSFS region. OVMF_CODE and OVMF_VARS can be overridden with Make variables if the package uses different paths.
