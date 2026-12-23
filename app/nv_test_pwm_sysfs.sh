#!/bin/sh
# SPDX-License-Identifier: GPL-2.0
# PWM test: load nv_pwm_demo and run sysfs test

set -e

MOD=nv_pwm_demo
. "$(dirname "$0")/nv_modules.sh"
APP="$BIN/nv_test_pwm"
load_module nv_pwm_core
load_module "$MOD"
sleep 0.3

if [ -x "$APP" ]; then
	"$APP"
else
	echo "FAIL: $APP not found" >&2

	exit 1
fi

echo "Done."
