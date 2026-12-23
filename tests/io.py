# SPDX-License-Identifier: GPL-2.0
"""Run only on the throwaway devices just created by smoke.sh."""
import concurrent.futures
import os
from pathlib import Path
import socket
import stat
import subprocess

disk = Path("/sys/block/nv_mq")
fd = os.open("/dev/nv_mq", os.O_RDWR | os.O_EXCL)
st = os.fstat(fd)
if (not stat.S_ISBLK(st.st_mode) or
        disk.joinpath("dev").read_text().strip() !=
        f"{os.major(st.st_rdev)}:{os.minor(st.st_rdev)}" or
        disk.joinpath("size").read_text().strip() != "32768"):
    raise RuntimeError("unexpected test disk")


def verify(i):
    offset = i * 65536
    payload = os.urandom(65536)
    if os.pwrite(fd, payload, offset) != len(payload):
        raise RuntimeError("short write")
    os.fsync(fd)
    os.posix_fadvise(fd, offset, len(payload), os.POSIX_FADV_DONTNEED)
    if os.pread(fd, len(payload), offset) != payload:
        raise RuntimeError(f"readback failed at {offset}")


with concurrent.futures.ThreadPoolExecutor(4) as pool:
    list(pool.map(verify, range(256)))
os.close(fd)
print("PASS: 16 MiB blk-mq readback")

name = "nvloop_test"
subprocess.run(["ip", "link", "set", name, "up"], check=True)
mac = bytes.fromhex(Path("/sys/class/net", name, "address").read_text().strip().replace(":", ""))
proto = 0x88B5
with socket.socket(socket.AF_PACKET, socket.SOCK_RAW, socket.htons(proto)) as sock:
    sock.bind((name, proto))
    sock.settimeout(3)
    frame = mac * 2 + proto.to_bytes(2, "big") + os.urandom(128)
    sock.send(frame)
    data, addr = sock.recvfrom(2048)
    if data != frame or addr[2] != socket.PACKET_HOST:
        raise RuntimeError("missing NAPI loopback")
print("PASS: NAPI receive")
