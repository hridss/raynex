#!/bin/bash
# 门禁覆盖：compat/tree/src/Ryujinx.Graphics.Shader/Translation/Optimizations/GlobalToStorage.cs graphics/tools/direct/dsh/*.cs graphics/tools/direct/tests/dsh_cmp/* graphics/tools/direct/tests/dshfn.py graphics/tools/direct/tests/t_gmem_maxwell.py graphics/dsx/*
# Maxwell 着色器里追不到存储缓冲的全局访存走内存池表、不再整条删掉（#2320，compat 补丁 raw-gmem-maxwell）
# 翻译要进程内 SPIRV-Cross 与加固（libdsx.dylib）：同 ampere_isa_test.sh 先编它（门禁的树里没有现成的）
# 耗时（11-28 门禁实测 74 秒，超 60 秒预算的原因）：几乎全在两步构建——libdsx.dylib（门禁的树里没有，make 增量）与 dsh_cmp 的 dotnet build
#   （dshfn.dll()，按源码摘要增量，持 build/dsh_batch 锁）；两步都已有产物时整份 12.8 秒（11-28 Mac 实机实测，含 dotnet 起进程与翻译）。两步都是翻译器单测的公共前置，同 ampere_isa_test 一样不能省。
[ "$(uname -s)" = Darwin ] && command -v xcrun > /dev/null || { echo "gmem_maxwell：要 macOS + Xcode（xcrun / Mac 框架 / Metal），本机 $(uname -s) 没跑（环境未就绪）"; exit 75; }   # 12-08 Linux 影子：需 Mac 声明
set -u
H=$(cd "$(dirname "$0")/.." && pwd); T=$(mktemp -d "${TMPDIR:-/tmp}/gmem_maxwell.XXXXXX"); trap 'rm -rf "$T"' EXIT
make -s -C "$H/graphics/dsx" -j"${S2A_CPU_GATE:-6}" "$H/build/dsx/libdsx.dylib" > "$T/make.log" 2>&1 || { echo "✗ t_gmem_maxwell：libdsx.dylib 编不过：$(grep -m1 error "$T/make.log" | cut -c1-200)"; exit 1; }
PY=${S2A_PY:-$HOME/.raynex/venv/bin/python3}
DSX_LIB="$H/build/dsx/libdsx.dylib" PYTHONDONTWRITEBYTECODE=1 "$PY" "$H/graphics/tools/direct/tests/t_gmem_maxwell.py"
