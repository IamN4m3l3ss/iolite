#!/bin/sh
# usage: gpu-faultrate.sh LABEL  - run fault-prone glmark2 scenes off-screen, count GPU faults
b=$(dmesg | grep -ciE 'panfrost.*(fault|DATA_INVALID)')
out=$(glmark2-es2-drm --off-screen -s 640x1352 -b terrain:duration=8 -b refract:duration=8 -b desktop:duration=6 2>&1 | grep -E 'FPS|Score' | tr '\n' ' ')
a=$(dmesg | grep -ciE 'panfrost.*(fault|DATA_INVALID)')
echo "$1: faults $((a-b))  $out"
