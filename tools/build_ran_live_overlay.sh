#!/usr/bin/env bash
# Build the pinned Ran SDK and a tiny C_OS/Raylib example for the live rootfs.
set -Eeuo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
profile=$root/profiles/cos-live
rootfs=$profile/airootfs
lock=$profile/ran-stack.lock
build_root=${RAN_BUILD_ROOT:-$root/build/ran-live}
source_tree=$build_root/ranlang
raylib_build=$build_root/raylib-build
staging=$build_root/staging

# This lock file is maintained with the profile; only its literal assignments
# are sourced here.
# shellcheck source=profiles/cos-live/ran-stack.lock
source "$lock"
[[ $RANLANG_COMMIT =~ ^[0-9a-f]{40}$ ]] || { echo "Invalid Ran commit pin" >&2; exit 1; }
[[ $RANLANG_VERSION == "1.0.1-alpha.1" ]] || { echo "Unexpected Ran version pin: $RANLANG_VERSION" >&2; exit 1; }
[[ $RAYLIB_VERSION == "5.5.0" ]] || { echo "Unexpected Raylib version pin: $RAYLIB_VERSION" >&2; exit 1; }

command -v curl >/dev/null || { echo "curl is required to fetch the pinned Ran source" >&2; exit 127; }
command -v cmake >/dev/null || { echo "cmake is required to build Raylib" >&2; exit 127; }
command -v cc >/dev/null || { echo "a C11 compiler is required to bootstrap Ran" >&2; exit 127; }

mkdir -p "$build_root" "$profile/airootfs"
rm -rf "$source_tree" "$raylib_build" "$staging"
mkdir -p "$source_tree" "$staging/opt" "$staging/usr"
archive=$build_root/ranlang-$RANLANG_COMMIT.tar.gz
curl --fail --location --retry 3 --silent --show-error \
  "$RANLANG_ARCHIVE_URL/$RANLANG_COMMIT" -o "$archive"
tar --extract --gzip --file "$archive" --directory "$source_tree" --strip-components=1 --no-same-owner

actual_version=$(<"$source_tree/RAN_VERSION")
[[ $actual_version == "$RANLANG_VERSION" ]] || {
  echo "Ran source version mismatch: expected $RANLANG_VERSION, got $actual_version" >&2
  exit 1
}
grep -Fqx "set(PROJECT_VERSION $RAYLIB_VERSION)" "$source_tree/third_party/raylib/src/CMakeLists.txt" || {
  echo "Vendored Raylib does not match the locked $RAYLIB_VERSION version" >&2
  exit 1
}

sdk=$staging/opt/ran-sdk
bash "$source_tree/tools/bootstrap-sdk.sh" "$sdk"
"$sdk/bin/singularity" --version

# Build a shared, X11-only OpenGL 2.1 library. No audio engine, desktop shell,
# compositor, Wayland stack, or C++ runtime is added to the live image.
cmake -S "$source_tree/third_party/raylib" -B "$raylib_build" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr \
  -DPLATFORM=Desktop \
  -DOPENGL_VERSION="$RAYLIB_OPENGL" \
  -DBUILD_EXAMPLES=OFF \
  -DBUILD_SHARED_LIBS=ON \
  -DCUSTOMIZE_BUILD=ON \
  -DSUPPORT_MODULE_RAUDIO=OFF \
  -DGLFW_BUILD_WAYLAND=OFF \
  -DGLFW_BUILD_X11=ON \
  -DUSE_EXTERNAL_GLFW=OFF
cmake --build "$raylib_build" --parallel "${JOBS:-$(nproc)}"
DESTDIR="$staging" cmake --install "$raylib_build" --prefix /usr

# Build a small, low-frame-rate Ran-controlled 2D demo against the same C API
# users can call with the installed SDK. The headless check exercises the Ran
# loop and C ABI without requiring an X server on the build runner.
demo_source=$profile/ran/cos_prism.rn
demo_adapter=$profile/ran/cos_prism.c
demo_binary=$build_root/ran-prism
"$sdk/bin/singularity" check "$demo_source"
"$sdk/bin/singularity" build "$demo_source" \
  --c-source "$demo_adapter" \
  --c-include "$staging/usr/include" \
  --link-search "$staging/usr/lib" \
  --link-lib raylib \
  -o "$demo_binary"
ld_library_path=$staging/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}
if LD_LIBRARY_PATH="$ld_library_path" ldd "$demo_binary" | grep -Fq 'not found'; then
  LD_LIBRARY_PATH="$ld_library_path" ldd "$demo_binary" >&2
  echo "The Ran/Raylib demo has unresolved shared libraries" >&2
  exit 1
fi
demo_output=$(C_OS_RAN_TEST=1 LD_LIBRARY_PATH="$ld_library_path" "$demo_binary")
[[ $demo_output == "C_OS Prism: Ran logic + C11/Raylib graphics" ]] || {
  printf 'Unexpected headless demo output: %s\n' "$demo_output" >&2
  exit 1
}

install -D -m 755 "$demo_binary" "$staging/usr/lib/c-os-live/ran-prism"
install -D -m 644 "$source_tree/LICENSE" "$staging/usr/share/licenses/ran/LICENSE"
install -D -m 644 "$source_tree/third_party/raylib/LICENSE" "$staging/usr/share/licenses/raylib/LICENSE"
install -D -m 644 "$lock" "$staging/usr/share/c-os-live/ran/STACK.lock"
install -D -m 644 "$demo_source" "$staging/usr/share/c-os-live/ran/cos_prism.rn"
install -D -m 644 "$demo_adapter" "$staging/usr/share/c-os-live/ran/cos_prism.c"
cat > "$staging/usr/share/c-os-live/ran/BUILD.txt" <<EOF
Ran: $RANLANG_VERSION
Ran commit: $RANLANG_COMMIT
Raylib: $RAYLIB_VERSION (shared, OpenGL $RAYLIB_OPENGL, X11, audio disabled)
Ran is compiled to C11; GCC is included for native C/Ran builds.
EOF

# Replace only generated Ran/Raylib overlay paths, keeping the tracked profile
# sources untouched and allowing make clean to remove the generated payload.
rm -rf \
  "$rootfs/opt/ran-sdk" \
  "$rootfs/usr/lib/c-os-live" \
  "$rootfs/usr/share/c-os-live/ran" \
  "$rootfs/usr/share/licenses/ran" \
  "$rootfs/usr/share/licenses/raylib" \
  "$rootfs/usr/lib/cmake/raylib" \
  "$rootfs/usr/lib/pkgconfig/raylib.pc"
rm -f \
  "$rootfs/usr/include/raylib.h" \
  "$rootfs/usr/include/rlgl.h" \
  "$rootfs/usr/include/raymath.h" \
  "$rootfs/usr/lib/libraylib.so" \
  "$rootfs/usr/lib/libraylib.so.$RAYLIB_VERSION" \
  "$rootfs/usr/lib/libraylib.so.550"
cp -a "$staging/." "$rootfs/"
printf 'Prepared live Ran %s + Raylib %s overlay.\n' "$RANLANG_VERSION" "$RAYLIB_VERSION"
