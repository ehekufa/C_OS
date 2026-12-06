#!/usr/bin/env bash
# shellcheck disable=SC2034

iso_name="c-os-live"
iso_label="COS_$(date --date="@${SOURCE_DATE_EPOCH:-$(date +%s)}" +%Y%m)"
iso_publisher="C_OS Project"
iso_application="C_OS Minimal Live (Arch Linux + Ran)"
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
  ["/home/coslive/.bash_profile"]="1000:1000:644"
)
