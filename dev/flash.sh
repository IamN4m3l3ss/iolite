#!/usr/bin/env bash
# Write an image to the BOOT or RECOVERY partition (nothing else), via
# adb + Magisk root, with read-back verification. Usage:
#   flash.sh recovery out/android-in-recovery.img
#   flash.sh boot out/recovery-d2s.img
#   flash.sh boot ../backups/n10bk/boot.img       # restore stock BOOT
set -euo pipefail
PARTNAME=${1:?boot|recovery}
IMG=${2:?image}
case "$PARTNAME" in
  recovery) DEV=sda15 ;;
  boot) DEV=sda14 ;;
  *) echo "only boot or recovery may be written"; exit 1 ;;
esac
[[ -f "$IMG" ]] || { echo "no such image: $IMG"; exit 1; }

MODEL=$(adb shell getprop ro.product.model | tr -d '\r')
[[ "$MODEL" == "SM-N975F" ]] || { echo "refusing: model is '$MODEL'"; exit 1; }
TARGET=$(adb shell su -c "readlink -f /dev/block/by-name/$PARTNAME" | tr -d '\r')
[[ "$TARGET" == "/dev/block/$DEV" ]] || { echo "refusing: $PARTNAME -> '$TARGET' (expected $DEV)"; exit 1; }

PART=$(( $(adb shell su -c "cat /sys/class/block/$DEV/size" | tr -d '\r') * 512 ))
SZ=$(stat -c %s "$IMG")
(( SZ <= PART )) || { echo "image $SZ > partition $PART"; exit 1; }
(( PART % 65536 == 0 )) || { echo "partition not 64K aligned"; exit 1; }

HOST_SHA=$(sha256sum "$IMG" | cut -d' ' -f1)
adb push "$IMG" /data/local/tmp/flash.img >/dev/null
PHONE_SHA=$(adb shell sha256sum /data/local/tmp/flash.img | cut -d' ' -f1 | tr -d '\r')
[[ "$HOST_SHA" == "$PHONE_SHA" ]] || { echo "push corrupted"; exit 1; }

echo "writing $SZ bytes to $PARTNAME ($DEV) ..."
# Zero-fill the whole partition first so no stale stock AVB footer remains
# for a test image; a stock restore rewrites the full-partition dump anyway.
# Run the writes from a script on the phone: "adb shell su -c 'a; b'" is
# split by the phone's shell, so only the first command would run as root.
cat > "${TMPDIR:-/tmp}/flash-recovery-phone.sh" <<PHONE
set -e
dd if=/dev/zero of=/dev/block/$DEV bs=65536 count=$((PART/65536))
dd if=/data/local/tmp/flash.img of=/dev/block/$DEV bs=1M conv=fsync
sync
PHONE
adb push "${TMPDIR:-/tmp}/flash-recovery-phone.sh" /data/local/tmp/flash-recovery-phone.sh >/dev/null
adb shell su -c 'sh /data/local/tmp/flash-recovery-phone.sh' || { echo "write FAILED"; exit 1; }

BACK_SHA=$(adb shell su -c "head -c $SZ /dev/block/$DEV | sha256sum" | cut -d' ' -f1 | tr -d '\r')
[[ "$BACK_SHA" == "$HOST_SHA" ]] || { echo "READ-BACK MISMATCH: $BACK_SHA"; exit 1; }
adb shell rm /data/local/tmp/flash.img
echo "$PARTNAME written and verified: $HOST_SHA"
