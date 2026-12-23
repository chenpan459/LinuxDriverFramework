#!/bin/sh
# SPDX-License-Identifier: GPL-2.0
set -eu
cd "$(dirname "$0")/.."
rounds=${1:-10}
case "$rounds" in
	''|*[!0-9]*) exit 2 ;;
esac
test "$rounds" -gt 0
i=0
while [ "$i" -lt "$rounds" ]; do
	i=$((i + 1))
	echo "round $i/$rounds"
	sh tests/smoke.sh
done
