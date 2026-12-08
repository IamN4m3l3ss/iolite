#!/usr/bin/env bash
# Install the BCM4375 Bluetooth patch on the phone. The firmware is Samsung's
# (captured from the stock vendor partition into private/recon/fw) and is
# not redistributable, so it lives outside the repo.
# Module: SEMCO "sem" (cid semco_sem_e43_cs53) -> bcm4375B1_semco_sem.hcd.
# btbcm asks for brcm/BCM4362A2.hcd (its subver table), then brcm/BCM.hcd.
set -euo pipefail
REPO=$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)
FW=${FW:-$REPO/../private/recon/fw/bcm4375B1_semco_sem.hcd}
[[ -f "$FW" ]] || { echo "missing $FW"; exit 1; }
"$REPO/dev/ssh.sh" 'mkdir -p /lib/firmware/brcm'
scp -q -o UserKnownHostsFile="$REPO/../private/state/known_hosts" "$FW" \
	root@172.16.42.1:/lib/firmware/brcm/BCM4375B1.hcd
"$REPO/dev/ssh.sh" 'cd /lib/firmware/brcm && ln -sf BCM4375B1.hcd BCM4362A2.hcd && ln -sf BCM4375B1.hcd BCM.hcd && ls -l BCM4375B1.hcd'
