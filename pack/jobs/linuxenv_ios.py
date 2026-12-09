# SPDX-License-Identifier: Apache-2.0
"""Read-only Linux packaging inventory for the Linux launcher.

The launcher calls this before it starts an export.  It only observes the
host; it never downloads, installs or changes a setting.  The Apple Metal
toolchain is optional to *install* but required for the offline-shader path,
so a missing toolchain keeps `ready` false and the launcher shows the
one-click setup page instead of silently producing a package without shaders.

  python3 pack/jobs/linuxenv.py --json --request request.json
"""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
ZSTD_WANT = "1.5.7"
TOOLCHAIN_DEFAULT = Path.home() / ".local/share/S2Arm/metal/toolchain"
APPLE_DOWNLOAD = "https://developer.apple.com/download/all/?q=metal%20toolchain"


def _text(value) -> str:
    return str(value)


def _item(id: str, name: str, status: str, message: str, *, source: str, code=None,
          action=None, url=None, blocking=None, detected=None) -> dict:
    return {
        "id": id,
        "name": name,
        "status": status,
        "message": _text(message),
        "source": _text(source),
        "code": code,
        "action": action,
        "url": url,
        "blocking": bool(status != "ok" if blocking is None else blocking),
        "detected": detected,
    }


def _toolchain() -> Path:
    return Path(os.environ.get("S2A_METAL_TOOLCHAIN") or TOOLCHAIN_DEFAULT)


def _darling() -> str | None:
    install = Path(os.environ.get("S2A_DARLING_INSTALL") or Path.home() / ".local/share/S2Arm/darling")
    launcher = install / "bin/darling-run"
    if launcher.is_file() and (install / "libexec/darling").is_dir():
        return str(launcher)
    return shutil.which("darling-run")


def _free_bytes(path: Path) -> int:
    probe = path
    while not probe.exists() and probe != probe.parent:
        probe = probe.parent
    try:
        return shutil.disk_usage(probe).free
    except OSError:
        return 0


def _fonts() -> Path | None:
    value = os.environ.get("S2A_FONTS")
    return Path(value) if value else None


def _check(request: dict) -> list[dict]:
    checks: list[dict] = []
    system = platform.system()
    machine = platform.machine()
    checks.append(_item(
        "host", "Linux 64 位宿主",
        "ok" if system == "Linux" and machine in ("x86_64", "amd64") else "mismatch",
        f"{system} / {machine}（离线着色器只支持 x86_64 Linux）",
        source="platform", code=None if system == "Linux" and machine in ("x86_64", "amd64") else "host_mismatch",
        blocking=True))

    good_python = sys.version_info >= (3, 12)
    checks.append(_item(
        "python", "Python", "ok" if good_python else "mismatch",
        f"{platform.python_version()}（要 ≥ 3.12）", source="sys.version", blocking=True))

    darling = _darling()
    checks.append(_item(
        "darling", "Darling（运行 Apple Metal 工具）",
        "ok" if darling else "missing",
        f"{darling}" if darling else "没找到 darling-run（bin/darling-run + libexec/darling）；离线着色器需要 Darling standalone",
        source="S2A_DARLING_INSTALL / PATH", code=None if darling else "tool_missing",
        action=None if darling else "安装 Linux 版的 Darling standalone（AppImage 自带）",
        blocking=True, detected=darling))

    root = _toolchain()
    metal = root / "bin" / "metal"
    air = root / "bin" / "air-lld"
    ready_metal = metal.is_file() and air.is_file()
    checks.append(_item(
        "metal", "Apple Metal 工具链",
        "ok" if ready_metal else "missing",
        f"{root}" if ready_metal else f"{root} 里没有 metal / air-lld；需要下载 Apple Metal Toolchain",
        source="S2A_METAL_TOOLCHAIN", code=None if ready_metal else "tool_missing",
        action=None if ready_metal else "在设置里点“下载并安装离线着色器”，自动下载",
        url=None if ready_metal else APPLE_DOWNLOAD,
        blocking=True, detected=str(root)))

    shell = Path(request.get("shell") or os.environ.get("S2A_SHELL") or "")
    shell_ok = bool(shell) and (shell / "manifest.json").is_file() and (shell / "root").is_dir()
    checks.append(_item(
        "shell", "预编 iOS 壳", "ok" if shell_ok else "missing",
        str(shell) if shell_ok else "没有 manifest.json / root/；需要随应用带的 Shell/",
        source="request.shell / S2A_SHELL", code=None if shell_ok else "tool_missing",
        blocking=True, detected=str(shell) if shell else None))

    fonts = _fonts()
    bfttf = sorted(fonts.glob("*.bfttf")) if fonts and fonts.is_dir() else []
    checks.append(_item(
        "fonts", "共享字体", "ok" if len(bfttf) == 7 else "missing",
        f"{len(bfttf)} 份 .bfttf（要 7 份）", source="S2A_FONTS", blocking=True))

    zstd = shutil.which("zstd")
    version = ""
    if zstd:
        try:
            version = subprocess.run([zstd, "--version"], capture_output=True, text=True, timeout=10).stdout.strip()
        except (OSError, subprocess.TimeoutExpired):
            version = ""
    checks.append(_item(
        "zstd", "zstd 命令行", "ok" if version and re.search(rf"\bv{re.escape(ZSTD_WANT)}\b", version) else "mismatch",
        version or "PATH 上没有 zstd", source="PATH", blocking=False))

    target = Path(request.get("targetDir") or "")
    if target:
        free = _free_bytes(target)
        need = int(request.get("requiredFreeBytes") or 0)
        status = "ok"
        if need and free < need:
            status = "mismatch"
        checks.append(_item(
            "disk", "磁盘空间", status,
            f"可用 {free} 字节" + (f"，需要 {need} 字节" if need else ""),
            source="shutil.disk_usage", code=None if status == "ok" else "disk_full",
            blocking=bool(need and free < need)))
    return checks


def check(request: dict) -> dict:
    checks = _check(request)
    return {"schema": 1, "ready": all(c["status"] == "ok" for c in checks if c["blocking"]), "checks": checks}


def _request(path: str) -> dict:
    data = json.loads(Path(path).read_text(encoding="utf-8"))
    if not isinstance(data, dict) or data.get("schema", 1) != 1:
        raise ValueError("unsupported request schema")
    return data


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--json", action="store_true")
    parser.add_argument("--request")
    args = parser.parse_args(argv)
    try:
        request = _request(args.request) if args.request else {}
        report = check(request)
    except (OSError, ValueError, json.JSONDecodeError) as error:
        report = {"schema": 1, "ready": False, "checks": [],
                  "error": {"code": "invalid_request", "message": str(error)}}
        print(json.dumps(report, ensure_ascii=False))
        return 2
    print(json.dumps(report, ensure_ascii=False))
    return 0 if report["ready"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
