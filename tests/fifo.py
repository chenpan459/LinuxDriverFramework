# SPDX-License-Identifier: GPL-2.0
"""Blocking FIFO correctness and throughput. Requires exclusive access."""
import os
import signal
import threading
import time

signal.alarm(60)
payload = bytes(range(256)) * 257
rounds = 256


def write_all():
    with open("/dev/nv_fifo", "wb", buffering=0) as tx:
        for _ in range(rounds):
            rest = memoryview(payload)
            while rest:
                n = tx.write(rest)
                if not n:
                    raise RuntimeError("empty write")
                rest = rest[n:]


with open("/dev/nv_fifo", "rb", buffering=0) as rx:
    start = time.monotonic()
    worker = threading.Thread(target=write_all, daemon=True)
    worker.start()
    for i in range(rounds):
        block = bytearray()
        while len(block) < len(payload):
            data = os.read(rx.fileno(), len(payload) - len(block))
            if not data:
                raise RuntimeError("early EOF")
            block.extend(data)
        if block != payload:
            raise RuntimeError(f"corrupt block {i}")
    worker.join()
    elapsed = time.monotonic() - start
    print(f"FIFO verified {len(payload)*rounds/2**20/elapsed:.2f} MiB/s")
