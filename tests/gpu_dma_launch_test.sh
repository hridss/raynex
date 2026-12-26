#!/bin/bash
# 门禁覆盖：compat/tree/src/Ryujinx.Graphics.Gpu/Engine/Dma/DmaClass.cs tests/gpu_dma_launch/*
# DMA launch 语义（上游 3ab1e5 合入后）：DataTransferType.None 只同步不拷贝；remap 目标分量全为同一常量时按分量数填充。
#   真 GpuContext / MemoryManager / BufferCache / 物理内存 + 桩渲染器：bash tests/gpu_dma_launch_test.sh（约 1–3 分钟，首编 Ryujinx.Graphics.Gpu）
set -u; H=$(cd "$(dirname "$0")/.." && pwd); T=$(mktemp -d)
MSBUILDDISABLENODEREUSE=1 env S2A_DOTNET_TIMEOUT_S=900 dotnet build "$H/tests/gpu_dma_launch/GpuDmaLaunchTest.csproj" -c Release -o "$T/bin" -v quiet -nologo > "$T/build.log" 2>&1 || { tail -30 "$T/build.log"; rm -rf "$T"; exit 2; }
(cd "$T/bin" && timeout 120 dotnet S2A.GpuDmaLaunchTest.dll); rc=$?
rm -rf "$T"; exit $rc
