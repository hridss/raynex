#!/bin/bash
# Package the bionic trampoline s2a_gldboot.c into a jniLibs layout for the app build (build.gradle gldbootJniLibs
# task calls this with OUT set):
#   $OUT/arm64-v8a/libs2a_gldboot.so
#
# Same route as the capprobe helper (native/capprobe/package.sh, #1482): AGP packages only shared libraries from
# CMake targets, so this executable borrows the lib*.so name in a jniLibs source directory and lands in the APK at
# lib/arm64-v8a/libs2a_gldboot.so, STORED and 16 KB page-aligned (useLegacyPackaging=false). The app runs it as
#   /system/bin/linker64 <sourceDir>!/lib/arm64-v8a/libs2a_gldboot.so <glibc ld.so> …
# (pack/GlibcProcess.java); nothing is extracted from the package.
set -eu
cd "$(dirname "$0")"
. ../../tools/ndk_toolchain.sh
ndk=$(s2a_ndk_resolve) || { echo '【红】gldboot package：找不到固定 NDK（ANDROID_NDK_HOME / $ANDROID_HOME/ndk/<固定版本>）' >&2; exit 1; }
api=${GLDBOOT_API:-34}   # 同 App 原生编译目标（app/build.gradle 的 ANDROID_PLATFORM；App minSdk 是 30）
# 产物钉值：源码或工具链一变就红在这里，改钉值前先上真机证。
# 与 vivo T9–T14 证过的那份（d5b6130c0e64b0ef4f1563d62ee46c4323ba1bc19ffa295882a3f0a0c75109ec）只差 setsid 一处：
#   S2A_GLD_SETSID=1 时跳入口前 setsid()（该变量只由 App 给顶层进程，跳板吃掉不往下传），让整棵 guest 树同一进程组、App 按组取消。
# 去掉 .comment 后（下面链接后那步）：macOS 版与 Linux 版 NDK 29.0.14206865 产物逐字节相同；与上一钉值 c1504760… 相比
#   加载内容只差 ELF 头的节表偏移 / 节数 / 节名表下标；vivo 上新旧两份 T9（起 bash rc=0）与 T14（ld.so 不存在 rc=127）一致。
pin=83309a745042714751d66b9549c063c501e713bfe16a61fb18f9e40281e789bf
cc=$(s2a_ndk_clang "$ndk" "$api") || { echo '【红】gldboot package：NDK clang 解析失败' >&2; exit 1; }
out=${OUT:-build/package}
mkdir -p "$out/arm64-v8a"
"$cc" -std=c11 -O2 -Wall -Wextra -Werror \
    -Wl,-z,max-page-size=16384 \
    s2a_gldboot.c -o "$out/arm64-v8a/libs2a_gldboot.so"
# 去掉 .comment：里面是编译器 / 链接器的构建串，macOS 版与 Linux 版 NDK 同一版本也不同（-bolt,-mlgo 对 +bolt,+mlgo、各自构建路径），
#   整文件钉值会变成钉「用哪种宿主的 NDK」。非加载段，去掉后机器码与加载段不变，两种宿主产物逐字节相同。
"$(dirname "$cc")/llvm-objcopy" --remove-section=.comment "$out/arm64-v8a/libs2a_gldboot.so"
got=$( (cd "$out/arm64-v8a" && (sha256sum libs2a_gldboot.so 2>/dev/null || shasum -a 256 libs2a_gldboot.so)) | cut -d' ' -f1)
# 用相对文件名算，不把绝对路径交给 sha256sum：Windows 宿主的 $out 含反斜杠，GNU coreutils 会对
# 这种文件名在输出行首加 "\" 并转义（实测 sha256sum 得到 "\83309a74…"，与钉值不等）。
[ "$api" != 34 ] || [ "$got" = "$pin" ] || { echo "【红】gldboot package：libs2a_gldboot.so sha256 期望 ${pin} → 真结果 ${got}" >&2; exit 1; }
echo "packaged $out/arm64-v8a/libs2a_gldboot.so"
