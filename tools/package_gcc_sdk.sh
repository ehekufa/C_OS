#!/usr/bin/env bash
# Verify and publish the optional, relocatable x86_64 C_OS GCC SDK archive.
set -Eeuo pipefail

if [[ $# -ne 2 ]]; then
  echo "Usage: $0 <buildroot-output-dir> <artifact-dir>" >&2
  exit 2
fi

br_out=$(cd -- "$1" && pwd -P)
artifact_dir=$(mkdir -p "$2" && cd -- "$2" && pwd -P)
prefix=cos-gcc-x86_64
triplet=x86_64-buildroot-linux-gnu
abi_id=${C_OS_ABI_ID:-}
[[ $abi_id =~ ^x86_64-glibc-[0-9]+[.][0-9]+$ ]] || {
  echo "C_OS_ABI_ID must be set to the ABI selected by the Buildroot build" >&2
  exit 1
}
source_archive=$br_out/images/$prefix.tar.gz
artifact=$artifact_dir/$prefix.tar.gz

[[ -s $source_archive ]] || { echo "Missing Buildroot SDK archive: $source_archive" >&2; exit 1; }
command -v tar >/dev/null 2>&1 || { echo "tar is required to verify the GCC SDK" >&2; exit 127; }

check_dir=$(mktemp -d "$artifact_dir/.gcc-sdk-check.XXXXXX")
trap 'rm -rf "$check_dir"' EXIT HUP INT TERM

tar -tzf "$source_archive" > "$check_dir/files.list"
grep -Fqx "$prefix/relocate-sdk.sh" "$check_dir/files.list" || {
  echo "SDK archive has no relocation helper" >&2
  exit 1
}
grep -Fqx "$prefix/bin/$triplet-gcc" "$check_dir/files.list" || {
  echo "SDK archive has no $triplet-gcc compiler" >&2
  exit 1
}
grep -Fqx "$prefix/share/c-os/abi" "$check_dir/files.list" || {
  echo "SDK archive has no C_OS ABI metadata" >&2
  exit 1
}
archive_abi=$(tar -xOzf "$source_archive" "$prefix/share/c-os/abi")
[[ $archive_abi == "$abi_id" ]] || {
  echo "SDK ABI mismatch: expected $abi_id, archive contains $archive_abi" >&2
  exit 1
}

tar -xzf "$source_archive" -C "$check_dir"
sdk=$check_dir/$prefix
[[ -d $sdk/$triplet/sysroot/usr/include ]] || {
  echo "SDK archive has no C_OS target sysroot headers" >&2
  exit 1
}
"$sdk/relocate-sdk.sh" "$sdk"
"$sdk/bin/$triplet-gcc" --version

cat > "$check_dir/hello.c" <<'EOF'
#include <stdint.h>
#include <stdio.h>
int main(void) { puts("C_OS GCC SDK: C11 compile passed"); return 0; }
EOF
"$sdk/bin/$triplet-gcc" -std=c11 -Wall -Wextra -Werror -c \
  "$check_dir/hello.c" -o "$check_dir/hello.o"
[[ -s $check_dir/hello.o ]] || { echo "GCC did not produce an object file" >&2; exit 1; }

install -m 0644 "$source_archive" "$artifact"
rm -f "$artifact.sig"
sha256sum "$artifact" > "$artifact.sha256"
printf 'Prepared GCC package: %s (%s bytes)\n' "$artifact" "$(stat -c '%s' "$artifact")"
cat "$artifact.sha256"
