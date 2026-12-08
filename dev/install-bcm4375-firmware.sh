#!/usr/bin/env bash
# Install the BCM4375 Wi-Fi and Bluetooth firmware on the phone. It is
# Samsung's (captured from the stock vendor partition into
# private/recon/fw) and not redistributable, so it lives outside the repo.
#
# This unit: SEMCO module, cid semco_sem_e43_cs53.
#   Bluetooth: bcm4375B1_semco_sem.hcd. btbcm asks for brcm/BCM4362A2.hcd
#              (its subver table), then brcm/BCM.hcd.
#   Wi-Fi:     bcmdhd_sta.bin_b1 + nvram.txt_CS01_semco_b1 (its header
#              matches the stock Nv_info) + bcmdhd_clm.blob, under the
#              brcmfmac4375-pcie names.
set -euo pipefail
REPO=$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)
FW=${FW:-$REPO/../private/recon/fw}
SSH=("$REPO/dev/ssh.sh")
SCP=(scp -q -o UserKnownHostsFile="$REPO/../private/state/known_hosts")
for f in bcm4375B1_semco_sem.hcd bcmdhd_sta.bin_b1 nvram.txt_CS01_semco_b1 bcmdhd_clm.blob; do
	[[ -f "$FW/$f" ]] || { echo "missing $FW/$f"; exit 1; }
done
"${SSH[@]}" 'mkdir -p /lib/firmware/brcm'
D=root@172.16.42.1:/lib/firmware/brcm
"${SCP[@]}" "$FW/bcm4375B1_semco_sem.hcd" "$D/BCM4375B1.hcd"
"${SCP[@]}" "$FW/bcmdhd_sta.bin_b1" "$D/brcmfmac4375-pcie.bin"
"${SCP[@]}" "$FW/nvram.txt_CS01_semco_b1" "$D/brcmfmac4375-pcie.txt"
"${SCP[@]}" "$FW/bcmdhd_clm.blob" "$D/brcmfmac4375-pcie.clm_blob"
"${SSH[@]}" 'cd /lib/firmware/brcm && ln -sf BCM4375B1.hcd BCM4362A2.hcd && ln -sf BCM4375B1.hcd BCM.hcd && ln -sf brcmfmac4375-pcie.txt brcmfmac4375-pcie.samsung,d2s.txt && ls -l BCM4375B1.hcd brcmfmac4375-pcie.*'
