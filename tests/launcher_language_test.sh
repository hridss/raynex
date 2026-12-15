#!/bin/bash
# 门禁覆盖：launchers/macos/frontend/Package.swift launchers/macos/sparkle_vendor.py launchers/macos/frontend/Sources/NXCore/Localization.swift launchers/macos/frontend/Sources/NXCore/LocalizationFiles.swift launchers/macos/frontend/l10n/* launchers/macos/frontend/Tests/NXCoreTests/* launchers/macos/frontend/Package.swift
# Mac 启动器界面语言：第一次跟随系统（简中 / 繁中 / 英 / 日）、选过重启仍记住、选「跟随系统」回到跟随（Windows 同规则在 Protocol.Tests LauncherLanguageCases）：bash tests/launcher_language_test.sh
[ "$(uname -s)" = Darwin ] && command -v xcrun > /dev/null || { echo "launcher_language：要 macOS + Xcode（xcrun / Mac 框架 / Metal），本机 $(uname -s) 没跑（环境未就绪）"; exit 75; }   # 12-08 Linux 影子：需 Mac 声明
set -u; cd "$(dirname "$0")/../launchers/macos/frontend" || exit 1
[ "$(uname)" = Darwin ] || { echo "launcher_language：要 macOS（swift test）"; exit 1; }
python3 ../sparkle_vendor.py > /dev/null || exit 1   # Sparkle 二进制包不随仓库，按校验值备到 Vendor/（本包解析依赖时要它）
out=$(swift test --filter NXCoreTests 2>&1); rc=$?
printf '%s\n' "$out" | grep -E "Executed .* tests" | tail -1
[ "$rc" = 0 ] && printf '%s\n' "$out" | grep -q "with 0 failures" && echo "界面语言单测全过" || { printf '%s\n' "$out" | grep -E "error|failed" | head -10; echo "界面语言单测有不通"; exit 1; }
