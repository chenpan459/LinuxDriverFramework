#!/bin/sh
set -eu
led=${1:?pass the panel LED directory under /sys/class/leds}
test -f "$led/brightness"
grep -Fx 'N: Name="NV panel key"' /proc/bus/input/devices
cat "$led/brightness"
