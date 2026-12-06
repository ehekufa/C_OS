#!/usr/bin/env bash
# Fetch, bootstrap, and test the pinned Ran SDK; optionally install it in a
# Buildroot target root. The compiler binary is static for broad glibc support.
set -Eeuo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
lock=$root/buildroot/ran.lock
# shellcheck source=buildroot/ran.lock
source "$lock"

[[ $RANLANG_COMMIT =~ ^[0-9a-f]{40}$ ]] || { echo "Invalid Ran commit pin" >&2; exit 1; }
[[ $RANLANG_ARCHIVE_SHA256 =~ ^[0-9a-f]{64}$ ]] || { echo "Invalid Ran archive SHA-256" >&2; exit 1; }
[[ $RANLANG_VERSION == "1.0.1-alpha.1" ]] || { echo "Unexpected Ran version pin: $RANLANG_VERSION" >&2; exit 1; }

for command in curl sha256sum tar cc; do
  command -v "$command" >/dev/null 2>&1 || { echo "$command is required to prepare the Ran SDK" >&2; exit 127; }
done

build_root=${RAN_BUILD_ROOT:-$root/build/ran-sdk-build}
archive=$build_root/ranlang-$RANLANG_COMMIT.tar.gz
source_tree=$build_root/source
work=$build_root/work
sdk=$work/opt/ran-sdk

mkdir -p "$build_root"
if [[ ! -f $archive ]] || [[ $(sha256sum "$archive" | awk '{print $1}') != "$RANLANG_ARCHIVE_SHA256" ]]; then
  rm -f "$archive"
  curl --fail --location --retry 3 --silent --show-error \
    "$RANLANG_ARCHIVE_URL/$RANLANG_COMMIT" -o "$archive"
fi
actual_sha=$(sha256sum "$archive" | awk '{print $1}')
[[ $actual_sha == "$RANLANG_ARCHIVE_SHA256" ]] || {
  echo "Ran source archive checksum mismatch: $actual_sha" >&2
  exit 1
}

rm -rf "$source_tree" "$work"
mkdir -p "$source_tree" "$work/opt"
tar -xzf "$archive" -C "$source_tree" --strip-components=1 --no-same-owner
actual_version=$(<"$source_tree/RAN_VERSION")
[[ $actual_version == "$RANLANG_VERSION" ]] || {
  echo "Ran version mismatch: expected $RANLANG_VERSION, got $actual_version" >&2
  exit 1
}

target_triplet=${BUILDROOT_CROSS_PREFIX:-x86_64-buildroot-linux-gnu}
if [[ -n ${HOST_DIR:-} && -x $HOST_DIR/bin/$target_triplet-gcc ]]; then
  host_cc=$HOST_DIR/bin/$target_triplet-gcc
else
  host_cc=$(command -v "${HOSTCC:-cc}")
fi
static_cc=$build_root/cc-static
cat > "$static_cc" <<EOF
#!/bin/sh
exec "$host_cc" -static "\$@"
EOF
chmod 0755 "$static_cc"

CC="$static_cc" bash "$source_tree/tools/bootstrap-sdk.sh" "$sdk"
if [[ -f $sdk/bin/singularity ]]; then
  sed -i 's/^CC=.*$/CC="${CC:-cc}"/' "$sdk/bin/singularity"
fi
"$sdk/bin/singularity" --version
example_rn=$root/buildroot/board/cos/x86_64/rootfs-overlay/usr/share/c-os/examples/hello.rn
example_c=$root/buildroot/board/cos/x86_64/rootfs-overlay/usr/share/c-os/examples/hello.c
"$sdk/bin/singularity" check "$example_rn"

# Exercise Ran-to-C generation, C FFI, and native C compilation on the builder.
demo=$work/ran-c-demo
CC="$static_cc" "$sdk/bin/singularity" build "$example_rn" \
  --c-source "$example_c" -o "$demo"
expected=$'C_OS: Ran generated C11 and called a native C function.\n42'
actual=$("$demo")
[[ $actual == "$expected" ]] || {
  printf 'Ran/C demo returned unexpected output: %s\n' "$actual" >&2
  exit 1
}

if [[ $# -gt 1 ]]; then
  echo "Usage: $0 [target-root]" >&2
  exit 2
fi
if [[ $# -eq 1 ]]; then
  target_root=$1
  [[ -d $target_root ]] || { echo "Target root does not exist: $target_root" >&2; exit 1; }
  install -d "$target_root/opt" "$target_root/usr/bin" \
    "$target_root/usr/share/licenses/c-os-ran" "$target_root/usr/share/doc/c-os"
  rm -rf "$target_root/opt/ran-sdk"
  cp -a "$sdk" "$target_root/opt/ran-sdk"
  ln -snf /opt/ran-sdk/bin/singularity "$target_root/usr/bin/singularity"
  install -m 0644 "$source_tree/LICENSE" "$target_root/usr/share/licenses/c-os-ran/LICENSE"
  install -m 0644 "$lock" "$target_root/usr/share/doc/c-os/ran.lock"
fi

printf 'Prepared and verified Ran %s SDK%s.\n' "$RANLANG_VERSION" "${1:+ for $1}"
