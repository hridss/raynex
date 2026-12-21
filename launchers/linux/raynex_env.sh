#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# S2Arm Linux 作业环境（bundle_runtime_linux.py 拷成 <启动器目录>/Runtime/raynex_env.sh）。启动器起每个作业都先 source 它：
#   . "$S2A_UI_RUNTIME/raynex_env.sh" && cd "$S2A_UI_ENGINE" && python3 ...（launchers/windows/launcher/Protocol/EnvironmentProbe.cs Arguments）
# 路径只从本文件所在的 Runtime 推，不看调用方的当前目录。PATH 里的随包目录与作业层 pack/jobs/core.py LINUX_RUNTIME_PATH 同一份（单测核两处一致）。
set -eu
if [ -n "${S2A_UI_RUNTIME:-}" ]; then
    R=$(CDPATH= cd -- "$S2A_UI_RUNTIME/.." && pwd)
else
    R=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
fi
export S2A_ENGINE="$R/Engine"
export S2A_RUNTIME="$R/Runtime"
# 同 macOS / Windows：不读用户 site-packages，不设 PYTHONHOME（随包 Python 按自己的位置找 prefix；设错反而起不来）
unset PYTHONPATH PYTHONHOME 2>/dev/null || true
export PYTHONNOUSERSITE=1
export S2A_FONTS="$R/Fonts"
export S2A_BASH=/bin/bash
export PATH="$S2A_RUNTIME/python/bin:$S2A_RUNTIME/zstd:$PATH"
export PYTHONUTF8=1
export PYTHONDONTWRITEBYTECODE=1
export LC_ALL=C.UTF-8
