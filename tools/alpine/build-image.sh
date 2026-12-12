#!/bin/sh
set -eu

ROOT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
ALPINE_VERSION=${ALPINE_VERSION:-3.25}
ALPINE_BRANCH=${ALPINE_BRANCH:-${ALPINE_VERSION}-stable}
ISO_MAX_BYTES=${ISO_MAX_BYTES:-300000000}
C_OS_KERNEL_JOBS=${C_OS_KERNEL_JOBS:-2}
case "$C_OS_KERNEL_JOBS" in
    ''|*[!0-9]*|0)
        echo "error: C_OS_KERNEL_JOBS must be a positive integer" >&2
        exit 2
        ;;
esac
BUILD_ROOT=${C_OS_ALPINE_BUILD_ROOT:-$ROOT_DIR/build/alpine-c-os-$ALPINE_VERSION}
export ALPINE_VERSION
APORTS_DIR=$BUILD_ROOT/aports
OUT_DIR=$BUILD_ROOT/out
WORK_DIR=$BUILD_ROOT/work
ISO=$OUT_DIR/c_os-alpine.iso

if [ "${C_OS_ALPINE_IN_CONTAINER:-0}" != 1 ]; then
    if [ -f /etc/alpine-release ] && command -v apk >/dev/null 2>&1; then
        C_OS_ALPINE_IN_CONTAINER=1
        export C_OS_ALPINE_IN_CONTAINER
    elif command -v docker >/dev/null 2>&1; then
        exec docker run --rm \
            --volume "$ROOT_DIR:/work" \
            --workdir /work \
            --env "ALPINE_VERSION=$ALPINE_VERSION" \
            --env "ALPINE_BRANCH=$ALPINE_BRANCH" \
            --env "ISO_MAX_BYTES=$ISO_MAX_BYTES" \
            --env "C_OS_KERNEL_JOBS=$C_OS_KERNEL_JOBS" \
            --env "C_OS_ALPINE_BUILD_ROOT=/work/build/alpine-c-os-$ALPINE_VERSION" \
            "alpine:$ALPINE_VERSION" \
            /bin/sh -ec 'C_OS_ALPINE_IN_CONTAINER=1 /work/tools/alpine/build-image.sh'
    else
        echo "error: build on Alpine Linux or install Docker; make alpine-iso uses Alpine $ALPINE_VERSION as the build environment" >&2
        exit 1
    fi
fi

if [ "$(id -u)" -ne 0 ]; then
    echo "error: Alpine build dependencies need root privileges; use Docker or run this script as root on Alpine" >&2
    exit 1
fi

mkdir -p "$BUILD_ROOT" "$OUT_DIR" "$WORK_DIR"
repo_base="https://dl-cdn.alpinelinux.org/alpine/v$ALPINE_VERSION"
APK_REPOSITORIES=$BUILD_ROOT/build-repositories
printf '%s\n' "$repo_base/main" "$repo_base/community" > "$APK_REPOSITORIES"

# This preflight checks the selected binary mirrors (not just the aports
# branch) before installing tools or attempting the image build.
apk --repositories-file "$APK_REPOSITORIES" update
apk --repositories-file "$APK_REPOSITORIES" add --no-cache \
    alpine-conf alpine-sdk apk-tools ccache git python3 \
    fakeroot grub-efi mtools mkinitfs squashfs-tools xorriso

# Resolve the packages exposed by App Center against the real selected
# repositories without installing the large desktop/video/GPU catalog.
apk --repositories-file "$APK_REPOSITORIES" add --simulate --no-progress \
    firefox falkon netsurf thunderbird aerc obs-studio \
    dino nheko mumble weechat profanity irssi mpv wf-recorder \
    mesa-dri-gallium mesa-egl mesa-gl mesa-gles mesa-gbm \
    mesa-vulkan-swrast mesa-vulkan-ati mesa-vulkan-intel \
    mesa-vulkan-nouveau mesa-vulkan-virtio vulkan-loader vulkan-tools \
    linux-firmware-amdgpu linux-firmware-intel linux-firmware-nvidia \
    linux-firmware-realtek linux-firmware-brcm \
    linux-firmware-ath10k linux-firmware-ath11k linux-firmware-ath12k \
    linux-firmware-mediatek iw wpa_supplicant

HOME=$BUILD_ROOT/home
export HOME
mkdir -p "$HOME/.abuild" "$HOME/.ccache"
ccache --set-config=max_size=2G
ccache --set-config=compression=true

if [ ! -d "$APORTS_DIR/.git" ]; then
    git clone --depth 1 --branch "$ALPINE_BRANCH" \
        https://github.com/alpinelinux/aports.git "$APORTS_DIR"
else
    git -C "$APORTS_DIR" fetch --depth 1 origin "$ALPINE_BRANCH"
    git -C "$APORTS_DIR" checkout -B "$ALPINE_BRANCH" FETCH_HEAD
fi

install -m 0644 "$ROOT_DIR/tools/alpine/mkimg.zz_c_os.sh" \
    "$APORTS_DIR/scripts/mkimg.zz_c_os.sh"

# apk-tools 3 maps --no-chown to --usermode and rejects it as root. The
# container build owns APKROOT, so let apk create a normal root-owned database.
mkimage_script=$APORTS_DIR/scripts/mkimage.sh
mkimage_initdb='apk --arch "$ARCH" --root "$APKROOT" add --initdb --no-chown'
if [ "$(grep -F -c "$mkimage_initdb" "$mkimage_script")" -ne 1 ]; then
    echo "error: expected mkimage.sh APKROOT initialization command was not found" >&2
    exit 1
fi
sed -i '/apk --arch "\$ARCH" --root "\$APKROOT" add --initdb/s/ --no-chown$//' \
    "$mkimage_script"

# update-kernel otherwise always appends linux-firmware, which pulls the full
# firmware catalog even when this profile explicitly requests linux-firmware-none.
update_kernel=/usr/sbin/update-kernel
update_kernel_firmware_line='PACKAGES="$PACKAGES linux-$FLAVOR linux-firmware"'
if [ "$(grep -F -c "$update_kernel_firmware_line" "$update_kernel")" -ne 1 ]; then
    echo "error: expected update-kernel firmware package line was not found" >&2
    exit 1
fi
sed -i 's@^PACKAGES=.* linux-firmware"$@PACKAGES="$PACKAGES linux-$FLAVOR"; case " $PACKAGES " in *" linux-firmware-none "*) ;; *) PACKAGES="$PACKAGES linux-firmware";; esac@' \
    "$update_kernel"

key_name=cos-builder@example.invalid
key_path=$(find "$HOME/.abuild" -maxdepth 1 -type f \
    -name "$key_name-*.rsa" -print | sort | tail -n 1)
if [ -z "$key_path" ]; then
    PACKAGER="C_OS image builder <$key_name>" SUDO= \
        abuild-keygen -a -n -q
    key_path=$(find "$HOME/.abuild" -maxdepth 1 -type f \
        -name "$key_name-*.rsa" -print | sort | tail -n 1)
fi
[ -n "$key_path" ] && [ -f "$key_path" ] || {
    echo "error: abuild-keygen did not create a key for $key_name" >&2
    exit 1
}
export PACKAGER="C_OS image builder <$key_name>"
export PACKAGER_PRIVKEY=$key_path
export PACKAGER_PUBKEY=$key_path.pub

# Alpine's stock LTS modloop contains thousands of unrelated modules and
# exceeds the complete ISO budget by itself. Build a compact package from
# Alpine's virt baseline, adding common Intel/AMD/Nouveau graphics, Ethernet,
# and Wi-Fi modules commonly needed by x86_64 desktop hardware.
kernel_aport_dir=$APORTS_DIR/main/linux-lts
python3 "$ROOT_DIR/tools/alpine/prepare-kernel-config.py" \
    --base "$kernel_aport_dir/virt.x86_64.config" \
    --reference "$kernel_aport_dir/lts.x86_64.config" \
    --output "$kernel_aport_dir/cos.x86_64.config"
(
    cd "$kernel_aport_dir"
    # Two jobs are a compromise: faster than serial builds while avoiding the
    # peak memory use that made objtool fail at the runner's default parallelism.
    JOBS="$C_OS_KERNEL_JOBS" FLAVOR=cos abuild -F checksum
    JOBS="$C_OS_KERNEL_JOBS" USE_CCACHE=1 FLAVOR=cos abuild -F -r
)
ccache --show-stats

kernel_apk=$(find "$HOME/packages" -type f \
    -name 'linux-cos-[0-9]*.apk' -print | sort | tail -n 1)
[ -n "$kernel_apk" ] && [ -f "$kernel_apk" ] || {
    echo "error: Alpine did not build the compact linux-cos package" >&2
    exit 1
}
kernel_repository=$BUILD_ROOT/cos-kernel-repository
mkdir -p "$kernel_repository"
rm -f "$kernel_repository"/*.apk "$kernel_repository"/APKINDEX.tar.gz
cp "$kernel_apk" "$kernel_repository/"
apk index \
    --description "C_OS compact Alpine kernel" \
    --index "$kernel_repository/APKINDEX.tar.gz" \
    --output "$kernel_repository/APKINDEX.tar.gz" \
    "$kernel_repository"/*.apk
abuild-sign "$kernel_repository/APKINDEX.tar.gz"

(
    cd "$ROOT_DIR"
    "$APORTS_DIR/scripts/mkimage.sh" \
        --arch x86_64 \
        --profile c_os \
        --tag "$ALPINE_VERSION" \
        --outdir "$OUT_DIR" \
        --workdir "$WORK_DIR" \
        --repository "file://$kernel_repository" \
        --repository "$repo_base/main" \
        --repository "$repo_base/community"
)

[ -s "$ISO" ] || {
    echo "error: mkimage did not create $ISO" >&2
    exit 1
}
size=$(wc -c < "$ISO" | tr -d ' ')
if [ "$size" -gt "$ISO_MAX_BYTES" ]; then
    printf 'error: Alpine ISO is %s bytes; limit is %s bytes (%s MB).\n' \
        "$size" "$ISO_MAX_BYTES" "$((ISO_MAX_BYTES / 1000000))" >&2
    exit 1
fi
printf 'Built %s (%s bytes; limit %s bytes).\n' "$ISO" "$size" "$ISO_MAX_BYTES"
