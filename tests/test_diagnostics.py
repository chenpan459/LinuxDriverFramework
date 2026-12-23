# SPDX-License-Identifier: GPL-2.0
import errno
import io
import unittest
import tempfile
from pathlib import Path
from unittest.mock import patch

import diagnostics as diag
import fault


class Diagnostics(unittest.TestCase):
    def test_require_profiles(self):
        for name in ("lockdep", "kasan", "kcsan"):
            config = (diag.ROOT / "tests" / (name + ".config")).read_text()
            if name == "lockdep":
                config += "CONFIG_LOCKDEP=y\n"  # selected by PROVE_LOCKING
            diag.verify_config(name, config, "")
            with self.assertRaises(RuntimeError):
                diag.verify_config(name, "", "")
            with self.assertRaises(RuntimeError):
                diag.verify_config(name, config, name + "=off")

    def test_inactive_lockdep(self):
        with patch.object(diag, "kernel_config", return_value="CONFIG_LOCKDEP=y\nCONFIG_PROVE_LOCKING=y"), \
                patch.object(diag.Path, "read_text", return_value=" debug_locks: 0\n"):
            with self.assertRaisesRegex(RuntimeError, "inactive"):
                diag.check_detector("lockdep")

    def test_instrumentation(self):
        with patch.object(diag, "kernel_config", return_value="CONFIG_KCSAN=y"), \
                patch.object(diag.Path, "read_text", return_value="enabled: 1\n"), \
                patch.object(diag.subprocess, "check_output", return_value=b"U __tsan_read8") as nm:
            diag.check_detector("kcsan")
            nm.return_value = b"U unrelated"
            with self.assertRaisesRegex(RuntimeError, "instrumentation"):
                diag.check_detector("kcsan")

    def test_kernel_reports(self):
        for text in (b"BUG: KASAN: invalid-access", b"BUG: KCSAN: data-race",
                     b"WARNING: possible circular locking dependency detected",
                     b"possible recursive locking detected", b"BUG: sleeping function"):
            stream = io.StringIO()
            with patch.object(diag.os, "read", side_effect=[
                    b"3,12,55,-;" + text, b"4,13,56,-;trace", BlockingIOError()]):
                with self.assertRaisesRegex(RuntimeError, "kernel report"):
                    diag.drain(5, stream)
            self.assertIn("trace", stream.getvalue())

    def test_userspace_messages_ignored(self):
        stream = io.StringIO()
        with patch.object(diag.os, "read", side_effect=[
                b"14,1,1,-;BUG: user log", b"6,2,2,-;module ready", BlockingIOError()]):
            diag.drain(5, stream)
        self.assertEqual(stream.getvalue(), "module ready")

    def test_lost_log_fails(self):
        with patch.object(diag.os, "read", side_effect=BrokenPipeError()):
            with self.assertRaises(BrokenPipeError):
                diag.drain(5, io.StringIO())

    def test_stage_sequence_and_timeout(self):
        for codes in ([0, 0, 0], [0, 124], [1]):
            report = {"completed": 0}
            with tempfile.TemporaryDirectory() as tmp, \
                    patch.object(diag.time, "sleep"), patch.object(diag, "drain"), \
                    patch.object(diag.subprocess, "call", side_effect=codes) as call:
                def run():
                    diag.run_stages("stress", 2, Path(tmp), 1, io.StringIO(), report)
                if codes[-1]:
                    with self.assertRaises(RuntimeError):
                        run()
                    self.assertEqual(report["completed"], 0)
                    if codes[-1] == 124:
                        self.assertTrue(report["timeout"])
                else:
                    run()
                    self.assertEqual(report["completed"], 2)
                self.assertEqual(call.call_count, len(codes))
                self.assertEqual(call.call_args_list[0].args[0][-1], "tests/fault.py")

    def test_fault_requires_exact_errno(self):
        def fail():
            raise OSError(errno.ENOMEM, "simulated")
        fault.expect_error(errno.ENOMEM, fail)
        with self.assertRaises(OSError):
            fault.expect_error(errno.EIO, fail)
        with self.assertRaises(RuntimeError):
            fault.expect_error(errno.ENOMEM, lambda: None)


if __name__ == "__main__":
    unittest.main()
