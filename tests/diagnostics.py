# SPDX-License-Identifier: GPL-2.0
"""Run on a disposable Linux test host with modules built for this boot."""
import argparse
import gzip
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
PROFILES = {
    "stress": (),
    "lockdep": ("LOCKDEP", "PROVE_LOCKING"),
    "kasan": ("KASAN", "KASAN_GENERIC"),
    "kcsan": ("KCSAN",),
}
REPORT = re.compile(
    r"\bBUG:|\bOops:|Kernel panic|WARNING: CPU:|KASAN:|KCSAN:|"
    r"possible (?:circular locking dependency|recursive locking|irq lock inversion)|"
    r"inconsistent lock state|bad unlock balance|trying to release lock|"
    r"held lock freed|suspicious RCU usage|turning off the locking correctness validator|"
    r"blocked for more than \d+ seconds|soft lockup|hard LOCKUP|general protection fault",
    re.I)


def kernel_config():
    if Path("/proc/config.gz").exists():
        with gzip.open("/proc/config.gz", "rt") as stream:
            return stream.read()
    return Path("/boot/config-" + os.uname().release).read_text()


def verify_config(profile, config, cmdline):
    enabled = set(re.findall(r"^CONFIG_(\w+)=y$", config, re.M))
    missing = set(PROFILES[profile]) - enabled
    if missing:
        raise RuntimeError("running kernel lacks " + ", ".join(sorted(missing)))
    if profile != "stress" and profile + "=off" in cmdline.split():
        raise RuntimeError(profile + " disabled at boot")


def check_detector(profile):
    if profile == "stress":
        return
    verify_config(profile, kernel_config(), Path("/proc/cmdline").read_text())
    if profile == "lockdep":
        stats = Path("/proc/lockdep_stats").read_text()
        if not re.search(r"^\s*debug_locks:\s*1\s*$", stats, re.M):
            raise RuntimeError("lock validator inactive")
    if profile == "kcsan":
        stats = Path("/sys/kernel/debug/kcsan").read_text()
        if not re.search(r"^enabled:\s*1\s*$", stats, re.M):
            raise RuntimeError("KCSAN inactive")
    if profile in ("kasan", "kcsan"):
        symbols = subprocess.check_output(["nm", "-u", "build/ko/nv_char_fifo.ko"])
        prefix = b"__asan_" if profile == "kasan" else b"__tsan_"
        if prefix not in symbols:
            raise RuntimeError("no matching sanitizer instrumentation in FIFO module")


def drain(fd, log):
    first = None
    while True:
        try:
            record = os.read(fd, 65536)
        except BlockingIOError:
            break
        if not record:
            raise RuntimeError("kernel log closed")
        header, sep, payload = record.partition(b";")
        if not sep:
            raise RuntimeError("malformed kernel log record")
        # Ignore messages written by user space (non-zero syslog facility).
        if int(header.split(b",")[0]) >> 3:
            continue
        text = payload.decode(errors="replace")
        log.write(text)
        if not first and REPORT.search(text):
            first = text.splitlines()[0]
    log.flush()
    if first:
        raise RuntimeError("kernel report: " + first)


def run_stages(profile, rounds, folder, fd, log, report):
    for i in range(rounds + 1):
        stage = "fault" if i == 0 else f"round-{i}"
        cmd = ["python3", "tests/fault.py"] if not i else ["sh", "tests/smoke.sh"]
        print(f"[{i}/{rounds}] {stage}", flush=True)
        report["stage"] = stage
        log.write(f"\n--- {stage} ---\n")
        with (folder / (stage + ".log")).open("wb") as output:
            rc = subprocess.call(["timeout", "-k", "30", "180", *cmd],
                                 stdout=output, stderr=subprocess.STDOUT)
        report["exit_code"] = rc
        if rc == 124:
            report["timeout"] = True
        time.sleep(0.25)
        drain(fd, log)
        if rc:
            raise RuntimeError(f"{stage} exited {rc}, see {stage}.log")
        check_detector(profile)
        report["completed"] = i
    time.sleep(1)
    drain(fd, log)
    check_detector(profile)


def run(profile, rounds):
    if sys.platform != "linux" or os.geteuid():
        raise RuntimeError("run on Linux as root")
    os.chdir(ROOT)
    out = ROOT / "build" / "reports"
    out.mkdir(parents=True, exist_ok=True)
    folder = Path(tempfile.mkdtemp(prefix=profile + "-", dir=out))
    print("Report:", folder, flush=True)
    report = dict(profile=profile, kernel=os.uname().release, rounds=rounds,
                  completed=0, status="FAIL")
    try:
        check_detector(profile)
        with open("/dev/kmsg", "rb", buffering=0, opener=lambda path, flags:
                  os.open(path, flags | os.O_NONBLOCK)) as kmsg, \
                (folder / "kernel.log").open("w", encoding="utf8") as log:
            fd = kmsg.fileno()
            os.lseek(fd, 0, os.SEEK_END)
            run_stages(profile, rounds, folder, fd, log, report)
            report["status"] = "PASS"
    except (RuntimeError, OSError, subprocess.SubprocessError) as exc:
        report["error"] = str(exc)
        raise
    finally:
        (folder / "result.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"PASS: {profile}, fault recovery and {rounds} stress rounds")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("profile", choices=PROFILES)
    parser.add_argument("rounds", type=int, nargs="?", default=10)
    args = parser.parse_args()
    if not 1 <= args.rounds <= 10000:
        parser.error("rounds must be between 1 and 10000")
    try:
        run(args.profile, args.rounds)
    except (RuntimeError, OSError, subprocess.SubprocessError) as exc:
        sys.exit("FAIL: " + str(exc))
