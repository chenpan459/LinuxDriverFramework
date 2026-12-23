#!/bin/sh
# SPDX-License-Identifier: GPL-2.0
set -eu
. "$(dirname "$0")/nv_modules.sh"
bus=
created=0
before_unload() {
	if [ "$created" = 1 ]; then
		echo 0x50 > "$bus/delete_device"
	fi
}
modprobe i2c_stub chip_addr=0x50
for d in /sys/bus/i2c/devices/i2c-*; do
	[ -r "$d/name" ] || continue
	grep -Fxq 'SMBus stub driver' "$d/name" || continue
	bus=$d
	break
done
[ -n "$bus" ] || { echo "No i2c-stub adapter" >&2; exit 1; }
client=/sys/bus/i2c/devices/${bus##*-}-0050
[ ! -e "$client" ] || { echo "$client already in use" >&2; exit 1; }
load_module nv_i2c_core
load_module nv_i2c_demo
echo nv_i2c_demo 0x50 > "$bus/new_device"
created=1
test -f "$client/reg"
"$BIN/nv_test_i2c" "$client"
