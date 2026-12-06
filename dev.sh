#!/usr/bin/env bash
# Edit on the PC, build and run on the phone.
#   ./dev.sh          sync + build (native aarch64 on the phone) + install
#   ./dev.sh run      ... + restart the iolite-wm service and follow its log
#   ./dev.sh log      follow the compositor log
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"
SSH="../d2s/ssh.sh -o BatchMode=yes"

if [ "${1:-}" = log ]; then exec $SSH 'journalctl -f -t iolite-wm -o cat'; fi

tar -cf - meson.build src home third_party protocol dist | $SSH '
	set -e
	mkdir -p /root/iolite-wm && cd /root/iolite-wm
	rm -rf src home third_party protocol dist && tar -xf -
	[ -d build ] || meson setup build --buildtype=debugoptimized >/dev/null
	ninja -C build 2>&1 | grep -vE "^\[[0-9]+/[0-9]+\]" || true
	test build/iolite-wm -nt /usr/local/bin/iolite-wm -o ! -e /usr/local/bin/iolite-wm &&
		install -m755 build/iolite-wm /usr/local/bin/iolite-wm && echo "installed /usr/local/bin/iolite-wm"
	test build/iolite-home -nt /usr/local/bin/iolite-home -o ! -e /usr/local/bin/iolite-home &&
		install -m755 build/iolite-home /usr/local/bin/iolite-home && echo "installed /usr/local/bin/iolite-home"
	install -m644 dist/iolite-wm.service /etc/systemd/system/iolite-wm.service
	systemctl daemon-reload'

if [ "${1:-}" = run ]; then
	$SSH 'systemctl restart iolite-wm'
	exec $SSH 'journalctl -f -t iolite-wm -o cat -n 30'
fi
