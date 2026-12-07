# Workspace layout, shared by the build and dev scripts. Set REPO (the iolite
# checkout) before sourcing. Everything outside the repo lives next to it:
#   ../src      working trees: linux-d2s (kernel), uniLoader + uniLoader-d2s
#   ../ref      read-only reference clones (Samsung, community, Mesa)
#   ../build    kernel objects (build/kernel), images and generated files (build/out)
#   ../dl       downloads: busybox, Arch Linux ARM tarball
#   ../private  never published: stock images, backups, recon dumps, logs, ssh state
# Any of these can be overridden from the environment.
WS=${IOLITE_WS:-$(cd "$REPO/.." && pwd)}
SRC=${SRC:-$WS/src}
REF=${REF:-$WS/ref}
BUILD=${BUILD:-$WS/build}
DL=${DL:-$WS/dl}
PRIVATE=${PRIVATE:-$WS/private}
KSRC=${KSRC:-$SRC/linux-d2s}
KOUT=${KOUT:-$BUILD/kernel}
UL=${UL:-$SRC/uniLoader-d2s}
OUT=${OUT:-$BUILD/out}
STOCK=${STOCK:-$PRIVATE/stock}
BB=${BB:-$DL/busybox/busybox-1.37.0/busybox}
KNOWN_HOSTS=${KNOWN_HOSTS:-$PRIVATE/state/known_hosts}
PHONE=${PHONE:-172.16.42.1}
