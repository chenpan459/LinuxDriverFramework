#!/bin/sh
# SPDX-License-Identifier: GPL-2.0
# UART test: load nv_uart_demo and run loopback app

set -e

MOD=nv_uart_demo
. "$(dirname "$0")/nv_modules.sh"
APP="$BIN/nv_test_uart"
load_module nv_uart_core
load_module "$MOD"
sleep 0.3

if [ ! -c /dev/ttyNV0 ]; then
	echo "FAIL: /dev/ttyNV0 not created" >&2
	dmesg | tail -20

	exit 1
fi

if [ -x "$APP" ]; then
	"$APP"
else
	echo "FAIL: $APP not found" >&2
	exit 1
fi

echo "Done."
