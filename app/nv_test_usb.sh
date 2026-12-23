#!/bin/sh
# SPDX-License-Identifier: GPL-2.0

set -e

MOD=nv_usb_demo
. "$(dirname "$0")/nv_modules.sh"
load_module nv_usb_core
load_module "$MOD"
sleep 0.2

echo "PASS: $MOD loaded"
ls -d /sys/bus/usb/drivers/"$MOD"/*:* 2>/dev/null || echo "No bound device detected"
