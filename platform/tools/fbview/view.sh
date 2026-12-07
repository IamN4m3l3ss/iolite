#!/usr/bin/env bash
# Live view of the d2s panel (Arch or flasher); reconnects on its own.
exec python3 -I "$(dirname "$(readlink -f "$0")")/view.py" "$@"
