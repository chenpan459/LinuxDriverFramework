#!/bin/sh
set -eu
wd=${1:?pass the watchdog directory under /sys/class/watchdog}
grep -Fx 'NV toggle watchdog' "$wd/identity"
cat "$wd/state" "$wd/timeout"
