#!/bin/sh
# Runs ON THE PHONE (detached: systemd-run --unit=usb-role-test /path/usb-role-test.sh).
# Switches dwc3 to host for a few seconds and back to device, so the USB
# gadget link (ssh) drops and comes back. Result in /tmp/usb-role-test.out.
R=/sys/class/usb_role/10c00000.usb-role-switch/role
G=/sys/kernel/config/usb_gadget/g1
O=/tmp/usb-role-test.out
echo host > $R
sleep "${1:-4}"
{ echo "role=$(cat $R)"; ls /sys/bus/usb/devices | tr '\n' ' '; echo; } > $O
echo device > $R
sleep 2
# the gadget rebinds itself; bind it by hand if it did not
[ -n "$(cat $G/UDC)" ] || { ls /sys/class/udc | head -n1 > $G/UDC; echo rebound >> $O; }
sleep 1
ip link set usb0 up
echo "after=$(cat $R) udc=$(cat $G/UDC)" >> $O
