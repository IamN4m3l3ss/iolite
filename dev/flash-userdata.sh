#!/usr/bin/env bash
# Put an Arch ext4 image on the phone's userdata partition (sda32) while the
# phone runs the d2s flasher (Samsung 4.14 kernel + busybox). The mainline
# kernel then roots from it (initramfs try_ufs), writes confined to userdata
# by ufshcd_core.d2s_rw_window. Usage:
#   flash-userdata.sh IMAGE [--reboot]
# IMAGE: ext4, ideally shrunk (resize2fs -M); grow it on the phone afterwards
# with `resize2fs /dev/sda32` (online).
set -euo pipefail
D=$(cd "$(dirname "$0")" && pwd)
RSH="python3 -I $D/rsh.py"
IMG=${1:?image}; REBOOT=${2:-}
DEV=sda32
# userdata on this phone, in 512-byte sectors (GPT; matches the kernel window)
UD_START=19300352 UD_SIZE=980344832
PORT=9200
[[ -f "$IMG" ]] || { echo "no such image: $IMG"; exit 1; }
r() { $RSH "$1"; }
T0=$(date +%s)
ts() { printf '[%4ds] ' $(( $(date +%s) - T0 )); }

SZ=$(stat -c %s "$IMG")
(( SZ % 4096 == 0 )) || { echo "image size not a multiple of 4096"; exit 1; }
(( SZ <= UD_SIZE * 512 )) || { echo "image bigger than userdata"; exit 1; }
r 'uname -r' | grep -q '^4\.14\.' || { echo "phone is not in the flasher"; exit 1; }
info=$(r "grep -x PARTNAME=userdata /sys/class/block/$DEV/uevent; cat /sys/class/block/$DEV/start /sys/class/block/$DEV/size" | tr -d '\r' | paste -sd' ')
[[ "$info" == "PARTNAME=userdata $UD_START $UD_SIZE" ]] || { echo "refusing: $DEV is [$info]"; exit 1; }

ts; echo "hashing $IMG ($((SZ >> 20)) MiB) ..."
SHA=$(sha256sum "$IMG" | cut -d' ' -f1)
msg() { r "command -v iolite-flash >/dev/null && iolite-flash msg '$1' ${2:--1} ${3:-}" >/dev/null 2>&1 || true; }

msg "USERDATA" 0
r "rm -f /tmp/ud.rc /tmp/ud.err; setsid sh -c 'nc -l -p $PORT | zcat | dd of=/dev/$DEV bs=1M conv=fsync 2>/tmp/ud.err; echo \$? > /tmp/ud.rc' </dev/null >/dev/null 2>&1 & sleep 1" >/dev/null
ts; echo "sending (gzip -1) ..."
PCT=$(mktemp)
( last=-1; while sleep 3; do p=$(tail -n1 "$PCT" 2>/dev/null | tr -dc 0-9); [[ -n "$p" && "$p" != "$last" ]] && { msg "USERDATA" "$p"; last=$p; }; [[ "$p" == 100 ]] && break; done ) &
PROG=$!
pv -n -i 2 -s "$SZ" "$IMG" 2>"$PCT" | gzip -1 | socat -u STDIN TCP:172.16.42.1:$PORT
kill $PROG 2>/dev/null || true; rm -f "$PCT"
for _ in $(seq 1 600); do [[ "$(r 'cat /tmp/ud.rc 2>/dev/null' | tr -dc 0-9)" != "" ]] && break; sleep 1; done
rc=$(r 'cat /tmp/ud.rc' | tr -dc 0-9)
[[ "$rc" == 0 ]] || { r 'cat /tmp/ud.err'; msg "USERDATA FAILED" 100 fail; echo "write FAILED (dd rc=$rc)"; exit 1; }
ts; echo "written, reading back ..."
msg "VERIFYING" 100
GOT=$(r "head -c $SZ /dev/$DEV | sha256sum" | tr -d '\r' | cut -d' ' -f1)
[[ "$GOT" == "$SHA" ]] || { msg "VERIFY FAILED" 100 fail; echo "readback mismatch: $GOT != $SHA"; exit 1; }
msg "USERDATA OK" 100 ok
ts; echo "userdata written and verified: $SHA"
if [[ "$REBOOT" == "--reboot" ]]; then
	msg "REBOOTING" 100 ok
	r 'sync; setsid sh -c "sleep 1; reboot -f" </dev/null >/dev/null 2>&1 & sleep 1' >/dev/null || true
	ts; echo "rebooting"
fi
