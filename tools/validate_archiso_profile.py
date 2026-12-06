#!/usr/bin/env python3
"""Static checks for the lightweight C_OS Archiso/Ran profile."""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
from pathlib import Path


REQUIRED_PACKAGES = {
    "amd-ucode",
    "base",
    "bash-completion",
    "gcc",
    "git",
    "iwd",
    "intel-ucode",
    "less",
    "libnewt",
    "linux",
    "linux-firmware",
    "make",
    "mesa",
    "mkinitcpio",
    "mkinitcpio-archiso",
    "networkmanager",
    "nano",
    "pkgconf",
    "python",
    "sudo",
    "syslinux",
    "xf86-input-libinput",
    "xorg-server",
    "xorg-xinit",
}

OMITTED_HEAVY_PACKAGES = {
    "gvfs",
    "lxqt-config",
    "lxqt-panel",
    "lxqt-session",
    "network-manager-applet",
    "openbox",
    "pavucontrol-qt",
    "pipewire",
    "pipewire-pulse",
    "sddm",
    "udisks2",
    "wireplumber",
}

REQUIRED_FILES = {
    "profiledef.sh",
    "packages.x86_64",
    "pacman.conf",
    "ran-stack.lock",
    "ran/cos_prism.c",
    "ran/cos_prism.rn",
    "syslinux/syslinux.cfg",
    "efiboot/loader/loader.conf",
    "efiboot/loader/entries/01-cos-live.conf",
    "airootfs/etc/hostname",
    "airootfs/etc/NetworkManager/conf.d/20-iwd.conf",
    "airootfs/etc/systemd/system/NetworkManager.service.d/10-iwd.conf",
    "airootfs/etc/mkinitcpio.conf.d/archiso.conf",
    "airootfs/etc/sysusers.d/cos-live.conf",
    "airootfs/etc/sudoers.d/10-cos-live",
    "airootfs/etc/systemd/system/cos-live-setup.service",
    "airootfs/etc/systemd/system/getty@tty1.service.d/10-cos-live-autologin.conf",
    "airootfs/etc/systemd/system/etc-pacman.d-gnupg.mount",
    "airootfs/etc/systemd/system/pacman-init.service",
    "airootfs/etc/X11/xorg.conf.d/00-cos-keyboard.conf",
    "airootfs/home/coslive/.bash_profile",
    "airootfs/usr/local/bin/cos-gfx",
    "airootfs/usr/share/doc/c-os-live/README.txt",
}

SYSTEMD_LINKS = {
    "airootfs/etc/systemd/system/default.target": "/usr/lib/systemd/system/multi-user.target",
    "airootfs/etc/systemd/system/multi-user.target.wants/NetworkManager.service": "/usr/lib/systemd/system/NetworkManager.service",
    "airootfs/etc/systemd/system/multi-user.target.wants/iwd.service": "/usr/lib/systemd/system/iwd.service",
    "airootfs/etc/systemd/system/multi-user.target.wants/cos-live-setup.service": "/etc/systemd/system/cos-live-setup.service",
    "airootfs/etc/systemd/system/multi-user.target.wants/pacman-init.service": "../pacman-init.service",
    "airootfs/etc/systemd/system/getty.target.wants/getty@tty1.service": "/usr/lib/systemd/system/getty@.service",
    "airootfs/etc/systemd/system/sysinit.target.wants/systemd-sysusers.service": "/usr/lib/systemd/system/systemd-sysusers.service",
    "airootfs/etc/systemd/system/sysinit.target.wants/systemd-timesyncd.service": "/usr/lib/systemd/system/systemd-timesyncd.service",
    "airootfs/etc/systemd/system/sysinit.target.wants/systemd-time-wait-sync.service": "/usr/lib/systemd/system/systemd-time-wait-sync.service",
}


def fail(message: str) -> None:
    print(f"ERROR: {message}", file=sys.stderr)
    raise SystemExit(1)


def read_text(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8")
    except OSError as exc:
        fail(f"cannot read {path}: {exc}")


def require_contains(path: Path, *needles: str) -> None:
    text = read_text(path)
    for needle in needles:
        if needle not in text:
            fail(f"{path}: expected to find {needle!r}")


def check_bash(path: Path) -> None:
    result = subprocess.run(["bash", "-n", str(path)], text=True, capture_output=True)
    if result.returncode:
        fail(f"bash -n failed for {path}:\n{result.stderr.strip()}")


def validate_profile(profile: Path) -> None:
    profile = profile.resolve()
    if not profile.is_dir():
        fail(f"profile directory does not exist: {profile}")

    missing = sorted(rel for rel in REQUIRED_FILES if not (profile / rel).is_file())
    if missing:
        fail("missing required profile files: " + ", ".join(missing))

    profiledef = profile / "profiledef.sh"
    check_bash(profiledef)
    metadata_script = r"""
set -Eeuo pipefail
source "$1"
[[ "$iso_name" == "c-os-live" ]]
[[ "$arch" == "x86_64" ]]
[[ "$install_dir" == "cos" ]]
[[ "$airootfs_image_type" == "squashfs" ]]
[[ " ${bootmodes[*]} " == *" bios.syslinux "* ]]
[[ " ${bootmodes[*]} " == *" uefi.systemd-boot "* ]]
[[ "${file_permissions["/etc/sudoers.d/10-cos-live"]}" == "0:0:440" ]]
[[ "${file_permissions["/home/coslive"]}" == "1000:1000:750" ]]
"""
    env = os.environ.copy()
    env["SOURCE_DATE_EPOCH"] = "0"
    metadata = subprocess.run(
        ["bash", "-c", metadata_script, "validate-profile", str(profiledef)],
        env=env,
        text=True,
        capture_output=True,
    )
    if metadata.returncode:
        fail(f"profiledef.sh metadata check failed:\n{metadata.stderr.strip()}")

    package_file = profile / "packages.x86_64"
    packages: list[str] = []
    for line_number, line in enumerate(read_text(package_file).splitlines(), start=1):
        item = line.strip()
        if not item or item.startswith("#"):
            continue
        if re.search(r"\s", item):
            fail(f"{package_file}:{line_number}: expected one package name per line")
        if item in packages:
            fail(f"{package_file}:{line_number}: duplicate package {item!r}")
        packages.append(item)

    absent = sorted(REQUIRED_PACKAGES.difference(packages))
    if absent:
        fail("required packages are missing: " + ", ".join(absent))
    heavy = sorted(OMITTED_HEAVY_PACKAGES.intersection(packages))
    if heavy:
        fail("heavy desktop/audio packages were re-added: " + ", ".join(heavy))
    if len(packages) > 28:
        fail(f"lightweight profile has too many direct packages: {len(packages)} > 28")

    pacman_conf = read_text(profile / "pacman.conf")
    for repo in ("[core]", "[extra]"):
        if repo not in pacman_conf:
            fail(f"pacman.conf is missing the {repo} repository")
    if "Include = /etc/pacman.d/mirrorlist" not in pacman_conf:
        fail("pacman.conf must use the Arch mirror list")

    initcpio = read_text(profile / "airootfs/etc/mkinitcpio.conf.d/archiso.conf")
    for hook in ("archiso", "archiso_loop_mnt", "block", "filesystems"):
        if hook not in initcpio:
            fail(f"Archiso mkinitcpio config is missing the {hook!r} hook")

    syslinux = read_text(profile / "syslinux/syslinux.cfg")
    if not re.search(r"(?m)^DEFAULT\s+c_os\s*$", syslinux):
        fail("Syslinux must default to the C_OS live entry")
    boot_tokens = (
        "archisobasedir=%INSTALL_DIR%",
        "archisosearchuuid=%ARCHISO_UUID%",
        "%KERNEL_PARAMS%",
        "/%INSTALL_DIR%/boot/%ARCH%/vmlinuz-linux",
    )
    for token in boot_tokens:
        if token not in syslinux:
            fail(f"Syslinux boot config is missing the Archiso token {token!r}")

    efiboot = profile / "efiboot/loader"
    loader_conf = read_text(efiboot / "loader.conf")
    default_entry = re.search(r"(?m)^default\s+(\S+)", loader_conf)
    if not default_entry:
        fail("systemd-boot loader.conf has no default entry")
    entry_path = efiboot / "entries" / default_entry.group(1)
    if not entry_path.is_file():
        fail(f"systemd-boot default entry does not exist: {entry_path}")
    entry = read_text(entry_path)
    for token in boot_tokens:
        if token not in entry:
            fail(f"UEFI boot entry is missing the Archiso token {token!r}")

    for rel, target in SYSTEMD_LINKS.items():
        link = profile / rel
        if not link.is_symlink():
            fail(f"expected a systemd enablement symlink: {link}")
        if os.readlink(link) != target:
            fail(f"{link} points to {os.readlink(link)!r}, expected {target!r}")

    sysusers = read_text(profile / "airootfs/etc/sysusers.d/cos-live.conf")
    if not re.search(r"(?m)^u\s+coslive\s+1000:1000\s+", sysusers):
        fail("the ephemeral coslive user must have fixed UID/GID 1000")
    if not re.search(r"(?m)^m\s+coslive\s+wheel\s*$", sysusers):
        fail("coslive must be added to the wheel group")

    require_contains(
        profile / "airootfs/etc/systemd/system/cos-live-setup.service",
        "ExecStart=/usr/bin/systemd-sysusers",
        "Before=getty@tty1.service",
        "WantedBy=multi-user.target",
    )
    require_contains(
        profile / "airootfs/etc/systemd/system/getty@tty1.service.d/10-cos-live-autologin.conf",
        "Requires=cos-live-setup.service",
        "After=cos-live-setup.service",
        "--autologin coslive",
    )
    require_contains(
        profile / "airootfs/etc/sudoers.d/10-cos-live",
        "%wheel ALL=(ALL:ALL) NOPASSWD: ALL",
    )
    require_contains(
        profile / "airootfs/etc/systemd/system/pacman-init.service",
        "Requires=etc-pacman.d-gnupg.mount",
        "ExecStart=/usr/bin/pacman-key --init",
        "ExecStart=/usr/bin/pacman-key --populate",
    )
    require_contains(
        profile / "airootfs/etc/systemd/system/etc-pacman.d-gnupg.mount",
        "What=tmpfs",
        "Where=/etc/pacman.d/gnupg",
    )

    bash_profile = profile / "airootfs/home/coslive/.bash_profile"
    check_bash(bash_profile)
    require_contains(bash_profile, "/opt/ran-sdk/bin", "cos-gfx", "nmtui")
    require_contains(profile / "airootfs/usr/local/bin/cos-gfx", "exec startx", "/usr/lib/c-os-live/ran-prism")
    singularity_link = profile / "airootfs/usr/local/bin/singularity"
    if not singularity_link.is_symlink() or os.readlink(singularity_link) != "/opt/ran-sdk/bin/singularity":
        fail(f"singularity command must link to /opt/ran-sdk/bin/singularity: {singularity_link}")

    keyboard = profile / "airootfs/etc/X11/xorg.conf.d/00-cos-keyboard.conf"
    require_contains(keyboard, 'Option "XkbLayout" "us,ru"', 'Option "XkbOptions" "grp:alt_shift_toggle"')
    require_contains(profile / "airootfs/etc/NetworkManager/conf.d/20-iwd.conf", "wifi.backend=iwd")
    require_contains(
        profile / "airootfs/etc/systemd/system/NetworkManager.service.d/10-iwd.conf",
        "Wants=iwd.service",
        "After=iwd.service",
    )

    lock = read_text(profile / "ran-stack.lock")
    for key, expected in (
        ("RANLANG_ARCHIVE_URL", "https://codeload.github.com/ehekufa/ranlang/tar.gz"),
        ("RANLANG_COMMIT", "712310006485b6a26e8d1139a9c709ea82e79707"),
        ("RANLANG_VERSION", "1.0.1-alpha.1"),
        ("RAYLIB_VERSION", "5.5.0"),
        ("RAYLIB_OPENGL", "2.1"),
        ("RAYLIB_AUDIO", "disabled"),
        ("RAYLIB_WINDOW_BACKEND", "x11"),
    ):
        if not re.search(rf"(?m)^{key}={re.escape(expected)}$", lock):
            fail(f"Ran stack lock is missing {key}={expected}")

    ran_source = profile / "ran/cos_prism.rn"
    require_contains(ran_source, 'unsafe extern "C"', "cos_prism_open", "cos_prism_draw", "cos_prism_close")
    adapter = profile / "ran/cos_prism.c"
    require_contains(adapter, "#include <raylib.h>", "C_OS_RAN_TEST", "SetTargetFPS(30)", "DrawRectangleGradientV")

    root = Path(__file__).resolve().parents[1]
    overlay_script = root / "tools/build_ran_live_overlay.sh"
    check_bash(overlay_script)
    require_contains(
        overlay_script,
        "bootstrap-sdk.sh",
        "OPENGL_VERSION",
        "SUPPORT_MODULE_RAUDIO=OFF",
        "GLFW_BUILD_WAYLAND=OFF",
        "GLFW_BUILD_X11=ON",
    )

    mirror_hook = profile / "airootfs/etc/pacman.d/hooks/uncomment-mirrors.hook"
    cleanup_hook = profile / "airootfs/etc/pacman.d/hooks/zzzz99-remove-custom-hooks-from-airootfs.hook"
    require_contains(mirror_hook, "Target = pacman-mirrorlist", "remove from airootfs!")
    require_contains(cleanup_hook, "remove from airootfs!", "grep -Frl")

    print(
        f"Archiso profile OK: {len(packages)} direct packages, x86_64, BIOS/UEFI, "
        "text-first live session, pinned Ran + low-resource Raylib."
    )


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", nargs="?", default="profiles/cos-live", help="Archiso profile directory")
    args = parser.parse_args()
    validate_profile(Path(args.profile))


if __name__ == "__main__":
    main()
