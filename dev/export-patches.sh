#!/usr/bin/env bash
# Regenerate platform/{kernel,bootloader}/patches from the working trees in
# ../src. Run after committing there; commit the result here.
set -euo pipefail
REPO=$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)
. "$REPO/dev/env.sh"

# base commits (see the README next to each patches/ folder)
KBASE=796981b62		# EithanAsulin/exynos-9825-mainline-linux, branch testing: "Step 1"
ULBASE=667b769		# ivoszbg/uniLoader master

export_series() {	# tree base dest
	rm -rf "$3"; mkdir -p "$3"
	git -C "$1" format-patch -q --no-signature --zero-commit -o "$3" "$2..HEAD"
	echo "$(ls "$3" | wc -l) patches: $(git -C "$1" log --oneline -1 | cut -c1-60)"
}
[ -z "$(git -C "$KSRC" status --porcelain --untracked-files=no)" ] || echo "note: $KSRC has uncommitted changes (not exported)"
export_series "$KSRC" "$KBASE" "$REPO/platform/kernel/patches"
[ -z "$(git -C "$UL" status --porcelain --untracked-files=no)" ] || echo "note: $UL has uncommitted changes (not exported)"
export_series "$UL" "$ULBASE" "$REPO/platform/bootloader/patches"
