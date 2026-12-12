#!/bin/sh
# Alpine mkimage apkovl generator for the C_OS live system.
set -eu

HOSTNAME=${1:?usage: genapkovl-cos.sh hostname}
ALPINE_VERSION=${ALPINE_VERSION:-3.25}
SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPO_ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

rc_add() {
    mkdir -p "$tmp/etc/runlevels/$2"
    ln -sf "/etc/init.d/$1" "$tmp/etc/runlevels/$2/$1"
}

mkdir -p \
    "$tmp/etc/apk" \
    "$tmp/etc/network" \
    "$tmp/etc/sway" \
    "$tmp/etc/init.d" \
    "$tmp/etc/runlevels" \
    "$tmp/root" \
    "$tmp/usr/local/bin" \
    "$tmp/usr/share/applications"

printf '%s\n' "$HOSTNAME" > "$tmp/etc/hostname"
printf '%s\n' \
    "https://dl-cdn.alpinelinux.org/alpine/v${ALPINE_VERSION}/main" \
    "https://dl-cdn.alpinelinux.org/alpine/v${ALPINE_VERSION}/community" \
    > "$tmp/etc/apk/repositories"
printf '%s\n' alpine-base > "$tmp/etc/apk/world"
if [ -n "${PACKAGER_PUBKEY:-}" ] && [ -f "$PACKAGER_PUBKEY" ]; then
    mkdir -p "$tmp/etc/apk/keys"
    install -m 0644 "$PACKAGER_PUBKEY" \
        "$tmp/etc/apk/keys/$(basename "$PACKAGER_PUBKEY")"
fi

cat > "$tmp/etc/network/interfaces" <<'EOF'
auto lo
iface lo inet loopback

auto eth0
iface eth0 inet dhcp
EOF

cat > "$tmp/root/.profile" <<'EOF'
# The live image starts at the Alpine root console. The launcher can create a
# separate password-protected desktop user before starting Sway.
if [ -n "${PS1:-}" ] && [ -t 0 ] && [ "$(id -u)" -eq 0 ]; then
    /usr/local/bin/c-os-launcher
fi
EOF
chmod 0644 "$tmp/root/.profile"

cat > "$tmp/etc/sway/config" <<'EOF'
set $mod Mod4
font monospace 10
# c-os-launcher sets WLR_NO_HARDWARE_CURSORS before starting Sway.

bindsym $mod+Return exec foot
bindsym $mod+d exec wofi --show drun
bindsym $mod+Shift+a exec foot -e c-os-app-center
bindsym $mod+Shift+c exec foot -e c-os-launcher
bindsym $mod+Shift+q kill
bindsym $mod+Shift+e exec swaymsg exit

exec_always waybar
exec_always dbus-update-activation-environment --all
EOF

install -m 0755 "$REPO_ROOT/tools/alpine/c-os-launcher" \
    "$tmp/usr/local/bin/c-os-launcher"
install -m 0755 "$REPO_ROOT/tools/alpine/c-os-app-center" \
    "$tmp/usr/local/bin/c-os-app-center"

cat > "$tmp/usr/share/applications/c-os-launcher.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=C_OS Launcher
Comment=Start the Sway desktop, configure networking, or install Alpine
Exec=foot -e c-os-launcher
Icon=preferences-system
Terminal=false
Categories=System;Settings;
EOF

cat > "$tmp/usr/share/applications/c-os-app-center.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=C_OS App Center
Comment=Install applications and GPU support from Alpine repositories
Exec=foot -e c-os-app-center
Icon=system-software-install
Terminal=false
Categories=System;Settings;
EOF

# Emit a machine-readable DHCP result on serial when a serial console is
# present. The QEMU smoke test uses this to verify the live network stack.
cat > "$tmp/etc/init.d/c-os-network-status" <<'EOF'
#!/sbin/openrc-run
description="Report C_OS guest IPv4 status"

depend() {
    after networking
}

start() {
    local addresses attempts
    attempts=0
    addresses=
    while [ "$attempts" -lt 8 ]; do
        addresses=$(ip -o -4 addr show scope global 2>/dev/null | \
            awk '{printf "%s=%s ", $2, $4}' || true)
        [ -n "$addresses" ] && break
        attempts=$((attempts + 1))
        sleep 1
    done

    if [ -n "$addresses" ]; then
        status="C_OS_NETWORK_IPV4=$addresses"
    else
        status="C_OS_NETWORK_NO_IPV4"
    fi
    if [ -c /dev/ttyS0 ]; then
        printf '%s\n' "$status" > /dev/ttyS0
    fi
    ebegin "$status"
    eend 0
}
EOF
chmod 0755 "$tmp/etc/init.d/c-os-network-status"

cat > "$tmp/etc/doas.conf" <<'EOF'
permit persist :wheel
EOF
chmod 0600 "$tmp/etc/doas.conf"

# Match Alpine's standard live-boot service setup and bring up wired DHCP as
# soon as the base system reaches its default runlevel.
for service in devfs dmesg mdev hwdrivers modloop; do
    rc_add "$service" sysinit
done
for service in hwclock modules sysctl hostname bootmisc syslog; do
    rc_add "$service" boot
done
rc_add networking default
rc_add c-os-network-status default
for service in mount-ro killprocs savecache; do
    rc_add "$service" shutdown
done

# mkimage runs this generator from its staging directory and expects the
# archive to be written there as <hostname>.apkovl.tar.gz.
tar -czf "$HOSTNAME.apkovl.tar.gz" -C "$tmp" .
