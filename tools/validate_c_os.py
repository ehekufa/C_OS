#!/usr/bin/env python3
"""Static validation for the source-built C_OS Buildroot configuration."""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EXTERNAL = ROOT / "buildroot"
BOARD = EXTERNAL / "board/cos/x86_64"
OVERLAY = BOARD / "rootfs-overlay"

REQUIRED_FILES = (
    EXTERNAL / "external.desc",
    EXTERNAL / "Config.in",
    EXTERNAL / "external.mk",
    EXTERNAL / "buildroot.lock",
    EXTERNAL / "ran.lock",
    EXTERNAL / "configs/cos_x86_64_defconfig",
    EXTERNAL / "configs/cos_x86_64_fast_defconfig",
    EXTERNAL / "package/cos-gui/Config.in",
    EXTERNAL / "package/cos-gui/cos-gui.mk",
    EXTERNAL / "package/cos-gui/cos-gui.c",
    ROOT / ".github/workflows/build-iso.yml",
    BOARD / "linux.fragment",
    BOARD / "busybox.fragment",
    BOARD / "grub.cfg",
    BOARD / "grub-efi.cfg",
    BOARD / "users.txt",
    BOARD / "post-build.sh",
    OVERLAY / "etc/hostname",
    OVERLAY / "etc/profile.d/cos.sh",
    OVERLAY / "etc/init.d/S11cos-fb",
    OVERLAY / "etc/init.d/S40cos-network",
    OVERLAY / "etc/sudoers.d/10-cos-live",
    OVERLAY / "usr/bin/cos",
    OVERLAY / "usr/bin/cos-autologin",
    OVERLAY / "usr/share/c-os/examples/hello.rn",
    OVERLAY / "usr/share/c-os/examples/hello.c",
)

REQUIRED_CONFIG = {
    "BR2_x86_64": "y",
    "BR2_TOOLCHAIN_BUILDROOT": "y",
    "BR2_TOOLCHAIN_BUILDROOT_VENDOR": '"buildroot"',
    "BR2_TOOLCHAIN_BUILDROOT_GLIBC": "y",
    "BR2_GCC_VERSION_15_X": "y",
    "BR2_CCACHE": "y",
    "BR2_CCACHE_DIR": '"$(BR2_EXTERNAL_COS_PATH)/../build/ccache-source"',
    "BR2_CCACHE_INITIAL_SETUP": '"--max-size=1G"',
    "BR2_CCACHE_USE_BASEDIR": "y",
    "BR2_PACKAGE_HOST_LINUX_HEADERS_CUSTOM_6_18": "y",
    "BR2_ROOTFS_DEVICE_CREATION_DYNAMIC_MDEV": "y",
    "BR2_SYSTEM_BIN_SH_BUSYBOX": "y",
    "BR2_INIT_BUSYBOX": "y",
    "BR2_PACKAGE_BUSYBOX": "y",
    "BR2_PACKAGE_BUSYBOX_SHOW_OTHERS": "y",
    "BR2_PACKAGE_BASH": "y",
    "BR2_PACKAGE_MAKE": "y",
    "BR2_PACKAGE_SUDO": "y",
    "BR2_PACKAGE_COS_GUI": "y",
    "BR2_PACKAGE_OPENSSL": "y",
    "BR2_PACKAGE_LIBOPENSSL_BIN": "y",
    "BR2_PACKAGE_LIBCURL": "y",
    "BR2_PACKAGE_LIBCURL_CURL": "y",
    "BR2_PACKAGE_LIBCURL_OPENSSL": "y",
    "BR2_PACKAGE_CA_CERTIFICATES": "y",
    "BR2_PACKAGE_IW": "y",
    "BR2_PACKAGE_WPA_SUPPLICANT": "y",
    "BR2_PACKAGE_WPA_SUPPLICANT_PASSPHRASE": "y",
    "BR2_PACKAGE_WPA_SUPPLICANT_WPA3": "y",
    "BR2_PACKAGE_LINUX_FIRMWARE": "y",
    "BR2_PACKAGE_LINUX_FIRMWARE_IWLWIFI_22000": "y",
    "BR2_PACKAGE_LINUX_FIRMWARE_RTL_RTW88": "y",
    "BR2_PACKAGE_LINUX_FIRMWARE_RTL_RTW89": "y",
    "BR2_LINUX_KERNEL": "y",
    "BR2_LINUX_KERNEL_LATEST_6_18": "y",
    "BR2_LINUX_KERNEL_BZIMAGE": "y",
    "BR2_LINUX_KERNEL_INSTALL_TARGET": "y",
    "BR2_TARGET_GRUB2": "y",
    "BR2_TARGET_GRUB2_I386_PC": "y",
    "BR2_TARGET_GRUB2_X86_64_EFI": "y",
    "BR2_TARGET_ROOTFS_ISO9660": "y",
    "BR2_TARGET_ROOTFS_ISO9660_GRUB2": "y",
    "BR2_TARGET_ROOTFS_ISO9660_INITRD": "y",
    "BR2_TARGET_ROOTFS_CPIO_GZIP": "y",
    "BR2_REPRODUCIBLE": "y",
}

SOURCE_ONLY_CONFIG_KEYS = {
    "BR2_TOOLCHAIN_BUILDROOT",
    "BR2_TOOLCHAIN_BUILDROOT_VENDOR",
    "BR2_TOOLCHAIN_BUILDROOT_GLIBC",
    "BR2_GCC_VERSION_15_X",
    "BR2_PACKAGE_HOST_LINUX_HEADERS_CUSTOM_6_18",
    "BR2_CCACHE_DIR",
}
COMMON_REQUIRED_CONFIG = {
    key: value for key, value in REQUIRED_CONFIG.items() if key not in SOURCE_ONLY_CONFIG_KEYS
}
PROFILE_CONFIG_PATHS = {
    "source": EXTERNAL / "configs/cos_x86_64_defconfig",
    "fast": EXTERNAL / "configs/cos_x86_64_fast_defconfig",
}
PROFILE_REQUIRED_CONFIG = {
    "source": REQUIRED_CONFIG,
    "fast": {
        **COMMON_REQUIRED_CONFIG,
        "BR2_TOOLCHAIN_EXTERNAL": "y",
        "BR2_TOOLCHAIN_EXTERNAL_BOOTLIN": "y",
        "BR2_TOOLCHAIN_EXTERNAL_BOOTLIN_X86_64_GLIBC_STABLE": "y",
        "BR2_DOWNLOAD_FORCE_CHECK_HASHES": "y",
        "BR2_CCACHE_DIR": '"$(BR2_EXTERNAL_COS_PATH)/../build/ccache-fast"',
    },
}

SHELL_FILES = (
    ROOT / "tools/build_buildroot.sh",
    ROOT / "tools/build_ran_sdk.sh",
    ROOT / "tools/package_gcc_sdk.sh",
    ROOT / "tools/test_release_signatures.sh",
    ROOT / "tools/test_cos_gui.sh",
    OVERLAY / "usr/bin/cos",
    ROOT / "buildroot/board/cos/x86_64/post-build.sh",
)
REQUIRED_EFFECTIVE_CONFIG = {
    "BR2_x86_64": "y",
    "BR2_TOOLCHAIN_BUILDROOT": "y",
    "BR2_TOOLCHAIN_BUILDROOT_VENDOR": '"buildroot"',
    "BR2_TOOLCHAIN_BUILDROOT_GLIBC": "y",
    "BR2_GCC_VERSION_15_X": "y",
    "BR2_CCACHE": "y",
    "BR2_CCACHE_DIR": '"$(BR2_EXTERNAL_COS_PATH)/../build/ccache-source"',
    "BR2_CCACHE_INITIAL_SETUP": '"--max-size=1G"',
    "BR2_CCACHE_USE_BASEDIR": "y",
    "BR2_ROOTFS_DEVICE_CREATION_DYNAMIC_MDEV": "y",
    "BR2_SYSTEM_BIN_SH_BUSYBOX": "y",
    "BR2_INIT_BUSYBOX": "y",
    "BR2_PACKAGE_BUSYBOX": "y",
    "BR2_PACKAGE_BUSYBOX_SHOW_OTHERS": "y",
    "BR2_PACKAGE_BASH": "y",
    "BR2_PACKAGE_COS_GUI": "y",
    "BR2_PACKAGE_OPENSSL": "y",
    "BR2_PACKAGE_LIBOPENSSL_BIN": "y",
    "BR2_PACKAGE_LIBCURL_CURL": "y",
    "BR2_PACKAGE_LIBCURL_OPENSSL": "y",
    "BR2_PACKAGE_CA_CERTIFICATES": "y",
    "BR2_PACKAGE_IW": "y",
    "BR2_PACKAGE_WPA_SUPPLICANT": "y",
    "BR2_PACKAGE_WPA_SUPPLICANT_PASSPHRASE": "y",
    "BR2_PACKAGE_WPA_SUPPLICANT_WPA3": "y",
    "BR2_PACKAGE_LINUX_FIRMWARE_IWLWIFI_22000": "y",
    "BR2_PACKAGE_LINUX_FIRMWARE_RTL_RTW88": "y",
    "BR2_PACKAGE_LINUX_FIRMWARE_RTL_RTW89": "y",
    "BR2_LINUX_KERNEL": "y",
    "BR2_TARGET_ROOTFS_ISO9660": "y",
    "BR2_TARGET_ROOTFS_ISO9660_BIOS_BOOTLOADER": "y",
    "BR2_TARGET_ROOTFS_ISO9660_EFI_BOOTLOADER": "y",
}
SOURCE_ONLY_EFFECTIVE_CONFIG_KEYS = SOURCE_ONLY_CONFIG_KEYS
COMMON_REQUIRED_EFFECTIVE_CONFIG = {
    key: value
    for key, value in REQUIRED_EFFECTIVE_CONFIG.items()
    if key not in SOURCE_ONLY_EFFECTIVE_CONFIG_KEYS
}
PROFILE_REQUIRED_EFFECTIVE_CONFIG = {
    "source": REQUIRED_EFFECTIVE_CONFIG,
    "fast": {
        **COMMON_REQUIRED_EFFECTIVE_CONFIG,
        "BR2_TOOLCHAIN_EXTERNAL": "y",
        "BR2_TOOLCHAIN_EXTERNAL_BOOTLIN": "y",
        "BR2_TOOLCHAIN_EXTERNAL_BOOTLIN_X86_64_GLIBC_STABLE": "y",
        "BR2_TOOLCHAIN_GCC_AT_LEAST_15": "y",
        "BR2_DOWNLOAD_FORCE_CHECK_HASHES": "y",
        "BR2_CCACHE_DIR": '"$(BR2_EXTERNAL_COS_PATH)/../build/ccache-fast"',
    },
}

POSIX_FILES = (
    OVERLAY / "usr/bin/cos-autologin",
    OVERLAY / "etc/init.d/S11cos-fb",
    OVERLAY / "etc/init.d/S40cos-network",
    OVERLAY / "etc/profile.d/cos.sh",
)


def fail(message: str) -> None:
    print(f"ERROR: {message}", file=sys.stderr)
    raise SystemExit(1)


def read_text(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8")
    except OSError as exc:
        fail(f"cannot read {path.relative_to(ROOT)}: {exc}")


def config_values(path: Path) -> dict[str, str]:
    values: dict[str, str] = {}
    for line in read_text(path).splitlines():
        match = re.match(r"^([A-Za-z0-9_]+)=(.*)$", line)
        if match:
            values[match.group(1)] = match.group(2)
    return values


def check_syntax(command: str, path: Path) -> None:
    result = subprocess.run([command, "-n", str(path)], text=True, capture_output=True)
    if result.returncode:
        fail(f"{command} -n failed for {path.relative_to(ROOT)}:\n{result.stderr.strip()}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--profile",
        choices=tuple(PROFILE_CONFIG_PATHS),
        default="source",
        help="profile for the optional effective-config check (default: source)",
    )
    parser.add_argument(
        "--effective-config",
        type=Path,
        help="also validate the resolved Buildroot .config after Kconfig processing",
    )
    args = parser.parse_args()

    missing = [path.relative_to(ROOT).as_posix() for path in REQUIRED_FILES if not path.is_file()]
    if missing:
        fail("missing required C_OS files: " + ", ".join(missing))
    fb_init = OVERLAY / "etc/init.d/S11cos-fb"
    if not (fb_init.stat().st_mode & 0o111):
        fail("the framebuffer permissions init hook must be executable")

    forbidden_by_profile = {
        "source": (
            "BR2_TOOLCHAIN_EXTERNAL",
            "BR2_TOOLCHAIN_EXTERNAL_BOOTLIN",
            "BR2_TOOLCHAIN_EXTERNAL_BOOTLIN_X86_64_GLIBC_STABLE",
        ),
        "fast": (
            "BR2_TOOLCHAIN_BUILDROOT",
            "BR2_TOOLCHAIN_BUILDROOT_VENDOR",
            "BR2_TOOLCHAIN_BUILDROOT_GLIBC",
            "BR2_GCC_VERSION_15_X",
            "BR2_PACKAGE_HOST_LINUX_HEADERS_CUSTOM_6_18",
        ),
    }
    for profile, config_path in PROFILE_CONFIG_PATHS.items():
        values = config_values(config_path)
        for key, expected in PROFILE_REQUIRED_CONFIG[profile].items():
            if values.get(key) != expected:
                fail(f"{config_path.relative_to(ROOT)}: expected {key}={expected}")
        if any(key.startswith("BR2_PACKAGE_GCC") for key in values):
            fail(f"{config_path.relative_to(ROOT)} must not select a target GCC package")
        for key in forbidden_by_profile[profile]:
            if values.get(key) == "y":
                fail(f"{config_path.relative_to(ROOT)} must not enable {key}")
        config_text = read_text(config_path)
        for forbidden in ("LXQT", "XORG", "WAYLAND", "GTK", "QT5", "QT6"):
            if forbidden in config_text:
                fail(f"the lightweight framebuffer target must not select a desktop stack ({forbidden})")
        if 'BR2_ROOTFS_OVERLAY="$(BR2_EXTERNAL_COS_PATH)/board/cos/x86_64/rootfs-overlay"' not in config_text:
            fail(f"{config_path.relative_to(ROOT)} must use the C_OS rootfs overlay")

    if "name: COS" not in read_text(EXTERNAL / "external.desc"):
        fail("Buildroot external name must match the BR2_EXTERNAL_COS_PATH used by defconfig")
    if 'source "$BR2_EXTERNAL_COS_PATH/package/cos-gui/Config.in"' not in read_text(EXTERNAL / "Config.in"):
        fail("Buildroot external Config.in must expose the C_OS GUI package")
    if "$(BR2_EXTERNAL_COS_PATH)/package/*/*.mk" not in read_text(EXTERNAL / "external.mk"):
        fail("Buildroot external.mk must register local target packages")
    gui_package = read_text(EXTERNAL / "package/cos-gui/cos-gui.mk")
    for token in ("COS_GUI_SITE_METHOD = local", "$(TARGET_CC)", "$(TARGET_DIR)/usr/bin/c-os-gui"):
        if token not in gui_package:
            fail(f"C_OS GUI Buildroot package is missing {token}")

    if args.effective_config is not None:
        if not args.effective_config.is_file():
            fail(f"effective Buildroot config does not exist: {args.effective_config}")
        effective = config_values(args.effective_config)
        for key, expected in PROFILE_REQUIRED_EFFECTIVE_CONFIG[args.profile].items():
            if effective.get(key) != expected:
                fail(f"resolved Buildroot .config ({args.profile}): expected {key}={expected}")
        for key in forbidden_by_profile[args.profile]:
            if effective.get(key) == "y":
                fail(f"resolved Buildroot .config ({args.profile}) must not enable {key}")
        external_path = effective.get("BR2_EXTERNAL_COS_PATH", "").strip('"')
        if not external_path or Path(external_path).resolve() != EXTERNAL.resolve():
            fail("resolved Buildroot config does not point to this C_OS external tree")
        if "BR2_PACKAGE_GCC_TARGET" in effective:
            fail("the base rootfs must not select a target-side GCC package")

    lock = read_text(EXTERNAL / "buildroot.lock")
    if not re.search(r"(?m)^BUILDROOT_COMMIT=[0-9a-f]{40}$", lock):
        fail("Buildroot source must be pinned to a full commit")
    if not re.search(r"(?m)^BUILDROOT_ARCHIVE_SHA256=[0-9a-f]{64}$", lock):
        fail("Buildroot source archive must have a SHA-256 pin")
    if "codeload.github.com/buildroot/buildroot/tar.gz/" not in lock:
        fail("Buildroot source must be fetched as a pinned source archive")

    ran_lock = read_text(EXTERNAL / "ran.lock")
    if not re.search(r"(?m)^RANLANG_COMMIT=[0-9a-f]{40}$", ran_lock):
        fail("Ran source must be pinned to a full commit")
    if not re.search(r"(?m)^RANLANG_ARCHIVE_SHA256=[0-9a-f]{64}$", ran_lock):
        fail("Ran source archive must have a SHA-256 pin")

    grub = read_text(BOARD / "grub.cfg")
    if 'set framebuffer_mode="vga=0x317"' not in grub or "$framebuffer_mode" not in grub:
        fail("BIOS GRUB entry must request the VESA 1024x768x16 framebuffer mode")
    busybox = read_text(BOARD / "busybox.fragment")
    for token in ("CONFIG_FEATURE_MDEV_CONF=y", "CONFIG_TTY=y", "CONFIG_CHOWN=y", "CONFIG_CHMOD=y"):
        if token not in busybox:
            fail(f"BusyBox fragment is missing required GUI support: {token}")

    linux = read_text(BOARD / "linux.fragment")
    for token in (
        "CONFIG_BLK_DEV_INITRD=y",
        "CONFIG_RD_GZIP=y",
        "CONFIG_DEVTMPFS_MOUNT=y",
        "CONFIG_SERIAL_8250_CONSOLE=y",
        "CONFIG_FB=y",
        "CONFIG_FB_EFI=y",
        "CONFIG_FB_VESA=y",
        "CONFIG_FRAMEBUFFER_CONSOLE=y",
        "CONFIG_IWLWIFI=m",
        "CONFIG_R8169=m",
    ):
        if token not in linux:
            fail(f"Linux kernel fragment is missing {token}")

    gui_source = read_text(EXTERNAL / "package/cos-gui/cos-gui.c")
    for token in ('open("/dev/fb0"', '"HOME", "RAN", "WI-FI", "SYSTEM", "CONSOLE"', "--version"):
        if token not in gui_source:
            fail(f"C_OS framebuffer UI is missing expected functionality: {token}")
    gui_profile = read_text(OVERLAY / "etc/profile.d/cos.sh")
    for token in ("C_OS_GUI_AUTOSTART", "C_OS_GUI_STARTED", "[ \"$current_tty\" = /dev/tty1 ]", "/usr/bin/c-os-gui"):
        if token not in gui_profile:
            fail(f"C_OS GUI must auto-start only on the local VT: {token}")
    fb_init_text = read_text(fb_init)
    for token in ("/dev/fb0", "chown coslive:coslive", "chmod 0660"):
        if token not in fb_init_text:
            fail(f"C_OS framebuffer permissions hook is missing {token}")

    cos = read_text(OVERLAY / "usr/bin/cos")
    for token in (
        "cos install gcc",
        "cos wifi connect",
        "cos time sync",
        "https://github.com/ehekufa/C_OS/releases/latest/download",
        "sha256sum",
        "GCC_SIGNATURE=cos-gcc-x86_64.tar.gz.sig",
        "GCC_PUBLIC_KEY=/etc/c-os/gcc-release-signing.pub",
        "GCC_ABI_FILE=/etc/c-os/abi",
        "tar -xOzf",
        "openssl dgst -sha256 -verify",
        "relocate-sdk.sh",
    ):
        if token not in cos:
            fail(f"C_OS helper is missing expected functionality: {token}")
    if "archlinux.org" in cos or "pacman" in cos:
        fail("the GCC installer must not rely on Arch package repositories")
    post_build = read_text(BOARD / "post-build.sh")
    for token in (
        "C_OS_GCC_RELEASE_PUBLIC_KEY",
        "$target_root/etc/c-os/abi",
        "$HOST_DIR/share/c-os/abi",
        "$target_root/etc/mdev.conf",
        "fb[0-9]+ coslive:coslive 0660",
    ):
        if token not in post_build:
            fail(f"post-build must embed release trust and ABI metadata: {token}")
    workflow = read_text(ROOT / ".github/workflows/build-iso.yml")
    for token in (
        "actions/cache/restore@v4",
        "actions/cache/save@v4",
        "build/buildroot-dl-${{ env.BUILDROOT_PROFILE }}",
        "build/ccache-${{ env.BUILDROOT_PROFILE }}",
        "build/buildroot-output-${{ env.BUILDROOT_PROFILE }}/build",
        "build/buildroot-output-${{ env.BUILDROOT_PROFILE }}/host",
        "BUILDROOT_PROFILE: ${{ (github.event_name == 'workflow_dispatch' || startsWith(github.ref, 'refs/tags/v')) && 'source' || 'fast' }}",
        "BUILDROOT_OUTPUT_CACHE_HIT",
        "make build",
        "make gcc-package",
        "tools/verify_c_os_iso.py",
        "secrets.COS_GCC_RELEASE_SIGNING_KEY",
        "openssl dgst -sha256 -sign",
        "cos-gcc-x86_64.tar.gz.sig",
    ):
        if token not in workflow:
            fail(f"Buildroot CI profile or release workflow is missing: {token}")

    build_script = read_text(ROOT / "tools/build_buildroot.sh")
    for token in (
        "cos_x86_64_fast_defconfig",
        "cos_x86_64_defconfig",
        "BUILDROOT_OUTPUT_CACHE_HIT",
        "cos-gui-dirclean",
        ".stamp_target_installed",
        '"${common_args[@]}" toolchain',
        "BUILDROOT_CROSS_PREFIX",
        "C_OS_ABI_ID",
        "features.h",
    ):
        if token not in build_script:
            fail(f"Buildroot incremental-cache refresh is missing: {token}")

    ran_build_script = read_text(ROOT / "tools/build_ran_sdk.sh")
    if "BUILDROOT_CROSS_PREFIX:-x86_64-buildroot-linux-gnu" not in ran_build_script:
        fail("Ran SDK builds must use the selected Buildroot toolchain when available")

    sample_rn = read_text(OVERLAY / "usr/share/c-os/examples/hello.rn")
    sample_c = read_text(OVERLAY / "usr/share/c-os/examples/hello.c")
    if 'unsafe extern "C"' not in sample_rn or "cos_message" not in sample_c:
        fail("Ran/C example must exercise the C ABI")

    for path in SHELL_FILES:
        check_syntax("bash", path)
    for path in POSIX_FILES:
        check_syntax("sh", path)

    print("C_OS source and fast Buildroot profiles are valid (source-built rootfs; no base GCC; minimal framebuffer UI).")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
