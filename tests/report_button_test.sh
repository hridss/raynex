#!/bin/bash
# 门禁覆盖：launchers/shared/experience.v1.json launchers/macos/frontend/Sources/NX2Apple/* launchers/macos/adapter/Sources/RaynexAppleAdapter/* launchers/macos/Sources/RaynexLauncher/* launchers/macos/frontend/l10n/* launchers/windows/launcher/* launchers/linux/launcher/* launchers/shared/l10n/* pack/jobs/*
# 故障报修 / 上传诊断 / 导出诊断包入口已移除（源码与共享规格静态核）：bash tests/report_button_test.sh
set -u; cd "$(dirname "$0")/.." || exit 1
python3 -B tests/report_button_test.py 2>&1 | tail -3; rc=${PIPESTATUS[0]}
[ "$rc" = 0 ] && echo "报修入口移除门禁全过" || { echo "报修入口移除门禁有不通"; exit 1; }
