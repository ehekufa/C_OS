# Custom Alpine mkimage profile for the C_OS live system.
profile_c_os() {
	profile_base
	# Use Alpine's prebuilt virt kernel to keep the ISO build free of
	# per-run kernel compilation. This favors VM/virtio devices and software
	# rendering over bundled Wi-Fi and physical GPU modules.
	kernel_flavors="virt"
	title="C_OS Linux"
	desc="Alpine Linux x86_64 live desktop with a graphical KDE installer and C_OS tools."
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
	# stack includes llvmpipe; hardware acceleration requires a kernel with
	# matching physical-device drivers, which this virt flavor omits.
	# Keep the real ifupdown-ng/DHCP stack; network-extras pulls vlan, which
	# conflicts with Alpine's ifupdown-ng provider.
	apks="
		alpine-base alpine-conf ca-certificates
		dhcpcd ifupdown-ng iproute2-minimal
		dbus dbus-openrc doas dialog zenity
		foot wofi waybar xwayland
		mesa-dri-gallium mesa-egl mesa-gl mesa-gles mesa-gbm
		mesa-vulkan-swrast vulkan-loader
		seatd seatd-openrc sway swaybg swayidle swaylock
	"
}

# Avoid the full linux-firmware meta-package, which contains firmware for many
# unrelated devices and defeats the 300 MB ISO budget. linux-firmware-none
# satisfies linux-firmware-any; physical devices may also need a kernel flavor
# with a matching driver, not just a firmware package.
section_kernels() {
	local _f _a _pkgs _id
	for _f in $kernel_flavors; do
		_pkgs="linux-$_f linux-firmware-none $modloop_addons"
		for _a in $kernel_addons; do
			_pkgs="$_pkgs $_a-$_f"
		done
		# The generated boot-repository signing key changes between runs. Include
		# it in the kernel section key so initramfs always trusts the current index.
		_id=$( (printf '%s\n' "$initfs_features::$_hostkeys::$_abuild_pubkey"; \
			apk fetch --root "$APKROOT" --simulate alpine-base $_pkgs | sort) | checksum)
		build_section kernel "$ARCH" "$_f" "$_id" $_pkgs
	done
}
