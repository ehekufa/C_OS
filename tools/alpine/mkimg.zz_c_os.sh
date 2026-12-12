# Custom Alpine mkimage profile for the C_OS live system.
profile_c_os() {
	profile_base
	# The builder creates this compact flavor from Alpine's virt config plus
	# common desktop GPU and network drivers.
	kernel_flavors="cos"
	title="C_OS Linux"
	desc="Alpine Linux x86_64 with a Wayland/Sway desktop and C_OS launch tools."
	profile_abbrev="cos"
	image_name="c_os-alpine"
	output_filename="c_os-alpine.iso"
	image_ext="iso"
	output_format="iso"
	arch="x86_64"
	hostname="c-os"
	apkovl="tools/alpine/genapkovl-cos.sh"
	kernel_addons=
	# Mirror kernel boot messages to serial for headless diagnostics. Keep tty0
	# last so a normal screen remains the primary console on real hardware.
	kernel_cmdline="console=ttyS0,115200n8 console=tty0 loglevel=7"

	# Keep the boot repository compact: no office suites, browsers, OBS,
	# optional Vulkan ICDs, or the full linux-firmware bundle. Mesa's Gallium
	# stack includes llvmpipe; Vulkan hardware ICDs and device firmware are
	# available from the App Center after boot.
	apks="
		alpine-base alpine-conf ca-certificates
		dhcpcd dhcpcd-openrc network-extras
		dbus dbus-openrc doas dialog
		foot wofi waybar xwayland
		mesa-dri-gallium mesa-egl mesa-gl mesa-gles mesa-gbm
		mesa-vulkan-swrast vulkan-loader
		seatd seatd-openrc sway swaybg swayidle swaylock
	"
}

# The upstream kernel section pulls in the linux-firmware meta-package, which
# contains firmware for many unrelated devices and defeats the 300 MB ISO
# budget. linux-firmware-none satisfies linux-firmware-any; device-specific
# firmware can be installed later from the App Center.
section_kernels() {
	local _f _a _pkgs _id
	for _f in $kernel_flavors; do
		_pkgs="linux-$_f linux-firmware-none wireless-regdb $modloop_addons"
		for _a in $kernel_addons; do
			_pkgs="$_pkgs $_a-$_f"
		done
		_id=$( (printf '%s\n' "$initfs_features::$_hostkeys"; \
			apk fetch --root "$APKROOT" --simulate alpine-base $_pkgs | sort) | checksum)
		build_section kernel "$ARCH" "$_f" "$_id" $_pkgs
	done
}
