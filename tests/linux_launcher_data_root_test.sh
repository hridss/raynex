#!/usr/bin/env bash
# 门禁覆盖：launchers/linux/launcher/Protocol/LibraryPaths.cs launchers/linux/launcher/App/ControlCommands.cs tests/linux_launcher_data_root/ tests/linux_launcher_data_root_test.sh
# Linux 启动器 --data-root 两种写法等价、缺值报错（12-08：空格写法曾悄悄落到标准目录），且启动器取私有目录只走 LibraryPaths.PrivateRootFromArgs。
set -euo pipefail
H=$(cd "$(dirname "$0")/.." && pwd)
C="$H/launchers/linux/launcher/App/ControlCommands.cs"
grep -q 'ResolvePrivateRoot() => LibraryPaths.PrivateRootFromArgs(Environment.GetCommandLineArgs())' "$C" \
  || { echo "【红】$C 的 ResolvePrivateRoot 没走 LibraryPaths.PrivateRootFromArgs（自己解析参数会漏写法）"; exit 1; }
echo "【绿】ResolvePrivateRoot 走 LibraryPaths.PrivateRootFromArgs"
P="$H/tests/linux_launcher_data_root/LinuxDataRoot.csproj"
export MSBUILDDISABLENODEREUSE=1
dotnet restore "$P" -m:1 --configfile "$H/tests/linux_launcher_data_root/nuget.config" -p:NuGetAudit=false --nologo
dotnet build "$P" -c Release -m:1 --no-restore --nologo
exec dotnet "$H/tests/linux_launcher_data_root/bin/Release/net10.0/LinuxDataRoot.dll"
