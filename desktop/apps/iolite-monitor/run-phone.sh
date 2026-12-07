#!/usr/bin/env bash
# Development: copy this app's QML to the phone and run iolite-monitor as
# alarm with it (no rebuild for QML-only changes). Extra args go to the app.
#   ./run-phone.sh [SECONDS] [--processes] [--detail=cpu] [--pin=PID] [--autoscroll=1]
set -euo pipefail
HERE=$(cd "$(dirname "$(readlink -f "$0")")" && pwd)
SSH="$HERE/../../../dev/ssh.sh -o BatchMode=yes"
T=${1:-8}; shift || true
tar -C "$HERE" -cf - qml | $SSH "
	rm -rf /tmp/iolite-monitor-qml && mkdir -p /tmp/iolite-monitor-qml && tar -C /tmp/iolite-monitor-qml -xf - && chmod -R a+rX /tmp/iolite-monitor-qml
	pkill -x iolite-monitor || true
	# like an app started from the launcher: alarm with the session's ambient
	# CAP_WAKE_ALARM (pam_systemd), without it /proc of session apps is closed
	cd /home/alarm && setpriv --reuid alarm --regid alarm --init-groups --inh-caps +wake_alarm --ambient-caps +wake_alarm \
		env HOME=/home/alarm QT_FORCE_STDERR_LOGGING=1 WAYLAND_DISPLAY=wayland-0 XDG_RUNTIME_DIR=/run/user/1000 \
		IOLITE_MONITOR_QML=/tmp/iolite-monitor-qml/qml timeout $T iolite-monitor $* 2>&1 |
		grep -v -E 'locale|UTF-8|manual for more|information\.\$' || true"
