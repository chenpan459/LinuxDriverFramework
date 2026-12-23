# SPDX-License-Identifier: GPL-2.0
"""Print a GCC command for the target kernel, or leave non-GCC Kbuild alone."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys


def kernel_config(root):
    for name in ("include/config/auto.conf", ".config"):
        path = root / name
        if path.is_file():
            return dict(re.findall(r"^(CONFIG_\w+)=(.*)$",
                                   path.read_text(errors="replace"), re.M))
    return {}


def candidates(prefix, major, recorded):
    # An explicit prefix must never fall back to a native compiler.
    stems = [prefix + "gcc"]
    if not prefix and re.fullmatch(r"[\w.-]+-gcc(?:-\d+)?", recorded):
        stems.append(re.sub(r"-\d+$", "", recorded))
    if major:
        for stem in stems:
            yield f"{stem}-{major}"
    yield from stems
    if not prefix:
        yield "cc"
    versions = {}
    for stem in stems:
        directory, base = os.path.split(stem)
        for folder in ([directory] if directory else os.get_exec_path()):
            try:
                names = os.listdir(folder)
            except OSError:
                continue
            for name in names:
                if re.fullmatch(re.escape(base) + r"-\d+", name):
                    versions[os.path.join(directory, name)] = int(name.rsplit("-", 1)[1])
    yield from sorted(versions, key=lambda n: (abs(versions[n] - major), -versions[n]))


def probe(cc, flags):
    if not shutil.which(cc):
        raise ValueError("not found in PATH")

    def run(args):
        result = subprocess.run(
            [cc, *args, "-x", "c", "-"], input=b"int test;",
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=10)
        if result.returncode:
            detail = result.stderr.decode(errors="replace").strip()
            raise ValueError(detail or f"exit status {result.returncode}")
        return result.stdout

    macros = run(["-dM", "-E"])
    match = re.search(rb"^#define __GNUC__ (\d+)\r?$", macros, re.M)
    if not match or b"#define __clang__ " in macros:
        raise ValueError("not GCC")
    if flags:
        run([*flags, "-Werror", "-fsyntax-only"])
    return int(match[1])


def gcc_major(config):
    text = config.get("CONFIG_CC_VERSION_TEXT", "").strip('"')
    if config.get("CONFIG_CC_IS_CLANG") == "y" or "clang" in text.lower():
        return None
    major = int(config.get("CONFIG_GCC_VERSION") or 0) // 10000
    if not major:
        match = re.search(r"gcc-(\d+)\b|\b(\d+)\.\d+\.\d+", text)
        if match:
            major = int(match[1] or match[2])
    return major


def select(config, prefix):
    major = gcc_major(config)
    if major is None:
        return "kbuild"
    text = config.get("CONFIG_CC_VERSION_TEXT", "").strip('"')
    recorded = text.split(" ", 1)[0]
    flags = []
    for mode in ("ZERO", "PATTERN"):
        if config.get("CONFIG_INIT_STACK_ALL_" + mode) == "y":
            flags.append("-ftrivial-auto-var-init=" + mode.lower())
    options = {}
    rejected = []
    seen = set()
    for cc in candidates(prefix, major, recorded):
        if cc in seen:
            continue
        seen.add(cc)
        try:
            version = probe(cc, flags)
        except (OSError, ValueError, subprocess.TimeoutExpired) as exc:
            rejected.append(f"  {cc}: {exc}")
            continue
        if version is None:
            continue
        if not major or version == major:
            return cc
        options.setdefault(version, cc)
    if options:
        number = min(options, key=lambda n: (abs(n - major), -n))
        print(f"Kernel built with GCC {major}, trying {options[number]} "
              f"(GCC {number}). Compatibility is not guaranteed.", file=sys.stderr)
        return options[number]
    for message in rejected:
        print(message, file=sys.stderr)
    expected = prefix + "gcc" + (f"-{major}" if major else "")
    print(f"No usable GCC found. Install {expected} or specify CC=... "
          f"(required flags: {' '.join(flags) or 'none'}).", file=sys.stderr)
    return ""


if __name__ == "__main__":
    config = kernel_config(Path(sys.argv[1]))
    if sys.argv[2] == "--gcc-major":
        major = gcc_major(config)
        print("clang" if major is None else major)
        sys.exit(0)
    selected = select(config, sys.argv[2])
    if not selected:
        sys.exit(1)
    print(selected)
