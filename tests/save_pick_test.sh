#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
# 门禁覆盖：ios/save_pick.h ios/save_transfer.m tests/save_pick/
# 存档管理选中文件夹时先找 .s2asave、不把文档目录拷进自己（#2216）：Mac 编译直跑，不要 UIKit / 真机
[ "$(uname -s)" = Darwin ] && command -v xcrun > /dev/null || { echo "save_pick：要 macOS + Xcode（xcrun / Mac 框架 / Metal），本机 $(uname -s) 没跑（环境未就绪）"; exit 75; }   # 12-08 Linux 影子：需 Mac 声明
set -euo pipefail
R=$(cd "$(dirname "$0")/.." && pwd); T=$(mktemp -d "${TMPDIR:-/tmp}/save_pick.XXXXXX"); trap 'rm -rf "$T"' EXIT
"${CC:-cc}" -fobjc-arc -Wall -Wextra -Werror -I"$R/ios" -framework Foundation "$R/tests/save_pick/t_save_pick.m" -o "$T/t"
"$T/t"
# 接线：导入走这份判定，临时副本不再放存档事务目录
grep -q 's2a_save_pick_plan(' "$R/ios/save_transfer.m" || { echo "【红】save_transfer.m 没用 s2a_save_pick_plan"; exit 1; }
! grep -q 'workRoot stringByAppendingPathComponent:@"imports"' "$R/ios/save_transfer.m" || { echo "【红】临时副本还放在存档事务目录里"; exit 1; }
