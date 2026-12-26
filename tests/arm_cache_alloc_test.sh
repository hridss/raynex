#!/bin/bash
# 门禁覆盖：compat/tree/src/ARMeilleure/Translation/Cache/* tests/arm_cache_alloc/*
# ARMeilleure JIT 缓存分配器（CacheMemoryAllocator）的 64 位偏移（上游 0eb081f）：纯记账单测，约 30 秒。
#   分配 3 GB 级区间时偏移越过 int.MaxValue，偏移仍是非负且正确；bash tests/arm_cache_alloc_test.sh
set -u; H=$(cd "$(dirname "$0")/.." && pwd); T=$(mktemp -d)
MSBUILDDISABLENODEREUSE=1 env S2A_DOTNET_TIMEOUT_S=900 dotnet build "$H/tests/arm_cache_alloc/ArmCacheAllocTest.csproj" -c Release -o "$T/bin" -v quiet -nologo > "$T/build.log" 2>&1 || { tail -30 "$T/build.log"; rm -rf "$T"; exit 2; }
(cd "$T/bin" && timeout 120 dotnet S2A.ArmCacheAllocTest.dll); rc=$?
rm -rf "$T"; exit $rc
