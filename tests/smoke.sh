#!/bin/sh
# SPDX-License-Identifier: GPL-2.0
set -eu
cd "$(dirname "$0")/.."
test "$(id -u)" = 0 || { echo "Run as root" >&2; exit 1; }
loaded=
cleanup() {
	rc=$?
	trap - EXIT
	for mod in $loaded; do
		rmmod "$mod" || rc=1
	done
	exit "$rc"
}
trap cleanup EXIT
trap 'exit 1' INT TERM HUP
for mod in nv_char_core nv_char_selftest nv_char_echo nv_char_demo nv_char_fifo nv_char_plat nv_net_napi nv_block_mq nv_uart_core nv_uart_demo; do
	if [ "$mod" = nv_char_fifo ]; then
		insmod "build/ko/$mod.ko" max_opens=8
	else
		insmod "build/ko/$mod.ko"
	fi
	loaded="$mod $loaded"
done
if command -v udevadm >/dev/null; then udevadm settle; fi
build/bin/nv_test_echo "nv smoke"
build/bin/nv_test_demo
build/bin/nv_test_fifo
python3 tests/fifo.py
python3 tests/concurrency.py
python3 tests/hotplug.py
python3 tests/io.py
timeout 10 build/bin/nv_test_uart
# Readers keep the same payload so concurrent writes are deterministic.
pids=
for worker in 1 2 3 4; do
	build/bin/nv_test_echo "nv parallel" &
	pids="$pids $!"
done
failed=0
for pid in $pids; do
	wait "$pid" || failed=1
done
exit "$failed"
