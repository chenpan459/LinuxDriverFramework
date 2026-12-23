# SPDX-License-Identifier: GPL-2.0
"""Deterministic, module-local FIFO failure and recovery checks."""
from contextlib import contextmanager
import errno
import os
from pathlib import Path
import shutil
import signal
import subprocess

NODE = Path("/dev/nv_fifo")
FIFO = "nv_char_fifo"


@contextmanager
def loaded(module, *args):
    subprocess.run(["insmod", f"build/ko/{module}.ko", *args], check=True)
    try:
        if module == FIFO and shutil.which("udevadm"):
            subprocess.run(["udevadm", "settle", "--timeout=10"], check=True)
        yield
    finally:
        subprocess.run(["rmmod", module], check=True)


def expect_error(code, action):
    try:
        action()
    except OSError as exc:
        if exc.errno == code:
            return
        raise
    raise RuntimeError(f"expected {errno.errorcode[code]}")


def open_close():
    os.close(os.open(NODE, os.O_RDWR | os.O_NONBLOCK))


def exercise(stage):
    if stage == 1:
        expect_error(errno.ENOMEM, open_close)
    fd = os.open(NODE, os.O_RDWR | os.O_NONBLOCK)
    try:
        expect_error(errno.EBUSY, open_close)
        if stage == 2:
            expect_error(errno.EIO, lambda: os.write(fd, b"bad"))
            expect_error(errno.EAGAIN, lambda: os.read(fd, 3))
        if os.write(fd, b"good") != 4:
            raise RuntimeError("short write")
        if stage == 3:
            expect_error(errno.EIO, lambda: os.read(fd, 4))
        if os.read(fd, 4) != b"good":
            raise RuntimeError("data changed during fault recovery")
        expect_error(errno.EAGAIN, lambda: os.read(fd, 4))
    finally:
        os.close(fd)
    open_close()


def main():
    if os.geteuid() or NODE.exists() or Path("/sys/module", FIFO).exists():
        raise SystemExit("requires root and an unused nv_fifo")
    with loaded("nv_char_core"):
        result = subprocess.run(["insmod", f"build/ko/{FIFO}.ko", "fault_once=4"],
                                env=dict(os.environ, LC_ALL="C"), capture_output=True)
        if not result.returncode:
            subprocess.run(["rmmod", FIFO], check=True)
            raise RuntimeError("init fault did not fire")
        if b"Cannot allocate memory" not in result.stderr or Path("/sys/module", FIFO).exists():
            raise RuntimeError(result.stderr.decode(errors="replace"))
        for stage in (1, 2, 3, 0):
            with loaded(FIFO, "max_opens=1", f"fault_once={stage}"):
                exercise(stage)
    print("PASS: init rollback, open slot, write/read recovery and clean reload")


if __name__ == "__main__":
    signal.signal(signal.SIGTERM, signal.default_int_handler)
    main()
