#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Build the Linux launcher's relocatable Runtime/ directory.

  python3 launchers/linux/bundle_runtime_ios.py <目标> --python <Python 安装根> [--zstd <目录>]

The target is an existing empty directory; the result is::

  Runtime/python/          a copy of the selected Python installation
  Runtime/zstd/            zstd + libzstd (optional; system zstd can be used instead)
  Runtime/raynex_env.sh     the job environment (from launchers/linux/launcher/Runtime)
  Runtime/versions.json
  Runtime/licenses/        third-party licence texts found in the source trees

Linux distributions differ; a Python built for the same glibc family is
required.  A python-build-standalone / distro Python root works as long as
``bin/python3`` and ``lib/pythonX.Y`` live under the given root.
"""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
ENV_SCRIPT = ROOT / "launchers/linux/launcher/Runtime/raynex_env.sh"
ZSTD_WANT = "1.5.7"   # 与 pack/orch/stages.py 的 LAYOUT_ZSTD 同一版：布局阶段硬核版本，别的版本直接停单


def say(message: str) -> None:
    print(message, flush=True)


def copy_tree(source: Path, destination: Path) -> None:
    if destination.exists():
        shutil.rmtree(destination)
    shutil.copytree(source, destination, symlinks=True)


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("target", type=Path)
    parser.add_argument("--python", type=Path, required=True)
    parser.add_argument("--zstd", type=Path)
    parser.add_argument("--force", action="store_true")
    args = parser.parse_args(argv)
    target = args.target.resolve()
    if target.exists() and any(target.iterdir()):
        if not args.force:
            print(f"error: {target} is not empty (use --force)", file=sys.stderr)
            return 2
        shutil.rmtree(target)
    target.mkdir(parents=True, exist_ok=True)
    runtime = target / "Runtime"
    runtime.mkdir()
    python = args.python.resolve()
    if not (python / "bin/python3").exists():
        print(f"error: {python} has no bin/python3", file=sys.stderr)
        return 2
    say(f"[Runtime] Python ← {python}")
    copy_tree(python, runtime / "python")
    zstd = args.zstd or (Path(shutil.which("zstd")) if shutil.which("zstd") else None)
    if zstd:
        zstd = Path(zstd)
        if zstd.is_dir():
            zstd = zstd / "zstd"
        if zstd.is_file():
            version = subprocess.run([str(zstd), "--version"], capture_output=True, text=True).stdout.strip()
            if not re.search(rf"\bv{re.escape(ZSTD_WANT)}\b", version):
                raise SystemExit(f"error: zstd {zstd} is {version or 'unknown'}, layout needs {ZSTD_WANT} "
                                 f"(install zstd {ZSTD_WANT} and put it on PATH, or pass --zstd <path>)")
            say(f"[Runtime] zstd ← {zstd}")
            (runtime / "zstd").mkdir()
            shutil.copy2(zstd, runtime / "zstd/zstd")
            (runtime / "zstd/zstd").chmod(0o755)
            license_file = zstd.parent / "LICENSE"
            if license_file.is_file():
                shutil.copy2(license_file, runtime / "zstd/LICENSE")
        else:
            say(f"[Runtime] zstd: {zstd} 不是可执行文件，不随包（使用系统 zstd）")
    else:
        say("[Runtime] zstd: 不随包（使用系统 zstd）")
    shutil.copy2(ENV_SCRIPT, runtime / "raynex_env.sh")
    (runtime / "raynex_env.sh").chmod(0o755)
    licenses = runtime / "licenses"
    licenses.mkdir()
    for name, path in (("Python-LICENSE.txt", python / "LICENSE"), ("zstd-LICENSE", (runtime / "zstd" / "LICENSE") if (runtime / "zstd").exists() else None)):
        if path and Path(path).is_file():
            shutil.copy2(path, licenses / name)
    versions = {
        "python": subprocess.run([str(python / "bin/python3"), "--version"], capture_output=True, text=True).stdout.strip(),
        "zstd": subprocess.run([str(runtime / "zstd/zstd"), "--version"], capture_output=True, text=True).stdout.strip() if (runtime / "zstd" / "zstd").exists() else "",
    }
    (runtime / "versions.json").write_text(json.dumps(versions, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    say(f"[Runtime] 🟢 {runtime}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
