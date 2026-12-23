# SPDX-License-Identifier: GPL-2.0
"""Exclusive nv_fifo smoke test with max_opens=8."""
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
import errno
import os
import signal
import threading

DEVICE = "/dev/nv_fifo"
WORKERS = 4
ROUNDS = 2048
SIZE = 64  # Divides the FIFO capacity. All reads and writes use this size.
STOP = bytes([255]) * SIZE


def check_full():
    try:
        fd = os.open(DEVICE, os.O_RDWR | os.O_NONBLOCK)
    except OSError as exc:
        if exc.errno != errno.EBUSY:
            raise
    else:
        os.close(fd)
        raise RuntimeError("open limit not enforced")


def record(n):
    return n.to_bytes(4, "little") * (SIZE // 4)


def send(fd, data):
    if os.write(fd, data) != SIZE:
        raise RuntimeError("short record write")


def produce(fd, start, barrier):
    barrier.wait(timeout=10)
    for n in range(start, start + ROUNDS):
        send(fd, record(n))


def consume(fd, barrier):
    barrier.wait(timeout=10)
    records = []
    while True:
        data = os.read(fd, SIZE)
        if data == STOP:
            return records
        n = int.from_bytes(data[:4], "little")
        if data != record(n):
            raise RuntimeError("short or torn record")
        records.append(n)


def main():
    signal.alarm(60)
    with ExitStack() as stack:
        def acquire():
            return stack.enter_context(open(DEVICE, "r+b", buffering=0))

        files = [acquire() for _ in range(2 * WORKERS)]
        check_full()
        duplicate = os.dup(files[0].fileno())
        try:
            files[0].close()
            check_full()
        finally:
            os.close(duplicate)
        files[0] = acquire()
        barrier = threading.Barrier(len(files))
        with ThreadPoolExecutor(len(files)) as pool:
            readers = [pool.submit(consume, f.fileno(), barrier)
                       for f in files[:WORKERS]]
            writers = [pool.submit(produce, f.fileno(), i * ROUNDS, barrier)
                       for i, f in enumerate(files[WORKERS:])]
            for writer in writers:
                writer.result()
            for _ in readers:
                send(files[-1].fileno(), STOP)
            seen = [n for reader in readers for n in reader.result()]
        if sorted(seen) != list(range(WORKERS * ROUNDS)):
            raise RuntimeError("missing or duplicate records")
    signal.alarm(0)
    print(f"PASS: open limit, dup, 4 writers, 4 readers, {len(seen)} records")


if __name__ == "__main__":
    main()
