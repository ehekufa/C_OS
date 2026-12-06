#!/usr/bin/env bash
set -Eeuo pipefail

if [[ $# -lt 1 ]]; then
  echo "Usage: $0 <target-root>" >&2
  exit 2
fi

target_root=$(cd -- "$1" && pwd -P)
board_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
repo_root=$(cd -- "$board_dir/../../../.." && pwd -P)

# sudo refuses permissive drop-ins; Buildroot copies overlay files with the
# checkout's mode, so set the final mode here before filesystem generation.
if [[ -f $target_root/etc/sudoers.d/10-cos-live ]]; then
  chmod 0440 "$target_root/etc/sudoers.d/10-cos-live"
fi

# The framebuffer workspace runs as the unprivileged live account. Keep the
# stock BusyBox mdev rules and add access for its framebuffer device only.
mdev_conf=$target_root/etc/mdev.conf
[[ -f $mdev_conf ]] || {
  echo "Buildroot mdev configuration is missing: $mdev_conf" >&2
  exit 1
}
if ! grep -Fxq 'fb[0-9]+ coslive:coslive 0660' "$mdev_conf"; then
  printf '\n# C_OS framebuffer workspace access\nfb[0-9]+ coslive:coslive 0660\n' >> "$mdev_conf"
fi

# Pin the userspace ABI to the exact target glibc used by this Buildroot build.
[[ ${C_OS_ABI_ID:-} =~ ^x86_64-glibc-[0-9]+[.][0-9]+$ ]] || {
  echo "Invalid or missing C_OS_ABI_ID" >&2
  exit 1
}
[[ -n ${HOST_DIR:-} && -d $HOST_DIR ]] || {
  echo "Buildroot HOST_DIR is missing; cannot package ABI metadata" >&2
  exit 1
}
install -d "$target_root/etc/c-os" "$HOST_DIR/share/c-os"
printf '%s\n' "$C_OS_ABI_ID" > "$target_root/etc/c-os/abi"
printf '%s\n' "$C_OS_ABI_ID" > "$HOST_DIR/share/c-os/abi"
chmod 0644 "$target_root/etc/c-os/abi" "$HOST_DIR/share/c-os/abi"
metadata_epoch=${SOURCE_DATE_EPOCH:-0}
touch -d "@$metadata_epoch" "$target_root/etc/c-os/abi" "$HOST_DIR/share/c-os/abi"

# The trusted public key is derived from the signing private key in CI and is
# embedded only in release images. Local development images cannot install a
# release GCC package unless a public key is supplied explicitly.
if [[ -n ${C_OS_GCC_RELEASE_PUBLIC_KEY:-} ]]; then
  [[ -r $C_OS_GCC_RELEASE_PUBLIC_KEY ]] || {
    echo "Release verification key is not readable: $C_OS_GCC_RELEASE_PUBLIC_KEY" >&2
    exit 1
  }
  install -m 0644 "$C_OS_GCC_RELEASE_PUBLIC_KEY" \
    "$target_root/etc/c-os/gcc-release-signing.pub"
fi

# Do not accidentally ship a target-side C compiler in the base image.
for compiler in gcc g++ cc c++; do
  if [[ -e $target_root/usr/bin/$compiler || -e $target_root/bin/$compiler ]]; then
    echo "The base C_OS rootfs must not contain a target compiler: $compiler" >&2
    exit 1
  fi
done

# Keep the same disposable live account available over serial for VM smoke
# tests and headless users. The normal graphical-console getty is configured
# by Buildroot from the defconfig.
inittab=$target_root/etc/inittab
if [[ -f $inittab ]] && ! grep -q '^ttyS0::' "$inittab"; then
  printf '\nttyS0::respawn:/sbin/getty -L -n -l /usr/bin/cos-autologin ttyS0 115200 vt100 # C_OS serial console\n' >> "$inittab"
fi

RAN_BUILD_ROOT=${RAN_BUILD_ROOT:-$repo_root/build/ran-sdk-build} \
  "$repo_root/tools/build_ran_sdk.sh" "$target_root"
