#!/usr/bin/env bash
# Build the Arch Linux ARM root image served to the phone over NBD.
# Runs entirely as the normal user: fakeroot keeps root ownership in the image.
set -euo pipefail
REPO=$(cd "$(dirname "$(readlink -f "$0")")/../.." && pwd)
. "$REPO/dev/env.sh"
TARBALL=$DL/alarm/ArchLinuxARM-aarch64-latest.tar.gz
OVERLAY=$REPO/system/rootfs/overlay
[[ -x "$OUT/overlay/usr/local/bin/iolite-ui" ]] || { echo "run platform/boot/build.sh first (builds the overlay binaries)"; exit 1; }
WORK=${WORK:-$HOME/note10-rootfs}
IMG=$WORK/arch-d2s.img
STAGE=${STAGE:-/var/tmp/d2s-rootfs-stage}
PUBKEY=${PUBKEY:-$HOME/.ssh/id_ed25519.pub}

[[ -e "$IMG" ]] && { echo "$IMG exists; remove it first to rebuild"; exit 1; }
mkdir -p "$WORK"
rm -rf "$STAGE"; mkdir -p "$STAGE"

fakeroot -- bash -euo pipefail -c '
STAGE="$1"; TARBALL="$2"; IMG="$3"; PUBKEY="$4"; OVERLAY="$5"; GEN="$6"
bsdtar -xpf "$TARBALL" -C "$STAGE"

echo d2s > "$STAGE/etc/hostname"
# alarm may set panel brightness (udev 70-iolite-backlight.rules gives video g+w)
sed -i -E 's/^(video:[^:]*:[0-9]+:)(.*)$/\1\2,alarm/; s/^(video:[^:]*:[0-9]+:),alarm$/\1alarm/' "$STAGE/etc/group"

# Serial login on the USB ACM gadget (PC: /dev/ttyACM0)
ln -sf /usr/lib/systemd/system/serial-getty@.service \
	"$STAGE/etc/systemd/system/getty.target.wants/serial-getty@ttyGS0.service"

# usb0 carries the NBD root: networkd must never touch it.
cat > "$STAGE/etc/systemd/network/00-usb0.network" <<EOF
[Match]
Name=usb0

[Link]
Unmanaged=yes
EOF

# Root SSH with the PC key
install -d -m 700 "$STAGE/root/.ssh"
install -m 600 "$PUBKEY" "$STAGE/root/.ssh/authorized_keys"
# d2s files (iolite status screen, ...): copied as root inside fakeroot
cp -r --no-preserve=ownership "$OVERLAY/." "$GEN/." "$STAGE/"
mkdir -p "$STAGE/etc/systemd/system/multi-user.target.wants"
ln -sf /etc/systemd/system/iolite-screen.service "$STAGE/etc/systemd/system/multi-user.target.wants/iolite-screen.service"
ln -sf /etc/systemd/system/d2s-uplink.service "$STAGE/etc/systemd/system/multi-user.target.wants/d2s-uplink.service"
mkdir -p "$STAGE/etc/systemd/system/bluetooth.target.wants"
ln -sf /usr/lib/systemd/system/bluetooth.service "$STAGE/etc/systemd/system/bluetooth.target.wants/bluetooth.service"
ln -sf /usr/lib/systemd/system/bluetooth.service "$STAGE/etc/systemd/system/dbus-org.bluez.service"
ln -sf /usr/lib/systemd/system/iwd.service "$STAGE/etc/systemd/system/multi-user.target.wants/iwd.service"
ln -sf /usr/lib/systemd/system/NetworkManager.service "$STAGE/etc/systemd/system/multi-user.target.wants/NetworkManager.service"
ln -sf /usr/lib/systemd/system/NetworkManager.service "$STAGE/etc/systemd/system/dbus-org.freedesktop.NetworkManager.service"

# No fstab entries: root is mounted by the initramfs over NBD.
printf "# root is mounted by the d2s initramfs (UFS userdata, or /dev/nbd0 from the PC)\n" > "$STAGE/etc/fstab"

mke2fs -q -t ext4 -L arch-d2s -d "$STAGE" "$IMG" 32G
' _ "$STAGE" "$TARBALL" "$IMG" "$PUBKEY" "$OVERLAY" "$OUT/overlay"

rm -rf "$STAGE"
ls -lsh "$IMG"
