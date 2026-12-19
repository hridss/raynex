#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# 出包环境包的两件预编工具（build_payload.sh 的 S2A_PREBUILT_PREPARE 输入，拷进 tool/s2a/Binaries/Prepare/）：
#
#   S2ARM_REF=<提交> bash android/builder/prebuilt_tools.sh
#
# 产物（S2A_PREBUILT_PREPARE，缺省 /tmp/s2a-prebuilt）：
#   Tzdata/   services/systemdata/make_tzdata.sh --bundle-to 的产物：钉版 IANA 源码两个归档 + output/（zoneinfo、binaryList.txt、
#             version.txt）。设备上 make_tzdata.sh 见到 Binaries/Prepare/Tzdata 就直接拷 output/（BUNDLED 路径，不编 zic）。
#             与 Mac / Windows 发版同一条命令（launchers/macos/bundle_engine.py bundle_tzdata、bundle_win.py --tzdata），
#             output/ 由 make_tzdata.sh 按 tzdata-pins.sh 的 TZ_OUTPUT_SHA256 核过，换宿主也逐字节相同。
#   romfs/    services/romfs_index 的 linux-arm64 publish。设备上 romfs_index.sh 见到 S2A_PREBUILT_TOOLS 就直接执行
#             romfs/romfs_index。Mac 发版是 NativeAOT 单文件（工程里 PublishAot=true），但 NativeAOT 不能从 macOS 交叉出
#             linux 产物，这里改出 framework-dependent（-p:PublishAot=false，AppHost + dll），跑在载荷自带的 dotnet 运行时上
#             （DOTNET_ROOT 由 App 给），与 nx_unpack（build_payload_bin.sh）、dsh_vklib（prebuilt_vklib.sh）同一做法。
#
# 原作者链路（S2Arm-Builder）里这两件取自现成发版的 Binaries/Prepare，没有产出脚本；本脚本补上这一环。
#
# 环境变量：S2ARM_REF（要 40 位提交号；缺省本仓 HEAD）、S2A_PREBUILT_PREPARE、S2A_DOTNET（缺省 PATH 上的 dotnet）、
#           S2A_TZDATA_CACHE（IANA 归档缓存，缺省 ~/.cache/raynex-build/tzdata；没有就按钉版 sha512 联网取）
set -euo pipefail
cd -- "$(dirname -- "$0")/../.."
ROOT=$PWD
REF=${S2ARM_REF:-$(git rev-parse HEAD)}
[[ $REF =~ ^[0-9a-f]{40}$ ]] || REF=$(git rev-parse --verify "$REF^{commit}")
OUT=${S2A_PREBUILT_PREPARE:-/tmp/s2a-prebuilt}
DOTNET=${S2A_DOTNET:-$(command -v dotnet || echo "$HOME/.dotnet/dotnet")}
[[ -x $DOTNET ]] || { echo "【红】找不到 dotnet（S2A_DOTNET 可指定；publish 要 .NET 10 SDK）" >&2; exit 1; }

# 源码快照：只取这一提交（工作区改动不进产物）
SRC=$(mktemp -d "${TMPDIR:-/tmp}/s2a-prebuilt-tools.XXXXXX") && [[ -d $SRC ]] || { echo "建不了临时目录（TMPDIR=${TMPDIR:-/tmp}）" >&2; exit 1; }
trap 'rm -rf "$SRC"' EXIT
git archive "$REF" | tar -x -C "$SRC"   # 整仓（romfs_index 经 S2A.Services 引 compat/tree 的 Ryujinx 工程，另有根目录 nuget.config 等）
SRC=$(cd "$SRC" && pwd -P)

mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd -P)
rm -rf "$OUT/Tzdata.new" "$OUT/romfs.new"

echo ">> Tzdata（make_tzdata.sh --bundle-to，钉版见 services/systemdata/tzdata-pins.sh）"
bash "$SRC/services/systemdata/make_tzdata.sh" --prepare-sources
bash "$SRC/services/systemdata/make_tzdata.sh" --bundle-to "$OUT/Tzdata.new"

echo ">> romfs（services/romfs_index，framework-dependent linux-arm64 publish）"
env DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_NOLOGO=1 "$DOTNET" publish "$SRC/services/romfs_index/romfs_index.csproj" \
    -c Release -r linux-arm64 --no-self-contained -p:PublishAot=false -m:1 -nologo -v q -o "$OUT/romfs.new" "-p:PathMap=$SRC=/_/" \
    || { echo "【红】romfs_index publish 失败" >&2; exit 1; }
rm -f "$OUT"/romfs.new/*.pdb
for f in romfs_index romfs_index.dll romfs_index.runtimeconfig.json; do
    [[ -s $OUT/romfs.new/$f ]] || { echo "【红】publish 缺 $f" >&2; exit 1; }
done
file "$OUT/romfs.new/romfs_index" | grep -q 'ELF 64-bit LSB.*ARM aarch64' \
    || { echo "【红】romfs_index 不是 linux aarch64 ELF：$(file "$OUT/romfs.new/romfs_index")" >&2; exit 1; }

rm -rf "$OUT/Tzdata" "$OUT/romfs"
mv "$OUT/Tzdata.new" "$OUT/Tzdata"
mv "$OUT/romfs.new" "$OUT/romfs"
printf '%s\n' "$REF" > "$OUT/.ref"
echo "prebuilt tools → ${OUT}（Tzdata $(wc -l < "$OUT/Tzdata/output/binaryList.txt" | tr -d ' ') 个区，romfs $(du -sk "$OUT/romfs" | cut -f1) KB，ref ${REF:0:9}）"
