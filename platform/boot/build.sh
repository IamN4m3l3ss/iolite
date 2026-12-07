#!/usr/bin/env bash
# Build a d2s RECOVERY image: mainline kernel + DTB + initramfs, wrapped in
# uniLoader, packaged as an Android boot header v1 image matching stock
# recovery (incl. its recovery_dtbo). Nothing here touches the phone.
set -euo pipefail

REPO=$(cd "$(dirname "$(readlink -f "$0")")/../.." && pwd)
. "$REPO/dev/env.sh"
P=$REPO/platform
STOCKREC=$STOCK/stock-recovery
BIN=$OUT/bin
JOBS=$(nproc)
mkdir -p "$OUT" "$BIN" "$OUT/overlay/etc" "$OUT/overlay/usr/local/bin"

step() { printf '\n==> %s\n' "$*"; }

if [[ "${SKIP_KERNEL:-0}" != 1 ]]; then
	step "kernel Image + dtbs"
	K=(make -s -C "$KSRC" O="$KOUT" ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-)
	# the repo's config is the source of truth: take it when it changed
	if ! cmp -s "$P/kernel/config/d2s.config" "$KOUT/.config.repo" 2>/dev/null; then
		cp "$P/kernel/config/d2s.config" "$KOUT/.config"
		"${K[@]}" olddefconfig
		cp "$P/kernel/config/d2s.config" "$KOUT/.config.repo"
	fi
	"${K[@]}" -j"$JOBS" Image dtbs modules
	# optional drivers live on the rootfs, not in BOOT: dev/install-modules.sh
	rm -rf "$OUT/modules"
	"${K[@]}" INSTALL_MOD_PATH="$OUT/modules" INSTALL_MOD_STRIP=1 modules_install
fi
IMAGE=$KOUT/arch/arm64/boot/Image
DTB=$KOUT/arch/arm64/boot/dts/exynos/exynos9825-d2s.dtb

export IOLITE_BUILD=$(date '+%Y-%m-%d %H:%M')
export IOLITE_KREL=$(cat "$KOUT/include/config/kernel.release")
export IOLITE_LOADER=$(git -C "$UL" rev-parse --short=7 HEAD)
printf 'IOLITE_VERSION=%s\nIOLITE_BUILD="%s"\nIOLITE_KERNEL=%s\nIOLITE_LOADER=%s\n' \
	"$(cat "$REPO/VERSION")" "$IOLITE_BUILD" "$IOLITE_KREL" "$IOLITE_LOADER" > "$OUT/overlay/etc/iolite-release"

step "initramfs"
sh -n "$P/boot/initramfs/init"
sed -e "s#@BB@#$BB#" -e "s#@INIT@#$P/boot/initramfs/init#" "$P/boot/initramfs/initramfs.list.in" > "$OUT/initramfs.list"
python3 -I "$P/boot/splash/make-splash.py" "$OUT/splash" >/dev/null
aarch64-linux-gnu-gcc -static -O2 -Wall -o "$BIN/fbsplash" "$P/boot/fbsplash/fbsplash.c"
echo "file /bin/fbsplash $BIN/fbsplash 0755 0 0" >> "$OUT/initramfs.list"
echo "file /wait.bgra.gz $OUT/splash/wait.bgra.gz 0644 0 0" >> "$OUT/initramfs.list"
# boot menu (iolite-menu) + btrfs snapshot helper + their fonts
aarch64-linux-gnu-gcc -static -O2 -Wall -Wno-unused-function -o "$BIN/iolite-menu" "$P/boot/menu/iolite-menu.c" -lm
aarch64-linux-gnu-gcc -static -O2 -Wall -o "$BIN/iolite-btrfs" "$P/boot/iolite-btrfs/iolite-btrfs.c"
echo "file /bin/iolite-menu $BIN/iolite-menu 0755 0 0" >> "$OUT/initramfs.list"
echo "file /bin/iolite-btrfs $BIN/iolite-btrfs 0755 0 0" >> "$OUT/initramfs.list"
aarch64-linux-gnu-gcc -static -O2 -Wall -o "$BIN/fbgrab" "$P/tools/fbview/fbgrab.c"
echo "file /bin/fbgrab $BIN/fbgrab 0755 0 0" >> "$OUT/initramfs.list"
echo "file /etc/iolite-version $REPO/VERSION 0644 0 0" >> "$OUT/initramfs.list"
echo "dir /fonts 0755 0 0" >> "$OUT/initramfs.list"
for f in DejaVuSans.ttf DejaVuSans-Bold.ttf; do
	echo "file /fonts/$f /usr/share/fonts/TTF/$f 0644 0 0" >> "$OUT/initramfs.list"
done
"$KOUT/usr/gen_init_cpio" "$OUT/initramfs.list" | gzip -9 > "$OUT/initramfs.cpio.gz"

# binaries for Arch's /usr/local/bin (system/rootfs/overlay holds only sources)
aarch64-linux-gnu-gcc -static -O2 -Wall -o "$BIN/reg" "$P/tools/regs/reg.c"
aarch64-linux-gnu-gcc -static -O2 -Wall -Wno-unused-function -o "$BIN/iolite-ui" "$REPO/desktop/apps/iolite-ui/iolite-ui.c" -lm
cp "$BIN/fbgrab" "$BIN/fbsplash" "$BIN/reg" "$BIN/iolite-ui" "$OUT/overlay/usr/local/bin/"
mkdir -p "$OUT/overlay/usr/local/share/iolite"
cp "$OUT/splash/down.bgra.gz" "$OUT/splash/ready.bgra.gz" "$OUT/overlay/usr/local/share/iolite/"

step "layout checks"
python3 -I - "$IMAGE" "$OUT/initramfs.cpio.gz" <<'PY'
import struct, sys, os
img, rd = sys.argv[1], sys.argv[2]
hdr = open(img, 'rb').read(64)
isz = struct.unpack_from('<Q', hdr, 16)[0]
fsz = os.path.getsize(img)
end = 0x90000000 + max(isz, fsz)
rdsz = os.path.getsize(rd)
print(f"kernel @0x90000000 .. {end:#x} (limit 0x95000000 ECT)")
print(f"initramfs @0x84000000 .. {0x84000000+rdsz:#x} (limit 0x86fff000 uH)")
assert end <= 0x95000000, "kernel would overlap ECT / secure_camera"
assert 0x84000000 + rdsz <= 0x86fff000, "initramfs would overlap uH (el2_code)"
PY

step "uniLoader (beyond1lte config: fb 0xca000000, DECON_F 0x19030000)"
python3 -I "$P/boot/splash/make-splash.py" "$OUT/splash" "$UL/board/samsung/d2s_splash.h" >/dev/null
cp "$IMAGE" "$UL/blob/Image"
cp "$DTB" "$UL/blob/dtb"
cp "$OUT/initramfs.cpio.gz" "$UL/blob/ramdisk"
make -s -C "$UL" ARCH=aarch64 LLVM=1 beyond1lte_defconfig >/dev/null
make -s -C "$UL" ARCH=aarch64 LLVM=1 -j"$JOBS"
cp "$UL/uniLoader" "$OUT/uniLoader"

step "recovery image (header v1, stock offsets + stock recovery_dtbo)"
mkbootimg --header_version 1 --os_version 14.0.0 --os_patch_level 2024-02 \
	--kernel "$OUT/uniLoader" --ramdisk "$STOCKREC/ramdisk" \
	--recovery_dtbo "$STOCKREC/recovery_dtbo" \
	--pagesize 2048 --base 0 --kernel_offset 0x10008000 \
	--ramdisk_offset 0x11000000 --second_offset 0 --tags_offset 0x10000100 \
	--cmdline ' androidboot.super_partition=system' \
	-o "$OUT/recovery-d2s.img"

PART=$((66048 * 1024))
SZ=$(stat -c %s "$OUT/recovery-d2s.img")
# optional: RECOVERY now holds the flasher, this variant is only a fallback
if (( SZ <= PART )); then
	sha256sum "$OUT/recovery-d2s.img" | tee "$OUT/recovery-d2s.img.sha256"
	echo "size $SZ / $PART bytes"
else
	echo "note: mainline-in-RECOVERY variant skipped ($SZ > $PART bytes)"
	rm -f "$OUT/recovery-d2s.img" "$OUT/recovery-d2s.img.sha256"
fi

step "BOOT image (same payload; small ramdisk field, no recovery_dtbo)"
mkbootimg --header_version 1 --os_version 14.0.0 --os_patch_level 2024-02 \
	--kernel "$OUT/uniLoader" --ramdisk "$OUT/initramfs.cpio.gz" \
	--pagesize 2048 --base 0 --kernel_offset 0x10008000 \
	--ramdisk_offset 0x11000000 --second_offset 0 --tags_offset 0x10000100 \
	--cmdline ' androidboot.super_partition=system' \
	-o "$OUT/boot-d2s.img"
BPART=$((56320 * 1024))
BSZ=$(stat -c %s "$OUT/boot-d2s.img")
(( BSZ <= BPART )) || { echo "boot image $BSZ > BOOT partition $BPART"; exit 1; }
sha256sum "$OUT/boot-d2s.img" | tee "$OUT/boot-d2s.img.sha256"
echo "boot size $BSZ / $BPART bytes"
