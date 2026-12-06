#!/usr/bin/env bash
# Build the C_OS ISO or relocatable optional GCC SDK from pinned Buildroot.
set -Eeuo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
lock=$root/buildroot/buildroot.lock
# shellcheck source=buildroot/buildroot.lock
source "$lock"

[[ $BUILDROOT_COMMIT =~ ^[0-9a-f]{40}$ ]] || { echo "Invalid Buildroot commit pin" >&2; exit 1; }
[[ $BUILDROOT_ARCHIVE_SHA256 =~ ^[0-9a-f]{64}$ ]] || { echo "Invalid Buildroot archive SHA-256" >&2; exit 1; }

mode=${1:-iso}
case "$mode" in
  iso|sdk) ;;
  *) echo "Usage: $0 [iso|sdk]" >&2; exit 2 ;;
esac

profile=${BUILDROOT_PROFILE:-source}
case "$profile" in
  source)
    defconfig=cos_x86_64_defconfig
    cross_prefix=x86_64-buildroot-linux-gnu
    ;;
  fast)
    defconfig=cos_x86_64_fast_defconfig
    cross_prefix=x86_64-linux
    ;;
  *) echo "BUILDROOT_PROFILE must be source or fast (got: $profile)" >&2; exit 2 ;;
esac
export BUILDROOT_CROSS_PREFIX="$cross_prefix"
if [[ $mode == sdk && $profile != source ]]; then
  echo "The GCC SDK requires the source-built internal toolchain profile" >&2
  exit 2
fi

for command in curl sha256sum tar make python3 awk; do
  command -v "$command" >/dev/null 2>&1 || { echo "$command is required to build C_OS" >&2; exit 127; }
done

build_dir=$root/build
archive=$build_dir/buildroot-$BUILDROOT_VERSION.tar.gz
br_src=${BUILDROOT_SOURCE_DIR:-$build_dir/buildroot-source-$BUILDROOT_VERSION}
br_out=${BUILDROOT_OUTPUT_DIR:-$build_dir/buildroot-output-$profile}
br_dl=${BUILDROOT_DL_DIR:-$build_dir/buildroot-dl-$profile}
[[ $br_out == /* ]] || br_out=$root/$br_out
[[ $br_dl == /* ]] || br_dl=$root/$br_dl
mkdir -p "$build_dir" "$br_dl"

if [[ ! -f $archive ]] || [[ $(sha256sum "$archive" | awk '{print $1}') != "$BUILDROOT_ARCHIVE_SHA256" ]]; then
  rm -f "$archive"
  printf 'Fetching Buildroot %s at %s...\n' "$BUILDROOT_VERSION" "$BUILDROOT_COMMIT"
  curl --fail --location --retry 3 --silent --show-error "$BUILDROOT_ARCHIVE_URL" -o "$archive"
fi
actual_sha=$(sha256sum "$archive" | awk '{print $1}')
[[ $actual_sha == "$BUILDROOT_ARCHIVE_SHA256" ]] || {
  echo "Buildroot source archive checksum mismatch: $actual_sha" >&2
  exit 1
}

if [[ ! -f $br_src/.c-os-buildroot-commit ]] || [[ $(<"$br_src/.c-os-buildroot-commit") != "$BUILDROOT_COMMIT" ]]; then
  extract_dir=$build_dir/.buildroot-source.tmp.$$
  rm -rf "$extract_dir" "$br_src"
  mkdir -p "$extract_dir"
  tar -xzf "$archive" -C "$extract_dir" --strip-components=1 --no-same-owner
  printf '%s\n' "$BUILDROOT_COMMIT" > "$extract_dir/.c-os-buildroot-commit"
  mv "$extract_dir" "$br_src"
fi

export SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH:-$(git -C "$root" log -1 --format=%ct)}
mkdir -p "$br_out"
make -C "$br_src" O="$br_out" \
  BR2_EXTERNAL="$root/buildroot" \
  BR2_DL_DIR="$br_dl" \
  "$defconfig"
python3 "$root/tools/validate_c_os.py" \
  --profile "$profile" \
  --effective-config "$br_out/.config"

jobs=${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || printf '2')}
common_args=(
  -C "$br_src"
  O="$br_out"
  BR2_EXTERNAL="$root/buildroot"
  BR2_DL_DIR="$br_dl"
  BR2_SDK_PREFIX=cos-gcc-x86_64
  -j"$jobs"
)

# CI caches only Buildroot's host tools and package work directories. Recreate
# the target and images from scratch, reinstalling cached package outputs, so
# rootfs overlays and post-build scripts always reflect the checked-out source.
if [[ ${BUILDROOT_OUTPUT_CACHE_HIT:-false} == true ]]; then
  printf 'Reusing cached Buildroot package outputs; refreshing target and images...\n'
  rm -rf "$br_out/target" "$br_out/images"
  if [[ -d $br_out/build ]]; then
    find "$br_out/build" -type f -name '.stamp_target_installed' -delete
  fi
fi

# Materialize the selected toolchain before building the rootfs. Apart from
# warming the source-built GCC on release/manual builds, this lets the image's
# ABI marker reflect the actual compiler sysroot (including fast external CI).
make "${common_args[@]}" toolchain
toolchain_cc=$br_out/host/bin/$cross_prefix-gcc
[[ -x $toolchain_cc ]] || {
  echo "Buildroot did not install the expected compiler: $toolchain_cc" >&2
  exit 1
}
glibc_macros=$("$toolchain_cc" -dM -E -x c -include features.h /dev/null)
glibc_major=$(awk '$2 == "__GLIBC__" { print $3; exit }' <<< "$glibc_macros")
glibc_minor=$(awk '$2 == "__GLIBC_MINOR__" { print $3; exit }' <<< "$glibc_macros")
[[ $glibc_major =~ ^[0-9]+$ && $glibc_minor =~ ^[0-9]+$ ]] || {
  echo "Could not determine the selected toolchain's glibc ABI from $toolchain_cc" >&2
  exit 1
}
C_OS_ABI_ID="x86_64-glibc-$glibc_major.$glibc_minor"
export C_OS_ABI_ID
printf 'Using C_OS userspace ABI %s from %s\n' "$C_OS_ABI_ID" "$toolchain_cc"

# Buildroot does not notice edits to a local-site package after extraction.
# Always re-copy and compile the small C_OS UI from the current checkout.
make "${common_args[@]}" cos-gui-dirclean

if [[ $mode == sdk ]]; then
  make "${common_args[@]}" sdk
else
  make "${common_args[@]}"
fi

iso_source=$br_out/images/rootfs.iso9660
[[ -s $iso_source ]] || { echo "Buildroot did not produce $iso_source" >&2; exit 1; }
mkdir -p "$root/out"
install -m 0644 "$iso_source" "$root/out/c-os-live-x86_64.iso"
printf 'Built C_OS live ISO: %s (%s bytes)\n' \
  "$root/out/c-os-live-x86_64.iso" "$(stat -c '%s' "$root/out/c-os-live-x86_64.iso")"

if [[ $mode == sdk ]]; then
  "$root/tools/package_gcc_sdk.sh" "$br_out" "$root/out"
fi
