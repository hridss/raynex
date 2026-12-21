#!/bin/bash
# 门禁覆盖：android/cs/audio/AAudioHardwareDeviceSession.cs android/cs/audio/AAudioSink.cs runtime/src/game_volume.c android/native/pcm_ring.c android/native/aaudio_sink.c
# 游戏音量（同 iOS #1186，安卓按款 0–100）端到端：真 AAudio 会话（C#）+ 真环（pcm_ring.c）+ 真 aaudio_sink.c + 真共用 runtime/src/game_volume.c，
#   只有安卓的 AAudio 接口是替身（android/tests/game-volume-managed/fake_aaudio.c，把回调写给设备的样本交回来）。
# 期望（16 位与浮点两种格式各一遍，每种模式一个进程：game_volume.c 每个进程只在起局读一次 S2A_AUDIO_VOLUME）：
#   ① 没设 S2A_AUDIO_VOLUME：送出的样本与游戏交来的逐字节相同；
#   ② S2A_AUDIO_VOLUME=50：每个样本是原值的一半（16 位向零截，同环里的乘法）；
#   ③ 局中 S2A_AudioSetVolume（四指菜单走的 JNI）25 / 0 / 100：下一个缓冲就是四分之一 / 静音 / 原样。
# 负对照（各自要让 ② 红）：会话送数那一处去掉游戏音量系数；单库不链 game_volume.c（会话取不到导出按 100）。
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd -P)   # 物理路径：MSBuild 按相对路径找工程，经软链（macOS 的 /tmp、/var）会算错层数
# 替身头 android/tests/aaudio_stubs/aaudio/AAudio.h 经 #include_next 引 NDK 真头（同 tests/android_audio_focus_test.sh）
. "$root/android/tools/ndk_toolchain.sh"
ndk=$(s2a_ndk_resolve)
tag=$(s2a_ndk_prebuilt_tag "$ndk")
inc="$ndk/toolchains/llvm/prebuilt/$tag/sysroot/usr/include"
test -f "$inc/aaudio/AAudio.h"
out=$(mktemp -d "${S2A_CONTRIB_TMP:-${S2A_HOST_OUT_ROOT:-${TMPDIR:-/tmp}}}/s2a-game-volume.XXXXXXXX")
out=$(cd "$out" && pwd -P)   # 同上：缺省 TMPDIR 在 /var/folders（/var 是软链），负对照拷出的音频工程按 ../ 回仓库会落空
trap 'rm -rf "$out"' EXIT
shared=(-shared); suffix=so
if [ "$(uname -s)" = Darwin ]; then shared=(-dynamiclib); suffix=dylib; fi
lib() {   # $1 = 输出目录，其余 = 额外源文件
    local dir=$1; shift
    mkdir -p "$dir"
    "${CC:-cc}" -std=gnu11 -Wall -Wextra -Werror -fPIC "${shared[@]}" \
        -idirafter "$inc" -I "$root/android/tests/aaudio_stubs" -I "$root/android/native" -I "$root/runtime/src" -I "$root/runtime/include" \
        "$root/android/tests/game-volume-managed/fake_aaudio.c" \
        "$root/android/native/aaudio_sink.c" "$root/android/native/pcm_ring.c" "$@" \
        -o "$dir/libraynex_android.$suffix" -lm -pthread
}
build() {   # $1 = 产物目录，其余 = dotnet build 额外参数
    local dir=$1; shift
    dotnet build "$root/android/tests/game-volume-managed/GameVolumeManaged.Tests.csproj" \
        -c Release -nologo -v q -p:ArtifactsPath="$dir" "$@" > "$dir.build.log" 2>&1 || { cat "$dir.build.log"; exit 1; }
}
run() {   # $1 = 产物目录，$2 = 库，$3 = 模式
    dotnet "$1/bin/GameVolumeManaged.Tests/release/GameVolumeManaged.Tests.dll" "$2" "$3"
}

lib "$out/lib" "$root/runtime/src/game_volume.c"
build "$out/managed"
lib_path="$out/lib/libraynex_android.$suffix"
(unset S2A_AUDIO_VOLUME; run "$out/managed" "$lib_path" unset)
S2A_AUDIO_VOLUME=50 run "$out/managed" "$lib_path" half
(unset S2A_AUDIO_VOLUME; run "$out/managed" "$lib_path" live)

echo "【负对照开始】"
bad=0
# 一：会话送数那一处去掉游戏音量系数（拷一份音频工程、只改这一处，RepoRoot 指回本仓库）
neg="$out/neg/audio"
mkdir -p "$neg"
cp "$root/android/cs/audio/"*.cs "$root/android/cs/audio/S2A.Audio.AAudio.csproj" "$neg/"
grep -q '_driver.Volume \* GameVolume()' "$neg/AAudioHardwareDeviceSession.cs" || { echo "【红】负对照改不到：会话里找不到「_driver.Volume * GameVolume()」"; exit 1; }
sed -i.bak 's/_driver.Volume \* GameVolume()/_driver.Volume/' "$neg/AAudioHardwareDeviceSession.cs"
build "$out/neg-managed" -p:AudioProject="$neg/S2A.Audio.AAudio.csproj" -p:RepoRoot="$root/"
if S2A_AUDIO_VOLUME=50 run "$out/neg-managed" "$lib_path" half > "$out/neg1.log" 2>&1; then
    echo "【红】负对照一（去掉系数）照样过了"; bad=1
elif grep -q 'S2A_AUDIO_VOLUME=50: half' "$out/neg1.log"; then
    echo "负对照一（会话去掉游戏音量系数）：红在「S2A_AUDIO_VOLUME=50: half」，符合期望"
else
    echo "【红】负对照一红了但不是红在一半那一项："; cat "$out/neg1.log"; bad=1
fi
# 二：单库不链 game_volume.c：会话取不到 s2a_audio_volume 按 100
lib "$out/lib-nogv"
if S2A_AUDIO_VOLUME=50 run "$out/managed" "$out/lib-nogv/libraynex_android.$suffix" half > "$out/neg2.log" 2>&1; then
    echo "【红】负对照二（不链 game_volume.c）照样过了"; bad=1
elif grep -q 'S2A_AUDIO_VOLUME=50: half' "$out/neg2.log"; then
    echo "负对照二（单库不链 game_volume.c）：红在「S2A_AUDIO_VOLUME=50: half」，符合期望"
else
    echo "【红】负对照二红了但不是红在一半那一项："; cat "$out/neg2.log"; bad=1
fi
echo "【负对照结束】"
[ "$bad" = 0 ]
echo "游戏音量端到端：没设原样、50 一半、局中 25 / 0 / 100，两处负对照都红在一半那一项"
