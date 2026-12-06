#!/usr/bin/env python3
"""Static checks for the C_OS Archiso profile (no Arch host required)."""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path


REQUIRED_PACKAGES = {
    "base",
    "linux",
    "linux-firmware",
    "mkinitcpio",
    "mkinitcpio-archiso",
    "syslinux",
    "sddm",
    "xorg-server",
    "lxqt-session",
    "lxqt-panel",
    "openbox",
    "networkmanager",
    "iwd",
    "libnewt",
    "ttf-dejavu",
    "sudo",
}

OMITTED_HEAVY_PACKAGES = {
    "network-manager-applet",
    "gvfs",
    "noto-fonts",
    "noto-fonts-emoji",
    "alsa-utils",
}

REQUIRED_FILES = {
    "profiledef.sh",
    "packages.x86_64",
    "pacman.conf",
    "syslinux/syslinux.cfg",
    "efiboot/loader/loader.conf",
    "efiboot/loader/entries/01-cos-live.conf",
    "airootfs/etc/hostname",
    "airootfs/etc/NetworkManager/conf.d/20-iwd.conf",
    "airootfs/etc/systemd/system/NetworkManager.service.d/10-iwd.conf",
    "airootfs/etc/mkinitcpio.conf.d/archiso.conf",
    "airootfs/etc/sysusers.d/cos-live.conf",
    "airootfs/etc/sudoers.d/10-cos-live",
    "airootfs/etc/sddm.conf.d/10-cos-live.conf",
    "airootfs/etc/systemd/system/sddm.service.d/10-cos-live-user.conf",
    "airootfs/etc/systemd/system/cos-live-setup.service",
    "airootfs/etc/systemd/system/etc-pacman.d-gnupg.mount",
    "airootfs/etc/systemd/system/pacman-init.service",
    "airootfs/home/coslive/.config/lxqt/lxqt.conf",
    "airootfs/home/coslive/.config/pcmanfm-qt/lxqt/settings.conf",
    "airootfs/home/coslive/Desktop/C_OS Network.desktop",
    "airootfs/usr/share/backgrounds/c_os/c_os-prism.svg",
    "airootfs/usr/share/lxqt/themes/C_OS/lxqt-panel.qss",
}

SYSTEMD_LINKS = {
    "airootfs/etc/systemd/system/default.target": "/usr/lib/systemd/system/graphical.target",
    "airootfs/etc/systemd/system/display-manager.service": "/usr/lib/systemd/system/sddm.service",
    "airootfs/etc/systemd/system/graphical.target.wants/sddm.service": "/usr/lib/systemd/system/sddm.service",
    "airootfs/etc/systemd/system/graphical.target.wants/cos-live-setup.service": "/etc/systemd/system/cos-live-setup.service",
    "airootfs/etc/systemd/system/multi-user.target.wants/NetworkManager.service": "/usr/lib/systemd/system/NetworkManager.service",
    "airootfs/etc/systemd/system/multi-user.target.wants/iwd.service": "/usr/lib/systemd/system/iwd.service",
    "airootfs/etc/systemd/system/sysinit.target.wants/systemd-sysusers.service": "/usr/lib/systemd/system/systemd-sysusers.service",
    "airootfs/etc/systemd/system/sysinit.target.wants/systemd-timesyncd.service": "/usr/lib/systemd/system/systemd-timesyncd.service",
    "airootfs/etc/systemd/system/sysinit.target.wants/systemd-time-wait-sync.service": "/usr/lib/systemd/system/systemd-time-wait-sync.service",
    "airootfs/etc/systemd/system/multi-user.target.wants/pacman-init.service": "../pacman-init.service",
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


def validate_profile(profile: Path) -> None:
    profile = profile.resolve()
    if not profile.is_dir():
        fail(f"profile directory does not exist: {profile}")

    missing = sorted(rel for rel in REQUIRED_FILES if not (profile / rel).is_file())
    if missing:
        fail("missing required profile files: " + ", ".join(missing))

    profiledef = profile / "profiledef.sh"
    syntax = subprocess.run(["bash", "-n", str(profiledef)], text=True, capture_output=True)
    if syntax.returncode:
        fail(f"bash -n failed for {profiledef}:\n{syntax.stderr.strip()}")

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
        fail("packages selected for the lightweight profile were re-added: " + ", ".join(heavy))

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

    sddm = read_text(profile / "airootfs/etc/sddm.conf.d/10-cos-live.conf")
    for line in ("User=coslive", "Session=lxqt.desktop"):
        if line not in sddm:
            fail(f"SDDM autologin is missing {line!r}")
    require_contains(
        profile / "airootfs/etc/systemd/system/sddm.service.d/10-cos-live-user.conf",
        "After=cos-live-setup.service",
        "Requires=cos-live-setup.service",
    )
    require_contains(
        profile / "airootfs/etc/systemd/system/cos-live-setup.service",
        "ExecStart=/usr/bin/systemd-sysusers",
        "Before=sddm.service",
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

    lxqt = profile / "airootfs/home/coslive/.config/lxqt/lxqt.conf"
    desktop = profile / "airootfs/home/coslive/.config/pcmanfm-qt/lxqt/settings.conf"
    require_contains(lxqt, "theme=C_OS", "icon_theme=breeze")
    wallpaper = re.search(r"(?m)^Wallpaper=(.+)$", read_text(desktop))
    if not wallpaper:
        fail(f"no wallpaper is configured in {desktop}")
    wallpaper_path = profile / "airootfs" / wallpaper.group(1).lstrip("/")
    if not wallpaper_path.is_file():
        fail(f"configured wallpaper does not exist: {wallpaper_path}")
    try:
        ET.parse(wallpaper_path)
    except ET.ParseError as exc:
        fail(f"invalid wallpaper SVG {wallpaper_path}: {exc}")

    theme_dir = profile / "airootfs/usr/share/lxqt/themes/C_OS"
    for theme_file in ("lxqt-panel.qss", "lxqt-runner.qss", "lxqt-config.qss"):
        if not (theme_dir / theme_file).is_file():
            fail(f"C_OS LXQt theme is missing {theme_file}")

    mirror_hook = profile / "airootfs/etc/pacman.d/hooks/uncomment-mirrors.hook"
    cleanup_hook = profile / "airootfs/etc/pacman.d/hooks/zzzz99-remove-custom-hooks-from-airootfs.hook"
    require_contains(mirror_hook, "Target = pacman-mirrorlist", "remove from airootfs!")
    require_contains(cleanup_hook, "remove from airootfs!", "grep -Frl")

    keyboard = profile / "airootfs/etc/X11/xorg.conf.d/00-cos-keyboard.conf"
    require_contains(keyboard, 'Option "XkbLayout" "us,ru"', 'Option "XkbOptions" "grp:alt_shift_toggle"')
    require_contains(profile / "airootfs/etc/NetworkManager/conf.d/20-iwd.conf", "wifi.backend=iwd")
    require_contains(
        profile / "airootfs/etc/systemd/system/NetworkManager.service.d/10-iwd.conf",
        "Wants=iwd.service",
        "After=iwd.service",
    )
    require_contains(
        profile / "airootfs/home/coslive/Desktop/C_OS Network.desktop",
        "Exec=qterminal -e nmtui",
        "Name[ru]=Настройка сети",
    )
    require_contains(lxqt, "DejaVu Sans")
    require_contains(desktop, "DejaVu Sans")

    print(
        f"Archiso profile OK: {len(packages)} packages, x86_64, BIOS Syslinux + UEFI systemd-boot, "
        "LXQt C_OS theme and ephemeral live user."
    )


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", nargs="?", default="profiles/cos-live", help="Archiso profile directory")
    args = parser.parse_args()
    validate_profile(Path(args.profile))


if __name__ == "__main__":
    main()
