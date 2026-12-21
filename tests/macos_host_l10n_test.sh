#!/bin/bash
# Mac 宿主金手指面板（#534）的六语宿主资源：运行时取表的一半——按面板同样的取法（链生产的 macos/cheat_panel.m + ios/cheats_parse.m 编探针）
#   六种语言各出自己的文案，没有宿主包时取不到表（面板退回英文兜底）。约 1 秒，不编译整个宿主。要 macOS + Xcode，缺了退 75（环境未就绪）
#   六张表有面板键、英文与兜底一致、宿主包带上六张表、引擎快照收 ios/ 的打包契约由 tests/macos_host_l10n_pack_test.sh 核（纯 Python，任何宿主）
# 门禁只看：ios/l10n/*/RaynexHost.strings macos/*.m tests/macos_host_l10n_test.py
# 门禁覆盖：ios/l10n/*/RaynexHost.strings macos/*.m tests/macos_host_l10n_test.py
# 期望与断言见 tests/macos_host_l10n_test.py 文件头（本支跑 ① ④）
set -eu
H=$(cd "$(dirname "$0")/.." && pwd)
[ "$(uname -s)" = Darwin ] && command -v xcrun > /dev/null || { echo "macos_host_l10n：取表探针要 macOS + Xcode 编，本机 $(uname -s) 没跑（环境未就绪）"; exit 75; }
PY=${S2A_PYTHON:-${S2A_PY:-python3}}
exec "$PY" "$H/tests/macos_host_l10n_test.py" --runtime
