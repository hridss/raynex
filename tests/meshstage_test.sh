#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
# 门禁只看：graphics/tools/direct/dsh/* graphics/tools/direct/tests/t_meshstage.py graphics/tools/direct/tests/t_mesh_guard.py graphics/tools/direct/tests/t_mesh_guard_run.m graphics/tools/direct/tests/dshfn.py graphics/tools/direct/tests/dsh_cmp/*
# NVN2 任务 / 网格包装单测（graphics/tools/direct/tests/t_meshstage.py；#1542 宿主自跑循环护栏 t_mesh_guard.py 在 GPU 上跑 1 个线程；要 Xcode 的 metal 编译器）：bash tests/meshstage_test.sh
[ "$(uname -s)" = Darwin ] && command -v xcrun > /dev/null || { echo "meshstage：要 macOS + Xcode（xcrun / Mac 框架 / Metal），本机 $(uname -s) 没跑（环境未就绪）"; exit 75; }   # 12-08 Linux 影子：需 Mac 声明
set -eu
R=$(cd "$(dirname "$0")/.." && pwd)
T=$(mktemp -d "${TMPDIR:-/tmp}/meshstage.XXXXXX")
trap 'rm -rf "$T"' EXIT
DN=${DOTNET:-dotnet}
# Tests use restored packages only; an empty local feed prevents network access.
mkdir "$T/feed"
"$DN" restore "$R/graphics/tools/direct/tests/dsh_cmp/dsh_cmp.csproj" --artifacts-path "$T/artifacts" --source "$T/feed" -p:NuGetAudit=false > "$T/build.log" 2>&1 || { cat "$T/build.log"; exit 1; }
"$DN" build "$R/graphics/tools/direct/tests/dsh_cmp/dsh_cmp.csproj" -c Release --no-restore --artifacts-path "$T/artifacts" -o "$T/bin" -p:UseSharedCompilation=false >> "$T/build.log" 2>&1 || { cat "$T/build.log"; exit 1; }
DOTNET="$DN" "${S2A_PY:-python3}" "$R/graphics/tools/direct/tests/t_meshstage.py" "$T/bin/dsh_cmp.dll"
DOTNET="$DN" "${S2A_PY:-python3}" "$R/graphics/tools/direct/tests/t_mesh_guard.py" "$T/bin/dsh_cmp.dll"
