#!/bin/sh
# SPDX-License-Identifier: GPL-2.0
# CAN test: load nv_can_demo, bring up nvcan0, run SocketCAN test

set -e

MOD=nv_can_demo
IF=nvcan0
BITRATE=1000000
. "$(dirname "$0")/nv_modules.sh"
APP="$BIN/nv_test_can"
[ ! -e /sys/class/net/"$IF" ] || { echo "$IF already in use" >&2; exit 1; }
load_module nv_can_core
load_module "$MOD"
sleep 0.2

ip link set "$IF" down 2>/dev/null || true
ip link set "$IF" up type can bitrate "$BITRATE"
sleep 0.2

if [ -x "$APP" ]; then
	"$APP" "$IF"
else
	echo "FAIL: $APP not found" >&2
	ip link set "$IF" down 2>/dev/null || true

	exit 1
fi

ip link set "$IF" down 2>/dev/null || true

echo "Done."
