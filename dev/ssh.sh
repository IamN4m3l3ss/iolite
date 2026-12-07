#!/bin/sh
# ssh into Arch on the phone (root, key from ~/.ssh/id_ed25519).
REPO=$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)
. "$REPO/dev/env.sh"
exec ssh -o UserKnownHostsFile="$KNOWN_HOSTS" -o StrictHostKeyChecking=accept-new root@"$PHONE" "$@"
