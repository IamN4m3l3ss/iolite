#!/usr/bin/env bash
# Install the kernel modules of the last build (platform/boot/build.sh puts
# them in $OUT/modules) on the phone's root filesystem, over ssh. Keeps the
# modules of the running kernel and of the new one, removes older iolite ones.
# The BOOT partition only holds what booting needs; everything optional
# (USB Ethernet, Wi-Fi, sound, filesystems, ...) is a module.
#   install-modules.sh            install, then depmod on the phone
set -euo pipefail
D=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$D/.." && pwd)
. "$D/env.sh"
SSH="$D/ssh.sh"
MODS="$OUT/modules/lib/modules"

NEW=$(ls "$MODS" 2>/dev/null | head -n1)
[[ -n "$NEW" && -f "$MODS/$NEW/modules.dep" ]] || { echo "no modules in $MODS: run platform/boot/build.sh"; exit 1; }
RUNNING=$("$SSH" uname -r)
echo "installing modules for $NEW (phone runs $RUNNING)"

# kernel/ and the modules.* indexes only: build/ and source/ are links into the PC's tree
tar -C "$MODS" --exclude="$NEW/build" --exclude="$NEW/source" -cf - "$NEW" | "$SSH" "
	set -e
	mkdir -p /lib/modules
	rm -rf /lib/modules/.new && mkdir /lib/modules/.new
	tar -C /lib/modules/.new --no-same-owner -xf -
	rm -rf '/lib/modules/$NEW' && mv '/lib/modules/.new/$NEW' /lib/modules/ && rmdir /lib/modules/.new
	depmod '$NEW'
	# older iolite kernels (their release has a -g<hash>); Arch's own package dirs stay
	for d in /lib/modules/*-g*; do
		n=\${d##*/}
		[ \"\$n\" = '$NEW' ] || [ \"\$n\" = '$RUNNING' ] || rm -rf \"\$d\"
	done
	du -sh '/lib/modules/$NEW' | cut -f1
"
