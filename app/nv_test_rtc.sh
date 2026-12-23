#!/bin/sh
set -eu
rtc=${1:?pass the RTC directory under /sys/class/rtc}
cat "$rtc/name" "$rtc/date" "$rtc/time"
