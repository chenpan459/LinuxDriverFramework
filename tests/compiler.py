"""Regression tests for kernel GCC selection without installing toolchains."""
from contextlib import redirect_stderr
import io
from pathlib import Path
import runpy
import tempfile
import unittest
from unittest.mock import patch
from subprocess import CompletedProcess

script = Path(__file__).resolve().parents[1] / "scripts" / "select_cc.py"
api = runpy.run_path(str(script))
select = api["select"]
config = {"CONFIG_GCC_VERSION": "120300", "CONFIG_CC_IS_GCC": "y"}


class CompilerTests(unittest.TestCase):
    def choose(self, versions, prefix="", settings=config):
        calls = []

        def probe(cc, flags):
            calls.append((cc, flags))
            return versions.get(cc)

        with patch.dict(select.__globals__, {"probe": probe}), \
                patch("os.listdir", return_value=list(versions)), \
                redirect_stderr(io.StringIO()):
            result = select(settings, prefix)
        return result, calls

    def test_probe(self):
        with patch("shutil.which", return_value="gcc"), patch("subprocess.run") as run:
            run.return_value.returncode = 0
            run.return_value.stdout = b"#define __GNUC__ 12\r\n"
            self.assertEqual(api["probe"]("gcc", []), 12)
            run.side_effect = [
                CompletedProcess([], 0, b"#define __GNUC__ 11\n"),
                CompletedProcess([], 1, b"", b"unsupported option"),
            ]
            with self.assertRaisesRegex(ValueError, "unsupported option"):
                api["probe"]("gcc", ["-ftrivial-auto-var-init=zero"])

    def test_triplet_fallback(self):
        settings = dict(config, CONFIG_CC_VERSION_TEXT="x86_64-linux-gnu-gcc-12")
        cc = "x86_64-linux-gnu-gcc-13"
        self.assertEqual(self.choose({cc: 13}, settings=settings)[0], cc)

    def test_missing(self):
        with patch("shutil.which", return_value=None):
            with self.assertRaisesRegex(ValueError, "not found in PATH"):
                api["probe"]("gcc-12", [])

    def test_exact(self):
        self.assertEqual(self.choose({"gcc": 11, "gcc-12": 12})[0], "gcc-12")

    def test_unversioned(self):
        self.assertEqual(self.choose({"gcc": 12})[0], "gcc")

    def test_closest(self):
        self.assertEqual(self.choose({"gcc": 10, "gcc-13": 13})[0], "gcc-13")

    def test_cross(self):
        prefix = "aarch64-linux-gnu-"
        self.assertEqual(self.choose({"gcc": 12}, prefix)[0], "")
        self.assertEqual(self.choose({prefix + "gcc": 12}, prefix)[0], prefix + "gcc")

    def test_config(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / ".config").write_text('CONFIG_CC_VERSION_TEXT="x86_64-linux-gnu-gcc-12 (Ubuntu) 12.3.0"\n')
            settings = api["kernel_config"](root)
            self.assertEqual(self.choose({"gcc-12": 12}, settings=settings)[0], "gcc-12")
            folder = root / "include/config"
            folder.mkdir(parents=True)
            (folder / "auto.conf").write_text("CONFIG_CC_IS_CLANG=y\n")
            self.assertEqual(select(api["kernel_config"](root), ""), "kbuild")

    def test_no_compiler(self):
        settings = dict(config, CONFIG_INIT_STACK_ALL_ZERO="y")
        result, calls = self.choose({}, settings=settings)
        self.assertEqual(result, "")
        self.assertIn("-ftrivial-auto-var-init=zero", calls[0][1])


if __name__ == "__main__":
    unittest.main()
