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

# Disjoint concurrent updates must preserve bits written by other tasks.
echo 0 > "$client/reg"
pids=
for mask in 1 2 4 8 16 32 64 128; do
	(echo "$mask" > "$client/set_bits") &
	pids="$pids $!"
done
failed=0
for pid in $pids; do
	wait "$pid" || failed=1
done
test "$failed" = 0 && test "$(cat "$client/reg")" = 0xff || {
	echo "FAIL: concurrent I2C updates" >&2
	exit 1
}
echo "PASS: concurrent I2C bit updates"
