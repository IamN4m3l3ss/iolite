#!/usr/bin/env bash
# Edit on the PC, build and run on the phone. The phone gets a copy of the
# repo's desktop/ and third_party/ at /root/iolite (same layout as here),
# built in /root/iolite/build-desktop.
#   ./dev.sh          sync + build (native aarch64 on the phone) + install
#   ./dev.sh run      ... + restart the iolite-wm service and follow its log
#   ./dev.sh log      follow the compositor log
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
SSH="dev/ssh.sh -o BatchMode=yes"

if [ "${1:-}" = log ]; then exec $SSH 'journalctl -f -t iolite-wm -o cat'; fi

tar -cf - desktop/meson.build desktop/protocol desktop/compositor desktop/shell third_party | $SSH '
	set -e
	mkdir -p /root/iolite && cd /root/iolite
	rm -rf desktop third_party && tar -xf -
	[ -d build-desktop ] || meson setup build-desktop desktop --buildtype=debugoptimized >/dev/null
	ninja -C build-desktop 2>&1 | grep -vE "^\[[0-9]+/[0-9]+\]" || true
	B=build-desktop
	test $B/compositor/iolite-wm -nt /usr/local/bin/iolite-wm -o ! -e /usr/local/bin/iolite-wm &&
		install -m755 $B/compositor/iolite-wm /usr/local/bin/iolite-wm && echo "installed /usr/local/bin/iolite-wm"
	test $B/shell/iolite-home/iolite-home -nt /usr/local/bin/iolite-home -o ! -e /usr/local/bin/iolite-home &&
		install -m755 $B/shell/iolite-home/iolite-home /usr/local/bin/iolite-home && echo "installed /usr/local/bin/iolite-home"
	install -m644 desktop/compositor/dist/iolite-wm.service /etc/systemd/system/iolite-wm.service
	systemctl daemon-reload'

if [ "${1:-}" = run ]; then
	$SSH 'systemctl restart iolite-wm'
	exec $SSH 'journalctl -f -t iolite-wm -o cat -n 30'
fi
