#!/bin/bash
# spirv-cross 命令行编成动态库在进程内跑（translator/spvc_inproc.py）：与命令行逐字节相同、出错不带走调用进程、多线程不串
# 门禁覆盖：translator/spvc_inproc.py translator/spvc_cli/* graphics/third_party/spirv_cross/* tests/spvc_inproc_test.py
[ "$(uname -s)" = Darwin ] && command -v xcrun > /dev/null || { echo "spvc_inproc：要 macOS + Xcode（xcrun / Mac 框架 / Metal），本机 $(uname -s) 没跑（环境未就绪）"; exit 75; }   # 12-08 Linux 影子：需 Mac 声明
set -eu
R=$(cd "$(dirname "$0")/.." && pwd)
PY=${S2A_PY:-${PY:-$HOME/.raynex/venv/bin/python3}}
exec "$PY" "$R/tests/spvc_inproc_test.py"
