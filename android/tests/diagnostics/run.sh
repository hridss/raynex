#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
set -euo pipefail
root=$(cd "$(dirname "$0")/../../.." && pwd)
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
javac -encoding UTF-8 -Xlint:all -Werror -d "$out" \
    "$root/android/app/src/main/java/com/hrids/android/DiagnosticExits.java" \
    "$root/android/app/src/main/java/com/hrids/android/LastSession.java" \
    "$root/android/app/src/main/java/com/hrids/android/GuestDisk.java" \
    "$root/android/tests/diagnostics/LastSessionTest.java" \
    "$root/android/tests/diagnostics/GuestDiskTest.java"
# #528 第 15 项：上一局异常结束提示的会话标记（期望按 iOS sesdiag.c 与 ApplicationExitInfo.REASON_* 手写）
java -ea -cp "$out" com.hrids.android.LastSessionTest
# #3088：游戏内存后备选择（上一局前台被低内存结束的那款改用文件后备并沿用；期望按规则手写）
java -ea -cp "$out" com.hrids.android.GuestDiskTest
