#!/usr/bin/env bash
# shellcheck disable=SC2034

iso_name="c-os-live"
iso_label="COS_$(date --date="@${SOURCE_DATE_EPOCH:-$(date +%s)}" +%Y%m)"
iso_publisher="C_OS Project"
iso_application="C_OS Live Desktop (Arch Linux)"
iso_version="$(date --date="@${SOURCE_DATE_EPOCH:-$(date +%s)}" +%Y.%m.%d)"
install_dir="cos"
arch="x86_64"
bootmodes=('bios.syslinux' 'uefi.systemd-boot')
pacman_conf="pacman.conf"
airootfs_image_type="squashfs"
airootfs_image_tool_options=('-comp' 'xz' '-Xbcj' 'x86' '-b' '1M' '-Xdict-size' '1M')

declare -A file_permissions=()
file_permissions=(
  ["/etc/sudoers.d/10-cos-live"]="0:0:440"
  ["/home/coslive"]="1000:1000:750"
  ["/home/coslive/.config"]="1000:1000:755"
  ["/home/coslive/.config/lxqt"]="1000:1000:755"
  ["/home/coslive/.config/lxqt/lxqt.conf"]="1000:1000:644"
  ["/home/coslive/.config/pcmanfm-qt"]="1000:1000:755"
  ["/home/coslive/.config/pcmanfm-qt/lxqt"]="1000:1000:755"
  ["/home/coslive/.config/pcmanfm-qt/lxqt/settings.conf"]="1000:1000:644"
  ["/home/coslive/Desktop"]="1000:1000:755"
  ["/home/coslive/Desktop/C_OS Settings.desktop"]="1000:1000:755"
  ["/home/coslive/Desktop/C_OS Network.desktop"]="1000:1000:755"
)
