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

tar -cf - desktop/meson.build desktop/protocol desktop/compositor desktop/shell desktop/apps/iolite-monitor desktop/theme third_party | $SSH '
	set -e
	mkdir -p /root/iolite && cd /root/iolite
	rm -rf desktop third_party && tar -xf -
	[ -d build-desktop ] || meson setup build-desktop desktop --buildtype=debugoptimized >/dev/null
	# meson copies .qrc file lists into build.ninja: reconfigure when one changed
	if [ -n "$(find desktop -name "*.qrc" -newer build-desktop/build.ninja)" ]; then
		meson setup --reconfigure build-desktop desktop >/dev/null
	fi
	ninja -C build-desktop 2>&1 | grep -vE "^\[[0-9]+/[0-9]+\]" || true
	B=build-desktop
	test $B/compositor/iolite-wm -nt /usr/local/bin/iolite-wm -o ! -e /usr/local/bin/iolite-wm &&
		install -m755 $B/compositor/iolite-wm /usr/local/bin/iolite-wm && echo "installed /usr/local/bin/iolite-wm"
	test -e $B/apps/iolite-monitor/iolite-monitor && install -m755 $B/apps/iolite-monitor/iolite-monitor /usr/local/bin/iolite-monitor
	install -Dm644 desktop/apps/iolite-monitor/iolite-monitor.desktop /usr/local/share/applications/iolite-monitor.desktop
	install -Dm644 desktop/apps/iolite-monitor/iolite-monitor.svg /usr/local/share/icons/hicolor/scalable/apps/iolite-monitor.svg
	# Quickshell configs: power menu, the shell (bar, quick settings, home), Settings
	rm -rf /usr/local/share/iolite/shell/power	# merged into iolite-shell
	for q in iolite-shell settings; do
		rm -rf /usr/local/share/iolite/shell/$q && mkdir -p /usr/local/share/iolite/shell/$q
		install -m644 desktop/shell/$q/*.qml /usr/local/share/iolite/shell/$q/
	done
	install -m755 desktop/shell/iolite-shell/iolite-power desktop/shell/iolite-shell/iolite-shell desktop/shell/settings/iolite-settings /usr/local/bin/
	install -Dm644 desktop/shell/settings/iolite-settings.desktop /usr/local/share/applications/iolite-settings.desktop
	install -Dm644 desktop/shell/settings/iolite-settings.svg /usr/local/share/icons/hicolor/scalable/apps/iolite-settings.svg
	rm -f /usr/local/bin/iolite-home
	# shared QML modules (Iolite.Theme) for the apps and the shell
	rm -rf /usr/local/share/iolite/qml/Iolite && mkdir -p /usr/local/share/iolite/qml && cp -r desktop/theme/Iolite /usr/local/share/iolite/qml/
	install -m644 desktop/compositor/dist/iolite-wm.service /etc/systemd/system/iolite-wm.service
	systemctl daemon-reload'

if [ "${1:-}" = run ]; then
	$SSH 'systemctl restart iolite-wm'
	exec $SSH 'journalctl -f -t iolite-wm -o cat -n 30'
fi
