#!/usr/bin/env bash
# Compile the target UI with a host compiler and smoke-test its non-graphics path.
set -Eeuo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
source_file=$root/buildroot/package/cos-gui/cos-gui.c
compiler=${HOSTCC:-cc}
command -v "$compiler" >/dev/null 2>&1 || {
  echo "Host C compiler not found: $compiler" >&2
  exit 127
}

tmpdir=$(mktemp -d)
trap 'rm -rf "$tmpdir"' EXIT
"$compiler" -std=c11 -Os -Wall -Wextra -Werror \
  -o "$tmpdir/c-os-gui" "$source_file"
version=$("$tmpdir/c-os-gui" --version)
[[ $version == "C_OS Framebuffer Workspace 1.0" ]] || {
  echo "Unexpected C_OS GUI version output: $version" >&2
  exit 1
}
size_bytes=$(wc -c < "$tmpdir/c-os-gui")
(( size_bytes <= 5 * 1024 * 1024 )) || {
  echo "C_OS framebuffer UI binary exceeds the 5 MiB allowance: $size_bytes bytes" >&2
  exit 1
}
printf 'C_OS framebuffer UI host-build test passed (%s; %s bytes).\n' "$version" "$size_bytes"
