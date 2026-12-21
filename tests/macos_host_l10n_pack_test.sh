#!/bin/bash
# Mac 宿主金手指面板（#534）的六语宿主资源与打包契约：六张宿主界面字符串表（ios/l10n/<语言>.lproj/RaynexHost.strings）有面板的三个键、
#   英文与面板代码里的兜底逐字一致；宿主包（RaynexGame.app）带上六张表，引擎快照收 ios/。纯 Python、任何宿主都跑，约 1 秒
#   运行时按面板同样的取法六种语言各出自己的文案（要 Xcode 编探针）由 tests/macos_host_l10n_test.sh 核
# 门禁只看：ios/l10n/*/RaynexHost.strings macos/*.m pack/jobs/build.py launchers/macos/bundle_engine.py tests/macos_host_l10n_test.py
# 门禁覆盖：ios/l10n/*/RaynexHost.strings macos/*.m pack/jobs/build.py launchers/macos/bundle_engine.py tests/macos_host_l10n_test.py
# 期望与断言见 tests/macos_host_l10n_test.py 文件头（本支跑 ① ② ③）
# 缓存复用的判定（没记表摘要的旧缓存不许复用）由 pack/jobs/tests/test_host_cache.py 核
set -eu
H=$(cd "$(dirname "$0")/.." && pwd)
PY=${S2A_PYTHON:-${S2A_PY:-python3}}
exec "$PY" "$H/tests/macos_host_l10n_test.py" --pack
