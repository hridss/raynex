#!/bin/bash
# 门禁覆盖：graphics/tools/direct/tests/t_max_threads.py
# 计算核线程数声明（S2A.Dsh DshCompiler.MaxThreads，#2118）的 Metal 一半：512 那例的期望源码真交 Metal 编译核管线，上限 = 512（声明被编译器认了、位置对）。
#   改写结果与期望逐字相同由 tests/max_threads_rewrite_test.sh 判（只要 .NET，任何宿主都跑）；本支要 macOS + Xcode，缺了退 75（环境未就绪）
set -eu
H=$(cd "$(dirname "$0")/.." && pwd)
[ "$(uname -s)" = Darwin ] && command -v xcrun > /dev/null || { echo "max_threads：Metal 真编译要 macOS + Xcode，本机 $(uname -s) 没跑（环境未就绪）"; exit 75; }
PY=${S2A_PY:-$HOME/.raynex/venv/bin/python3}
PYTHONDONTWRITEBYTECODE=1 "$PY" "$H/graphics/tools/direct/tests/t_max_threads.py" --metal
