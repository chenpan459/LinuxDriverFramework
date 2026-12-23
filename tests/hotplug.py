# SPDX-License-Identifier: GPL-2.0
"""Unbind only the synthetic nv-char-plat device created by smoke.sh."""
from concurrent.futures import ThreadPoolExecutor
import errno
import os
from pathlib import Path
import select
import stat
import time

name = "nv-char-plat"
driver = Path("/sys/bus/platform/drivers", name)
device = driver / name
node = Path("/dev/nv_plat")


def main():
    if (device.resolve() != Path("/sys/devices/platform", name)
            or not device.is_dir() or (device / "of_node").exists()
            or (device / "firmware_node").exists()):
        print("SKIP: no synthetic nv-char-plat device")
        return
    with ThreadPoolExecutor(1) as pool:
        with node.open("rb", buffering=0) as handle:
            info = os.fstat(handle.fileno())
            dev = f"{os.major(info.st_rdev)}:{os.minor(info.st_rdev)}"
            if (not stat.S_ISCHR(info.st_mode) or
                    Path("/sys/dev/char", dev, "device").resolve() != device.resolve()):
                raise RuntimeError("unexpected character device parent")
            poller = select.poll()
            poller.register(handle, select.POLLIN)
            removal = pool.submit((driver / "unbind").write_text, name)
            events = poller.poll(5000)
            if not events or not events[0][1] & select.POLLHUP or removal.done():
                raise RuntimeError("unbind did not hang up and wait for close")
            try:
                os.read(handle.fileno(), 1)
            except OSError as exc:
                if exc.errno != errno.ENODEV:
                    raise
            else:
                raise RuntimeError("read after unbind succeeded")
        removal.result(timeout=5)
    (driver / "bind").write_text(name)
    for _ in range(100):
        try:
            with node.open("wb", buffering=0) as handle:
                if handle.write(b"rebound") != 7:
                    raise RuntimeError("short write after rebind")
            print("PASS: character device hangup, final release and rebind")
            return
        except OSError as exc:
            if exc.errno not in (errno.ENXIO, errno.ENOENT, errno.ENODEV):
                raise
            time.sleep(0.05)
    raise RuntimeError("missing character device after rebind")


if __name__ == "__main__":
    main()
