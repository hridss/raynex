#!/bin/bash
# 门禁覆盖：graphics/tools/direct/dsh/*.cs graphics/tools/direct/tests/dsh_cmp/* graphics/tools/direct/tests/dshfn.py graphics/tools/direct/tests/t_max_threads.py
# 计算核线程数声明（S2A.Dsh DshCompiler.MaxThreads，#2118；经 dsh_cmp --fn max_threads 调）的改写一半：7 例线程组尺寸的改写结果与手写期望逐字相同。
#   只要 .NET，任何宿主都跑；期望源码交 Metal 编出管线上限由 tests/max_threads_test.sh 判（要 macOS + Xcode）
set -eu
H=$(cd "$(dirname "$0")/.." && pwd)
PY=${S2A_PY:-$HOME/.raynex/venv/bin/python3}; [ -x "$PY" ] || PY=python3   # 非 macOS 宿主没有这份 venv：只用标准库，系统 python3 即可
PYTHONDONTWRITEBYTECODE=1 "$PY" "$H/graphics/tools/direct/tests/t_max_threads.py"
