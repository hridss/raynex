#!/bin/bash
# 编译《旷野之息》1.9.0 合作联机社区 Mod 为独立共享库（由通用宿主 s2a_mod_host_boot 按 S2A_MOD_PATH / docs/mods 装载）。
# 通用宿主不带任何游戏偏移；改这里只影响 Mod 自身。
set -eu
R=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$R/build/mods/botw_coop.dylib}
mkdir -p "$(dirname "$OUT")"
# 最低系统跟 App 声明一致（15.0；不写就随 SDK，是当前系统版本，出包的最低系统检查会判它高于声明）
# 合作核心及调用桥随插件链接。宿主仍可导出旧接口，新插件只通过描述符取得宿主提供的内存视图。
exec xcrun clang -dynamiclib -arch arm64 -O2 -fPIC -Wl,-exported_symbol,_s2a_mod_module_desc -Wl,-exported_symbol,_s2a_mod_filter_buttons_v1 \
  -mmacosx-version-min=15.0 \
  -I"$R/runtime/src" -I"$R/runtime/include" -I"$R/mods/botw_coop" \
  -I"$R/platform" -I"$R/runtime/third_party" \
  "$R"/runtime/src/s2a_coop_*.c "$R/runtime/src/s2a_mod_abi.c" \
  "$R/mods/botw_coop/adapter.c" "$R/mods/botw_coop/buddy_input.c" "$R/mods/botw_coop/hud.m" -fobjc-arc -framework AppKit -framework QuartzCore -o "$OUT"
