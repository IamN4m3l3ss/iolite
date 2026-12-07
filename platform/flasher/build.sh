#!/usr/bin/env bash
# Flasher recovery: Samsung stock 4.14 kernel (from the BOOT backup) + busybox init.
set -euo pipefail
REPO=$(cd "$(dirname "$(readlink -f "$0")")/../.." && pwd)
. "$REPO/dev/env.sh"
P=$REPO/platform
BIN=$OUT/bin
mkdir -p "$OUT" "$BIN"
sh -n "$P/flasher/init"
sed -e "s#@BB@#$BB#" -e "s#@INIT@#$P/flasher/init#" "$P/boot/initramfs/initramfs.list.in" \
	| sed 's#^dir /mnt 0755 0 0#dir /mnt 0755 0 0\ndir /config 0755 0 0#' > "$OUT/recovery-initramfs.list"
export IOLITE_BUILD=$(date '+%Y-%m-%d %H:%M')
export IOLITE_KREL=$(strings "$STOCK/stock-boot/kernel" | sed -n 's/^Linux version \([^ ]*\).*/\1/p' | head -n1)
python3 -I "$P/boot/splash/make-splash.py" "$OUT/splash" >/dev/null
aarch64-linux-gnu-gcc -static -O2 -Wall -o "$BIN/fbsplash" "$P/boot/fbsplash/fbsplash.c"
echo "file /bin/fbsplash $BIN/fbsplash 0755 0 0" >> "$OUT/recovery-initramfs.list"
aarch64-linux-gnu-gcc -static -O2 -Wall -o "$BIN/fbgrab" "$P/tools/fbview/fbgrab.c"
aarch64-linux-gnu-gcc -static -O2 -Wall -o "$BIN/iolite-flash" "$P/flasher/iolite-flash/iolite-flash.c"
echo "file /bin/fbgrab $BIN/fbgrab 0755 0 0" >> "$OUT/recovery-initramfs.list"
echo "file /bin/iolite-flash $BIN/iolite-flash 0755 0 0" >> "$OUT/recovery-initramfs.list"
echo "file /splash.bgra.gz $OUT/splash/recovery.bgra.gz 0644 0 0" >> "$OUT/recovery-initramfs.list"
aarch64-linux-gnu-gcc -static -O2 -Wall -Wno-unused-function -o "$BIN/iolite-menu" "$P/boot/menu/iolite-menu.c" -lm
echo "file /bin/iolite-menu $BIN/iolite-menu 0755 0 0" >> "$OUT/recovery-initramfs.list"
echo "dir /fonts 0755 0 0" >> "$OUT/recovery-initramfs.list"
for f in DejaVuSans.ttf DejaVuSans-Bold.ttf; do
	echo "file /fonts/$f /usr/share/fonts/TTF/$f 0644 0 0" >> "$OUT/recovery-initramfs.list"
done
"$KOUT/usr/gen_init_cpio" "$OUT/recovery-initramfs.list" | gzip -9 > "$OUT/recovery-initramfs.cpio.gz"
mkbootimg --header_version 1 --os_version 14.0.0 --os_patch_level 2024-02 \
	--kernel "$STOCK/stock-boot/kernel" --ramdisk "$OUT/recovery-initramfs.cpio.gz" \
	--recovery_dtbo "$STOCK/stock-recovery/recovery_dtbo" --pagesize 2048 --base 0 \
	--kernel_offset 0x10008000 --ramdisk_offset 0x11000000 --second_offset 0 \
	--tags_offset 0x10000100 --cmdline ' androidboot.super_partition=system' \
	-o "$OUT/flasher-recovery.img"
sha256sum "$OUT/flasher-recovery.img"
