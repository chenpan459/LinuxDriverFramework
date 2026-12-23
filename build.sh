#!/bin/sh
# SPDX-License-Identifier: GPL-2.0
set -eu

CDPATH='' cd -- "$(dirname -- "$0")"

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
if [ "$(id -u)" = 0 ]; then
    run_step sh tests/smoke.sh
else
    run_step sudo sh tests/smoke.sh
fi
printf '\n编译和测试全部通过。\n'
