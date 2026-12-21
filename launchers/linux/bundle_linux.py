#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Linux 启动器发版组装（同 launchers/windows/bundle_win.py，Linux 只出安卓包）：产出解压即用的目录，玩家机不装开发工具。
在 x86_64 Linux 出包机上（要的工具见 bundle_prepare_linux.py）：
  S2A_ANDROID_ENGINE_DIR=<安卓预编引擎目录> python3 launchers/linux/bundle_linux.py <目标> --tzdata <时区目录> --fonts <字体目录> --python <Python 安装根> [--zstd <zstd>]
S2A_ANDROID_ENGINE_DIR（android/tools/engine_template.py 出的目录，同 Windows 发版）必给：Linux 只出安卓包，引擎快照要收 android/、
带上通用 App 编译器身份；不给出的目录一款也出不了，直接判红。
产物（<目标> 不许已存在）：
  Raynex + Avalonia 原生库  启动器：与 Windows 同一个工程 launchers/windows/launcher/App/Raynex.csproj，
                          dotnet publish -c Release -r linux-x64（NativeAOT），不另存一份 Linux 工程
  Engine/                 引擎快照（同 Windows：bundle_engine.snapshot_files 挑仓库文件）+ Binaries/Prepare（bundle_prepare_linux 预编件 + Tzdata）+ engine.json
  Runtime/                随包运行时（bundle_runtime_linux.py：Python、zstd、raynex_env.sh、许可）
  Fonts/                  开源共享字体 7 份 .bfttf
  CommunityPatches/       社区补丁与金手指本地库快照（同 Windows）
  AppRun                  从终端直接起启动器的入口：source Runtime/raynex_env.sh 后执行 Raynex
  raynexctl、raynexctl.py   给玩家的 AI 用的命令行客户端（同 Windows 的 raynexctl.cmd）：用随包 Python 跑同一份 launchers/macos/raynexctl.py
不带 Shell/、Shell-tvOS/、ThirdParty/Impactor：Apple 的 Metal 编译工具只许在 Apple 电脑上用，Linux 不出 iPhone / iPad / Apple TV 包。
启动器作业请求：resources=<目标>、engineDir=<目标>/Engine（同 Windows）。时区、字体两样作为输入给进来，这里只核对后收入。
"""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "launchers/linux"))
sys.path.insert(0, str(ROOT / "launchers/windows"))
sys.path.insert(0, str(ROOT / "launchers/macos"))
import bundle_engine   # noqa: E402  文件挑选 / 源码指纹 / engine.json 写法只此一份
import bundle_prepare_linux   # noqa: E402
import bundle_runtime_linux   # noqa: E402
import bundle_win   # noqa: E402  引擎快照（单提交 Git 库算 git 值）与 Windows 同一个函数

LAUNCHER = ROOT / "launchers/windows/launcher/App/Raynex.csproj"   # Windows 与 Linux 共用的 Avalonia 工程，只此一份
APPRUN = '#!/bin/sh\nHERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)\nexport S2A_UI_RUNTIME="$HERE/Runtime"\n. "$HERE/Runtime/raynex_env.sh"\nexec "$HERE/Raynex" "$@"\n'
S2ARMCTL = '#!/bin/sh\nHERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)\nexec "$HERE/Runtime/python/bin/python3" -X utf8 -B -I "$HERE/raynexctl.py" "$@"\n'


def say(m): print(m, flush=True)


def launcher(target, dn):
    """共用启动器工程发 linux-x64（NativeAOT）到 <目标>/：只收 Raynex 与 Avalonia 的原生库、许可，不收调试符号"""
    stage = ROOT / "build/linux/launcher"
    shutil.rmtree(stage, ignore_errors=True)
    bundle_prepare_linux.run([dn, "publish", LAUNCHER, "-c", "Release", "-nologo", "-r", "linux-x64", "-p:UseSharedCompilation=false", "-o", stage], "launcher.log")
    if not (stage / "Raynex").is_file():
        raise SystemExit(f"【红】dotnet publish 没出 {stage / 'Raynex'}")
    for item in stage.iterdir():
        if item.suffix in (".dbg", ".pdb"):
            continue
        shutil.copytree(item, target / item.name) if item.is_dir() else shutil.copy2(item, target / item.name)
    shutil.rmtree(stage, ignore_errors=True)


def bundle(target, tzdata, fonts, python, zstd=None):
    target = Path(target).resolve()
    if target.exists():
        raise SystemExit(f"【红】{target} 已存在：换个空目标，不混旧件")
    tzdata, fonts = Path(tzdata), Path(fonts)
    if not (tzdata / "output").is_dir() or not any((tzdata / "output").iterdir()):
        raise SystemExit(f"【红】时区目录 {tzdata} 要有非空 output/（services/systemdata/make_tzdata.sh --bundle-to 出）")
    bft = sorted(fonts.glob("*.bfttf"))
    if len(bft) != 7:
        raise SystemExit(f"【红】字体目录 {fonts} 要有 7 份 .bfttf（现 {len(bft)} 份；pack/fonts/make_open_fonts.py 出）")
    if not os.environ.get(bundle_engine.ANDROID_ENGINE_ENV):
        raise SystemExit(f"【红】没给 {bundle_engine.ANDROID_ENGINE_ENV}：Linux 只出安卓包，引擎快照不收 android/ 就一款也出不了（android/tools/engine_template.py 出的目录）")
    engine = target / "Engine"
    fingerprint = bundle_engine.source_fingerprint(ROOT)
    say(f"[组装] 引擎快照：{bundle_win.snapshot(engine)} 个文件")
    say("[组装] 预编件"); bundle_prepare_linux.bundle(engine)
    bundle_engine.bundle_android_engine(engine); say("[组装] 安卓通用 App 编译器身份 → Engine/Binaries/Android/engine/identity.json")
    shutil.copytree(tzdata, engine / "Binaries/Prepare/Tzdata")
    identity = bundle_engine.seal_snapshot(engine, fingerprint)
    say(f"[组装] engine.json：{identity[:16]}")
    say("[组装] 启动器"); launcher(target, os.environ["DOTNET"])   # bundle_prepare_linux.bundle 已把钉版 SDK 设进 DOTNET
    say("[组装] 随包运行时"); bundle_runtime_linux.main([str(target), "--python", str(python), *(["--zstd", str(zstd)] if zstd else [])])
    (target / "Fonts").mkdir()
    for f in bft:
        shutil.copy2(f, target / "Fonts" / f.name)
    sys.path.insert(0, str(ROOT / "tools")); import patch_pack
    why = patch_pack.stage_snapshot(str(target / "CommunityPatches"))
    say("[组装] 社区补丁快照：" + ("已放进 CommunityPatches" if not why else f"🟡 {why}，本版启动器不带本地补丁库"))
    (target / "AppRun").write_text(APPRUN, encoding="utf-8"); (target / "AppRun").chmod(0o755)
    shutil.copy2(ROOT / "launchers/macos/raynexctl.py", target / "raynexctl.py")   # 同 bundle_win.py：客户端只此一份
    (target / "raynexctl").write_text(S2ARMCTL, encoding="utf-8"); (target / "raynexctl").chmod(0o755)
    size = sum(p.stat().st_size for p in target.rglob("*") if p.is_file() and not p.is_symlink())
    say(f"🟢 Linux 启动器目录 → {target}（{size / 2**30:.2f} GB）")
    return identity


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("target"); ap.add_argument("--tzdata", required=True); ap.add_argument("--fonts", required=True)
    ap.add_argument("--python", required=True, help="Python 3.12 安装根（见 bundle_runtime_linux.py）"); ap.add_argument("--zstd")
    a = ap.parse_args(argv)
    bundle(a.target, a.tzdata, a.fonts, a.python, a.zstd)
    return 0


if __name__ == "__main__":
    sys.exit(main())
