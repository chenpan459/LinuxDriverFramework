"""Exercise the actual userspace ADC/PWM tools on temporary files only."""
from pathlib import Path
import subprocess
import tempfile
import unittest

BIN = Path(__file__).resolve().parents[1] / "build" / "bin"


class SysfsTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.base = Path(tmp.name)

    def invoke(self, name, success=True):
        result = subprocess.run([BIN / ("nv_test_" + name), self.base],
                                capture_output=True, text=True, timeout=5)
        self.assertEqual(result.returncode == 0, success, result.stdout + result.stderr)

    def test_adc_repeat(self):
        for channel in range(4):
            (self.base / f"in_voltage{channel}_raw").write_text(f"{1000 * (channel + 1)}\n")
        for _ in range(2):
            self.invoke("adc")
            self.assertEqual((self.base / "in_voltage0_raw").read_text(), "1000\n")

    def pwm(self, fail=False):
        channel = self.base / "pwm0"
        channel.mkdir()
        if fail:
            # A directory in place of the attribute forces the write to fail.
            (channel / "duty_cycle").mkdir()
        self.invoke("pwm", success=not fail)
        self.assertEqual((channel / "enable").read_text(), "0")
        self.assertEqual((self.base / "unexport").read_text(), "0")

    def test_pwm_success(self):
        self.pwm()

    def test_pwm_failure(self):
        self.pwm(fail=True)

    def test_pwm_busy(self):
        (self.base / "export").mkdir()
        self.invoke("pwm", success=False)
        self.assertFalse((self.base / "unexport").exists())


if __name__ == "__main__":
    unittest.main()
