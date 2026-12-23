# SPDX-License-Identifier: GPL-2.0
# Sourced from the installed test scripts.
BIN=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
KO_DIR="$BIN/../ko"
loaded=
before_unload() { :; }
cleanup() {
	rc=$?
	trap - EXIT
	before_unload || rc=1
	for module in $loaded; do
		rmmod "$module" || rc=1
	done
	exit "$rc"
}
load_module() {
	if [ ! -d "/sys/module/$1" ]; then
		insmod "$KO_DIR/$1.ko" || exit 1
		loaded="$1 $loaded"
	fi
}
test "$(id -u)" = 0 || { echo "Run as root" >&2; exit 1; }
trap cleanup EXIT
trap 'exit 1' INT TERM HUP
