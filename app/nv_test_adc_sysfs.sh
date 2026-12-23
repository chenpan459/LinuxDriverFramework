#!/bin/sh
# SPDX-License-Identifier: GPL-2.0
# ADC test: load nv_adc_demo and run IIO sysfs test

set -e

MOD=nv_adc_demo
. "$(dirname "$0")/nv_modules.sh"
APP="$BIN/nv_test_adc"
load_module nv_adc_core
load_module "$MOD"
sleep 0.2

if [ -x "$APP" ]; then
	"$APP"
else
	echo "FAIL: $APP not found" >&2

	exit 1
fi

echo "Done."
