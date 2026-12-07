#!/usr/bin/env bash
# UFS read-only gate test for mainline on the d2s. Runs on the PC, talks to
# Arch on the phone over ssh, and compares what mainline reads from UFS with
# reference hashes taken under Samsung's kernel (backups/n10bk/SHA256SUMS) and
# with the images we flashed. Only reads; the kernel guard refuses writes anyway.
set -uo pipefail
REPO=$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)
. "$REPO/dev/env.sh"
SSH=(ssh -o BatchMode=yes -o ConnectTimeout=5 -o UserKnownHostsFile="$KNOWN_HOSTS" root@"$PHONE")
ref() { grep " $1\$" "$PRIVATE/backups/n10bk/SHA256SUMS" | cut -d' ' -f1; }
pass=0; fail=0
check() { # name got want  (an empty read, e3b0c442…, never passes)
	[[ "$2" == e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855 ]] && { echo "FAIL  $1: empty read"; fail=$((fail+1)); return; }
	if [[ "$2" == "$3" ]]; then echo "PASS  $1"; pass=$((pass+1)); else echo "FAIL  $1: got ${2:0:16} want ${3:0:16}"; fail=$((fail+1)); fi
}
r() { "${SSH[@]}" "$1"; }

echo "== guard and host state"
r 'cat /sys/module/ufshcd_core/parameters/d2s_readonly 2>/dev/null || cat /sys/module/ufshcd/parameters/d2s_readonly 2>/dev/null; lsblk -d -b -o NAME,SIZE,MODEL 2>/dev/null | head -12; dmesg | grep -ciE "ufs.*(error|fail|abort|reset)"'

echo "== small LUNs (bootloader area) vs Samsung-kernel backups"
declare -A want=([4194304]="$(ref lun_sdb.img) $(ref lun_sdc.img)" [8388608]="$(ref lun_sdd.img) $(ref lun_sde.img)")
while read -r dev size; do
	[[ -n "${want[$size]:-}" ]] || continue
	got=$(r "dd if=/dev/$dev bs=1M iflag=direct 2>/dev/null | sha256sum | cut -d' ' -f1")
	if [[ " ${want[$size]} " == *" $got "* ]]; then check "$dev ($size B) matches a backup LUN" ok ok
	else check "$dev ($size B)" "$got" "one of: ${want[$size]}"; fi
done < <(r "lsblk -d -b -n -o NAME,SIZE | grep '^sd'")

echo "== sda first 1 MiB (GPT) vs backup"
check "sda head 1M" "$(r 'dd if=/dev/sda bs=1M count=1 iflag=direct 2>/dev/null | sha256sum | cut -d" " -f1')" "$(ref sda_head1M.img)"

echo "== partitions we wrote ourselves"
for p in boot:$OUT/boot-d2s.img recovery:$OUT/flasher-recovery.img; do
	name=${p%%:*}; img=${p#*:}; sz=$(stat -c %s "$img")
	dev=$(r "grep -l '^PARTNAME=$name\$' /sys/class/block/*/uevent | head -1 | cut -d/ -f5")
	check "$name ($dev) == $(basename "$img")" "$(r "head -c $sz /dev/$dev | sha256sum | cut -d' ' -f1")" "$(sha256sum "$img" | cut -d' ' -f1)"
done

echo "== repeatability: 512 MiB of sda read twice (direct I/O, 1 MiB and 128 KiB requests)"
a=$(r 'dd if=/dev/sda bs=1M count=512 iflag=direct 2>/dev/null | sha256sum | cut -d" " -f1')
b=$(r 'dd if=/dev/sda bs=128k count=4096 iflag=direct 2>/dev/null | sha256sum | cut -d" " -f1')
check "sda 512 MiB consistent across request sizes" "$a" "$b"
echo "   throughput: $(r 'dd if=/dev/sda of=/dev/null bs=4M count=256 skip=1000 iflag=direct 2>&1 | tail -1')"

echo "== idle 90 s (hibern8), then read again"
sleep 90
check "sda head 1M after idle" "$(r 'dd if=/dev/sda bs=1M count=1 iflag=direct 2>/dev/null | sha256sum | cut -d" " -f1')" "$(ref sda_head1M.img)"

echo "== kernel log"
r 'dmesg | grep -iE "ufs|d2s_readonly|sd [0-9]" | grep -viE "^\S+ sd [0-9:]+: \[sd[a-z]\] (Attached|[0-9]+ [0-9]+-byte)" | tail -n 25'
echo "RESULT: $pass passed, $fail failed"
