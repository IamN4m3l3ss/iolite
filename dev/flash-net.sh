#!/usr/bin/env bash
# Flash BOOT or RECOVERY over the USB network while the phone runs the d2s
# flasher recovery (Samsung 4.14 kernel + busybox). Usage:
#   flash-net.sh boot out/boot-d2s.img [--reboot]
set -euo pipefail
D=$(cd "$(dirname "$0")" && pwd)
RSH="python3 -I $D/rsh.py"
PARTNAME=${1:?boot|recovery}; IMG=${2:?image}; REBOOT=${3:-}
case "$PARTNAME" in recovery) DEV=sda15 ;; boot) DEV=sda14 ;; *) echo "only boot or recovery"; exit 1 ;; esac
[[ -f "$IMG" ]] || { echo "no such image: $IMG"; exit 1; }

r() { $RSH "$1"; }
T0=$(date +%s.%N)
ts() { LC_ALL=C printf '[%5.1fs] ' "$(echo "$(date +%s.%N) - $T0" | bc)" || true; }

KVER=$(r 'uname -r' | tr -d '\r' | tail -n1)
[[ "$KVER" == 4.14.* ]] || { echo "refusing: phone runs '$KVER', not the 4.14 flasher recovery"; exit 1; }
TARGET=$(r "readlink /dev/block/by-name/$PARTNAME" | tr -d '\r' | tail -n1)
[[ "$TARGET" == "/dev/$DEV" ]] || { echo "refusing: $PARTNAME -> '$TARGET' (expected /dev/$DEV)"; exit 1; }
PART=$(( $(r "cat /sys/class/block/$DEV/size" | tr -d '\r' | tail -n1) * 512 ))
SZ=$(stat -c %s "$IMG")
(( SZ <= PART && PART % 65536 == 0 )) || { echo "size check failed: $SZ vs $PART"; exit 1; }
SHA=$(sha256sum "$IMG" | cut -d' ' -f1)

if [[ "$(r 'command -v iolite-flash' | tr -d '\r' | tail -n1)" == */iolite-flash ]]; then
	# flasher with on-panel progress bar
	ts; echo "sending $IMG ($SZ bytes) ..."
	r "rm -f /tmp/flash.img /tmp/recv.rc; setsid sh -c 'iolite-flash recv 9000 $SZ /tmp/flash.img; echo \$? > /tmp/recv.rc' </dev/null >/tmp/recv.log 2>&1 & sleep 1" >/dev/null
	sleep 1
	if command -v pv >/dev/null; then pv -s "$SZ" "$IMG"; else cat "$IMG"; fi | socat -u STDIN TCP:172.16.42.1:9000
	# wait for this recv to finish (not pidof: the screen daemon is iolite-flash too)
	for _ in $(seq 1 60); do [[ -n "$(r 'cat /tmp/recv.rc 2>/dev/null' | tr -dc 0-9)" ]] && break; sleep 0.5; done
	r "iolite-flash msg VERIFYING 100" >/dev/null
	GOT=$(r "sha256sum /tmp/flash.img" | tr -d '\r' | tail -n1 | cut -d' ' -f1)
	[[ "$GOT" == "$SHA" ]] || { r "iolite-flash msg 'TRANSFER CORRUPTED' 0 fail" >/dev/null; echo "transfer corrupted: $GOT"; exit 1; }
	ts; echo "writing to $PARTNAME (/dev/$DEV) ..."
	r "iolite-flash write /tmp/flash.img /dev/$DEV $PARTNAME && echo WRITE_OK" | grep -q WRITE_OK || { echo "write FAILED"; exit 1; }
	r "iolite-flash msg 'VERIFYING $PARTNAME' 100" >/dev/null
	BACK=$(r "head -c $SZ /dev/$DEV | sha256sum" | tr -d '\r' | tail -n1 | cut -d' ' -f1)
	[[ "$BACK" == "$SHA" ]] || { r "iolite-flash msg 'READBACK MISMATCH' 0 fail" >/dev/null; echo "READ-BACK MISMATCH: $BACK"; exit 1; }
	r "iolite-flash msg '$PARTNAME OK' 100 ok" >/dev/null
else
	ts; echo "sending $IMG ($SZ bytes) ..."
	r 'rm -f /tmp/flash.img; setsid sh -c "nc -l -p 9000 > /tmp/flash.img" </dev/null >/dev/null 2>&1 & sleep 1' >/dev/null
	sleep 1
	socat -u "FILE:$IMG" TCP:172.16.42.1:9000
	sleep 1
	GOT=$(r "sha256sum /tmp/flash.img" | tr -d '\r' | tail -n1 | cut -d' ' -f1)
	[[ "$GOT" == "$SHA" ]] || { echo "transfer corrupted: $GOT"; exit 1; }

	ts; echo "writing to $PARTNAME (/dev/$DEV) ..."
	r "dd if=/dev/zero of=/dev/$DEV bs=65536 count=$((PART/65536)) 2>/dev/null && dd if=/tmp/flash.img of=/dev/$DEV bs=1M conv=fsync 2>/dev/null && sync && echo WRITE_OK" | grep -q WRITE_OK || { echo "write FAILED"; exit 1; }
	BACK=$(r "head -c $SZ /dev/$DEV | sha256sum" | tr -d '\r' | tail -n1 | cut -d' ' -f1)
	[[ "$BACK" == "$SHA" ]] || { echo "READ-BACK MISMATCH: $BACK"; exit 1; }
fi
r 'rm -f /tmp/flash.img' >/dev/null
r "echo 700 > /sys/class/timed_output/vibrator/enable" >/dev/null || true
ts; echo "$PARTNAME written and verified: $SHA"
if [[ "$REBOOT" == "--reboot" ]]; then r "command -v iolite-flash >/dev/null && iolite-flash msg REBOOTING 100 ok" >/dev/null || true; r 'sync; setsid sh -c "sleep 1; reboot -f" </dev/null >/dev/null 2>&1 & sleep 1' >/dev/null || true; ts; echo "rebooting"
	for _ in $(seq 1 120); do ping -c1 -W1 172.16.42.1 >/dev/null 2>&1 || break; done; ts; echo "phone left the usb link"; fi
