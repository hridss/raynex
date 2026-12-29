#!/bin/bash
# 站点核对离线回归：编译 botw_coop 共享库，再用夹具在假 main 段上跑 sites_verify 正例与反例（不碰真游戏、不上设备）。
# 用法：bash mods/botw_coop/tests/sites_verify_test.sh
set -eu
R=$(cd "$(dirname "$0")/../../.." && pwd)
OUT=${TMPDIR:-/tmp}/s2a-botw-sites.$$
trap 'rm -rf "$OUT"' EXIT
mkdir -p "$OUT"
bash "$R/mods/botw_coop/build.sh" "$OUT/botw_coop.dylib" > /dev/null
# 站点核对只走适配层自己的路径：库的其余外部符号（联机运行时）由适配层源码一起链上，避免 dlopen 时缺符号
xcrun clang -Ds2a_coop_net_prepare=fixture_unused_prepare -O1 -o "$OUT/sites_verify_fixture" -I"$R/runtime/src" -I"$R/mods/botw_coop" -I"$R/runtime/include" -I"$R/platform" -I"$R/runtime/third_party" "$R/mods/botw_coop/tests/sites_verify_fixture.c" $(ls "$R"/runtime/src/s2a_coop_*.c) "$R/runtime/src/s2a_mod_abi.c"
"$OUT/sites_verify_fixture" "$OUT/botw_coop.dylib" "$R/mods/botw_coop/manifest.json"

"$OUT/sites_verify_fixture" "$OUT/botw_coop.dylib" "$R/mods/botw_coop/manifest.json" install

xcrun clang -O1 -o "$OUT/gameplay_fixture" -I"$R/runtime/src" -I"$R/runtime/include" -I"$R/platform" \
    -I"$R/runtime/third_party" "$R/mods/botw_coop/tests/gameplay_fixture.c" "$R"/runtime/src/s2a_coop_*.c "$R/runtime/src/s2a_mod_abi.c"
"$OUT/gameplay_fixture"

xcrun clang -O1 -o "$OUT/visuals_test" "$R/mods/botw_coop/tests/visuals_test.c"
"$OUT/visuals_test"
xcrun clang -fobjc-arc -framework AppKit -framework QuartzCore -o "$OUT/hud_test" "$R/mods/botw_coop/tests/hud_test.m"
"$OUT/hud_test"
