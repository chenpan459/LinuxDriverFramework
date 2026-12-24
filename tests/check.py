"""Check the source tree and Kbuild inputs without loading modules."""
from pathlib import Path
import re
import shutil
import subprocess

root = Path(__file__).resolve().parents[1]


def read(path):
    return path.read_text(encoding="utf-8")


def require(ok, msg):
    if not ok:
        raise SystemExit(msg)


dirs = re.search(r"^SUBDIRS := (.+)$", read(root / "Makefile"), re.M)[1].split()
found = {p.parent.name for p in root.glob("*/Makefile")
         if p.parent.name not in ("app", "dts")}
require(set(dirs) == found and len(dirs) == len(found), "SUBDIRS mismatch")
modules = set()
sources = set()
apps = set()
for d in dirs:
    base = root / d
    mk = read(base / "Makefile")
    require((base / "README.md").is_file(), d)
    require(not any(p.is_dir() for p in base.iterdir()), f"{d}: nested directory")
    for kind, names in (("modules", modules), ("apps", apps)):
        match = re.search(rf"^{kind}_{d} := (.+)$", mk, re.M)
        require(match, f"{d}: missing {kind}")
        for name in match[1].split():
            require(name not in names, f"duplicate {name}")
            names.add(name)
            if kind == "apps":
                continue
            rule = re.search(rf"^{name}-y := (.+)$", mk, re.M)
            for obj in (rule[1].split() if rule else [name + ".o"]):
                source = (base / obj).with_suffix(".c")
                require(source.is_file(), f"missing {source}")
                require(source not in sources, f"duplicate object {source}")
                sources.add(source)
    require(set(base.glob("*.c")) <= sources, f"{d}: unbuilt C file")
    require(f"$(modules_{d})" in mk, f"{d}: missing obj-m list")

programs = [p.stem for p in (root / "app").iterdir() if p.suffix in (".c", ".sh")]
require(set(programs) == apps and len(programs) == len(apps), "app list mismatch")
for p in (root / "app").glob("*.sh"):
    for name in re.findall(r"^(?:MOD=|load_module )(nv_\w+)", read(p), re.M):
        require(name in modules, f"{p}: unknown module {name}")

code = "\n".join(map(read, sources))
overlays = list((root / "dts").glob("*.dtso"))
require(overlays, "no overlays")
for path in overlays:
    dt = read(path)
    match = re.search(r'compatible = "([^"]+)"', dt)
    require(match and f'"{match[1]}"' in code, f"{path}: no driver match")
    require('status = "disabled"' in dt, f"{path}: example enabled")
require("driver.of_match_table = drv->of_match_table" in
        read(root / "i2c/nv_i2c.c"), "I2C OF table missing")
for path in (root / "tests").glob("*.py"):
    compile(read(path), str(path), "exec")
for path in sources:
    for header in re.findall(r'^#include "([^"]+)"', read(path), re.M):
        require((path.parent / header).is_file(), f"{path}: missing {header}")
shell = shutil.which("sh")
if shell:
    subprocess.run([shell, "-n"], input=read(root / "build.sh").encode(), check=True)
    for folder in ("app", "scripts", "tests"):
        for path in (root / folder).glob("*.sh"):
            subprocess.run([shell, "-n"], input=read(path).encode(),
                           cwd=root, check=True)
else:
    print("SKIP: sh unavailable")

# SDIO is an optional nested bus extension rather than one of the 15 root
# subsystems. Keep its sources, object list and shell test in this lint pass
# without making MMC/SDIO a prerequisite of the default build.
sdio = root / "bus" / "sdio"
sdio_driver = sdio / "driver"
sdio_sources = [sdio_driver / "core/nv_sdio.c",
                sdio_driver / "modules/nv_sdio_demo.c"]
require((sdio / "Makefile").is_file(), "SDIO Makefile missing")
require((sdio_driver / "Makefile").is_file(), "SDIO driver Makefile missing")
require(all(path.is_file() for path in sdio_sources), "SDIO source missing")
sdio_mk = read(sdio_driver / "Makefile")
require("nv_sdio_demo-y := modules/nv_sdio_demo.o core/nv_sdio.o" in sdio_mk,
        "SDIO object list missing")
if shell:
    for path in (sdio / "app").glob("*.sh"):
        subprocess.run([shell, "-n"], input=read(path).encode(),
                       cwd=root, check=True)
print(f"PASS: {len(dirs)} subsystems, {len(modules)} modules, "
      f"{len(sources)} C sources, {len(apps)} apps, {len(overlays)} overlays")
