#!/bin/bash
# 站点核对离线回归：编译 botw_coop 共享库，再用夹具在假 main 段上跑 sites_verify 正例与反例（不碰真游戏、不上设备）。
# 用法：bash mods/botw_coop/tests/sites_verify_test.sh
set -euo pipefail
R=$(cd "$(dirname "$0")/../../.." && pwd)
OUT=${TMPDIR:-/tmp}/s2a-botw-sites.$$
trap 'rm -rf "$OUT"' EXIT
mkdir -p "$OUT"
bash "$R/mods/botw_coop/build.sh" "$OUT/botw_coop.dylib" > /dev/null
# 宿主只给 API v2 的内存视图。装载夹具不链接合作核心或调用桥，避免掩盖插件的漏链。
lib="$OUT/botw_coop.dylib"
codesign --verify --strict "$lib"
nm -uj "$lib" > "$OUT/imports"
if grep -q '^_s2a_' "$OUT/imports"; then
    echo "FAIL: 插件仍依赖 $(grep -c '^_s2a_' "$OUT/imports") 个宿主符号" >&2
    exit 1
fi
test "$(nm -gjU "$lib" | LC_ALL=C sort)" = "_s2a_mod_filter_buttons_v1
_s2a_mod_module_desc"
buttons="$R/mods/botw_coop/buddy_input.c"
xcrun clang -Wall -Wextra -Werror -o "$OUT/buddy_input" "$buttons" "$R/mods/botw_coop/tests/buddy_input_test.c"
"$OUT/buddy_input"
xcrun clang -O1 -o "$OUT/sites_verify_fixture" -I"$R/runtime/src" -I"$R/mods/botw_coop" \
    "$R/mods/botw_coop/tests/sites_verify_fixture.c"
"$OUT/sites_verify_fixture" "$OUT/botw_coop.dylib" "$R/mods/botw_coop/manifest.json"

"$OUT/sites_verify_fixture" "$OUT/botw_coop.dylib" "$R/mods/botw_coop/manifest.json" install

xcrun clang -O1 -o "$OUT/gameplay_fixture" -I"$R/runtime/src" -I"$R/runtime/include" -I"$R/platform" \
    -I"$R/runtime/third_party" "$R/mods/botw_coop/tests/gameplay_fixture.c" "$R"/runtime/src/s2a_coop_*.c "$R/runtime/src/s2a_mod_abi.c" "$buttons"
"$OUT/gameplay_fixture"

xcrun clang -O1 -o "$OUT/pose_fixture" -I"$R/runtime/src" -I"$R/runtime/include" -I"$R/platform" \
    -I"$R/runtime/third_party" "$R/mods/botw_coop/tests/pose_fixture.c" "$R"/runtime/src/s2a_coop_*.c "$R/runtime/src/s2a_mod_abi.c" "$buttons"
"$OUT/pose_fixture"

xcrun clang -O1 -o "$OUT/lifecycle_fixture" -I"$R/runtime/src" -I"$R/runtime/include" -I"$R/platform" \
    -I"$R/runtime/third_party" "$R/mods/botw_coop/tests/lifecycle_fixture.c" "$R"/runtime/src/s2a_coop_*.c "$R/runtime/src/s2a_mod_abi.c" "$buttons"
"$OUT/lifecycle_fixture"

xcrun clang -O1 -o "$OUT/visuals_test" "$R/mods/botw_coop/tests/visuals_test.c"
"$OUT/visuals_test"
xcrun clang -fobjc-arc -framework AppKit -framework QuartzCore -o "$OUT/hud_test" "$R/mods/botw_coop/tests/hud_test.m" "$buttons"
"$OUT/hud_test"
