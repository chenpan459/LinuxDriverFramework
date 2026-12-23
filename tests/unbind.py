"""Exercise only the nv-char-plat synthetic device on a Linux test host."""
import errno
import os
from pathlib import Path
import subprocess
import sys
import time


def run():
    bus = Path("/sys/bus/platform")
    name = "nv-char-plat"
    driver = bus / "drivers" / name
    parent = bus / "devices" / name
    node = Path("/dev/nv_plat")
    child = Path("/sys/dev/char")
    if not (driver / name).is_symlink() or (parent / "of_node").exists():
        sys.exit("Load nv_char_plat with its synthetic device first")
    fd = os.open(node, os.O_RDWR)
    proc = None
    try:
        dev = os.fstat(fd).st_rdev
        device = child / f"{os.major(dev)}:{os.minor(dev)}"
        if parent.resolve() not in device.resolve().parents:
            sys.exit("Device is not a child of the synthetic platform device")
        proc = subprocess.Popen([
            sys.executable, "-c",
            "import pathlib,sys; pathlib.Path(sys.argv[1]).write_text(sys.argv[2])",
            str(driver / "unbind"), name,
        ], close_fds=True)
        deadline = time.monotonic() + 5
        while device.exists() and time.monotonic() < deadline:
            time.sleep(0.05)
        if device.exists():
            raise RuntimeError("device node still published")
        try:
            os.read(fd, 1)
        except OSError as exc:
            if exc.errno != errno.ENODEV:
                raise
        else:
            raise RuntimeError("open handle did not report ENODEV")
        # The previous driver returned after ten seconds even with open files.
        try:
            proc.wait(timeout=11)
        except subprocess.TimeoutExpired:
            pass
        else:
            raise RuntimeError("unbind returned before close")
    finally:
        os.close(fd)
        if proc is not None:
            status = proc.wait(timeout=5)
            if not (parent / "driver").exists():
                (driver / "bind").write_text(name)
            if status:
                raise RuntimeError(f"unbind failed ({status})")
    if not (driver / name).is_symlink():
        raise RuntimeError("rebind failed")
    print("PASS: unbind waited for close and the device rebound")


if __name__ == "__main__":
    run()
