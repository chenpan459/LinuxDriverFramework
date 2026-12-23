#!/bin/sh
# SPDX-License-Identifier: GPL-2.0
set -eu

CDPATH='' cd -- "$(dirname -- "$0")"

mode=${1:-smoke}
rounds=${2:-10}
case "$mode" in
    smoke|fault|stress|lockdep|kasan|kcsan) ;;
    *) echo "Usage: sh build.sh [smoke|fault|stress|lockdep|kasan|kcsan] [rounds]" >&2; exit 2 ;;
esac
case "$rounds" in
    ''|*[!0-9]*) echo "Invalid round count" >&2; exit 2 ;;
esac
if [ "$#" -gt 2 ] || ! [ "$rounds" -ge 1 ] || ! [ "$rounds" -le 10000 ]; then
    echo "Expected 1 to 10000 rounds" >&2
    exit 2
fi

step=0
run_step() {
    step=$((step + 1))
    printf '\n[%s/5] %s\n' "$step" "$*"
    "$@" || {
        rc=$?
        printf '第 %s 步失败，退出码 %s，已停止。\n' "$step" "$rc" >&2
        exit "$rc"
    }
}

jobs=$(nproc)
run_step make clean
run_step make -j"$jobs"
run_step make check
run_step make test-sdk
case "$mode" in
    smoke) set -- sh tests/smoke.sh ;;
    fault) set -- timeout -k 30 180 python3 tests/fault.py ;;
    *) set -- python3 tests/diagnostics.py "$mode" "$rounds" ;;
esac
if [ "$(id -u)" = 0 ]; then
    run_step "$@"
else
    run_step sudo "$@"
fi
printf '\n编译和测试全部通过。\n'
