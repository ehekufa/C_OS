#!/usr/bin/env bash
# Exercise the RSA/SHA-256 detached-signature commands used by releases.
set -Eeuo pipefail

command -v openssl >/dev/null 2>&1 || { echo "openssl is required for signature tests" >&2; exit 127; }
tmpdir=$(mktemp -d)
trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM

openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 -out "$tmpdir/private.pem" 2>/dev/null
openssl pkey -in "$tmpdir/private.pem" -pubout -out "$tmpdir/public.pem"
printf 'C_OS signed release verification test\n' > "$tmpdir/package.tar.gz"
openssl dgst -sha256 -sign "$tmpdir/private.pem" \
  -out "$tmpdir/package.tar.gz.sig" "$tmpdir/package.tar.gz"
openssl dgst -sha256 -verify "$tmpdir/public.pem" \
  -signature "$tmpdir/package.tar.gz.sig" "$tmpdir/package.tar.gz" >/dev/null

printf 'tampered\n' >> "$tmpdir/package.tar.gz"
if openssl dgst -sha256 -verify "$tmpdir/public.pem" \
  -signature "$tmpdir/package.tar.gz.sig" "$tmpdir/package.tar.gz" >/dev/null 2>&1; then
  echo "signature verification accepted a modified package" >&2
  exit 1
fi

echo "C_OS RSA/SHA-256 signature and tamper checks passed."
