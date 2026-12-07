#!/usr/bin/env bash
# Build fbgrab natively on the phone with the compositor (wlr-screencopy)
# source and install it as /usr/local/bin/fbgrab for iolite-fbgrab.service.
# The static cross build from platform/boot/build.sh (initramfs, flasher,
# fresh rootfs) has the framebuffer sources only.
set -euo pipefail
HERE=$(cd "$(dirname "$(readlink -f "$0")")" && pwd)
SSH="$HERE/../../../dev/ssh.sh -o BatchMode=yes"
tar -C "$HERE" -cf - fbgrab.c wlr-screencopy-unstable-v1.xml | $SSH '
	set -e
	D=/root/iolite/platform/tools/fbview; mkdir -p $D && cd $D && tar -xf -
	X=wlr-screencopy-unstable-v1
	wayland-scanner client-header $X.xml $X-client-protocol.h
	wayland-scanner private-code $X.xml $X-protocol.c
	cc -O2 -Wall -DFBGRAB_WAYLAND -I. -o fbgrab fbgrab.c $X-protocol.c -lwayland-client
	install -m755 fbgrab /usr/local/bin/fbgrab
	systemctl daemon-reload
	systemctl restart iolite-fbgrab
	sleep 1; journalctl -u iolite-fbgrab -b -o cat -n 3'
