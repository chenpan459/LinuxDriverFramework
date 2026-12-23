#!/bin/sh
# SPDX-License-Identifier: GPL-2.0
# Bootstrap native Ubuntu builds, including machines without Python or make.
set -eu
case "$#:${1-}" in
    0:) preview=0 ;;
    1:--dry-run) preview=1 ;;
    *) echo "Usage: sh scripts/setup.sh [--dry-run]" >&2; exit 2 ;;
esac
cd "$(dirname "$0")/.."
fail() { echo "$*" >&2; exit 1; }

[ "$(uname -s)" = Linux ] || fail "Run setup on the Ubuntu build host."
. /etc/os-release
[ "$ID" = ubuntu ] || fail "Automatic installation supports Ubuntu only."
[ -z "${CROSS_COMPILE:-}${LLVM:-}" ] || fail "Setup supports native GCC builds only."
release=$(uname -r)
native=/lib/modules/$release/build
tree=${KERNEL_SRC:-$native}
if [ "$tree" != "$native" ] && [ ! -f "$tree/Makefile" ]; then
    fail "Custom KERNEL_SRC does not exist: $tree"
fi

as_root() {
    if [ "$(id -u)" = 0 ]; then
        "$@"
    else
        command -v sudo >/dev/null || fail "sudo is required for package installation."
        sudo "$@"
    fi
}

updated=0
install_missing() {
    [ "$#" -gt 0 ] || return 0
    echo "Packages: $*"
    [ "$preview" = 0 ] || return 0
    if [ "$updated" = 0 ]; then
        as_root apt-get update
        updated=1
    fi
    as_root apt-get install -y --no-remove --no-install-recommends "$@"
}

set --
for pkg in build-essential python3 device-tree-compiler; do
    if [ "$(dpkg-query -W -f='${Status}' "$pkg" 2>/dev/null || :)" != "install ok installed" ]; then
        set -- "$@" "$pkg"
    fi
done
if [ ! -f "$tree/Makefile" ]; then
    set -- "$@" "linux-headers-$release"
fi
install_missing "$@"

if [ "$preview" = 1 ] && { ! command -v python3 >/dev/null || [ ! -f "$tree/Makefile" ]; }; then
    echo "GCC version will be determined after installing Python and kernel headers."
    exit 0
fi
[ -f "$tree/Makefile" ] || fail "Kernel headers unavailable for $release. Check KERNEL_SRC."
major=$(python3 scripts/select_cc.py "$tree" --gcc-major)
case "$major" in
    clang) fail "This kernel uses Clang. Configure its LLVM toolchain manually." ;;
    0) echo "Kernel GCC version unknown. Checking system GCC." ;;
    ''|*[!0-9]*) fail "Invalid GCC version: $major" ;;
    *)
        echo "Kernel build tree: $tree (GCC $major)"
        machine=$(gcc -dumpmachine 2>/dev/null || echo unknown)
        if ! command -v "gcc-$major" >/dev/null &&
           ! command -v "$machine-gcc-$major" >/dev/null &&
           [ "$(gcc -dumpversion 2>/dev/null | cut -d. -f1)" != "$major" ]; then
            install_missing "gcc-$major"
        fi
        ;;
esac
[ "$preview" = 0 ] || exit 0
compiler=$(python3 scripts/select_cc.py "$tree" "")
echo "Ready: $compiler. Run make to build."
