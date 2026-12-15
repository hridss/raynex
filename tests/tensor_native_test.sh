#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
# 门禁覆盖：graphics/tools/direct/dsh/Tensor.cs graphics/tools/direct/dsh/Dsh.cs graphics/tools/direct/tests/t_tensor.py graphics/tools/direct/tests/tensor_run.m
[ "$(uname -s)" = Darwin ] && command -v xcrun > /dev/null || { echo "tensor_native：要 macOS + Xcode（xcrun / Mac 框架 / Metal），本机 $(uname -s) 没跑（环境未就绪）"; exit 75; }   # 12-08 Linux 影子：需 Mac 声明
set -eu
cd "$(dirname "$0")/.."
# 先编直连翻译库（t_tensor.py 经 dshfn 调 build/dsx/libdsx.dylib；干净树上没有，不依赖别的步先编过）
make -s -C graphics/dsx -j"${S2A_CPU_GATE:-6}" "$(pwd -P)/build/dsx/libdsx.dylib" > /dev/null 2>&1 || { echo "✗ libdsx.dylib 编不过"; exit 1; }
python3 graphics/tools/direct/tests/t_tensor.py
