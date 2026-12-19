#!/bin/bash
# 门禁覆盖：graphics/tools/direct/dsh/*.cs graphics/tools/direct/tests/dsh_cmp/* graphics/tools/direct/tests/dshfn.py graphics/tools/direct/tests/t_dsh_mulext.py
# 标量宽乘法离开 SPIRV-Cross 的 optnone 模板（S2A.Dsh DshCompiler.MulExtended，照 nxnative（MIT）；经 dsh_cmp --fn mul_extended 调，GPU 对拍 64 位乘积）
[ "$(uname -s)" = Darwin ] && command -v xcrun > /dev/null || { echo "dsh_mulext：要 macOS + Xcode（xcrun / Mac 框架 / Metal），本机 $(uname -s) 没跑（环境未就绪）"; exit 75; }   # 12-08 Linux 影子：需 Mac 声明
set -eu
H=$(cd "$(dirname "$0")/.." && pwd)
PY=${S2A_PY:-$HOME/.raynex/venv/bin/python3}
PYTHONDONTWRITEBYTECODE=1 "$PY" "$H/graphics/tools/direct/tests/t_dsh_mulext.py"
