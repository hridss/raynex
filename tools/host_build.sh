#!/bin/bash
# 编 Mac 宿主 build/raynex-host 的唯一入口（11-04 合入运维线，维护者令根修）：bash tools/host_build.sh [--tree <树>] [make 额外参数…]
#   一棵树一把锁：build/.make_host.lock（tools/plock.sh 内核文件锁，进程被杀锁随之释放，不像 mkdir 锁留残），最多等 S2A_HOST_LOCK_S 秒（缺省 600）；
#   先到的编完，后到的 make 是空操作。
#   S2A_CS 缺省 1，且只升不降：这棵树的构建配置戳 build/.host_cfg 已是 S2A_CS=1 时，调用方给 0 也按 1 编。
#   起因：Makefile 的构建配置戳含 S2A_CS，配置一变就整个重链同一个 build/raynex-host。11-02 / 11-03 普查同一棵树里，
#   出包的 pack/stage_extract.sh（只用 Oodle 的款 S2A_CS=0）、runtime/run_mac.sh / tools/mac_health.sh（不带 S2A_CS、不加锁）
#   与起局的 维护方 entry_check.sh（S2A_CS=1、加锁）交替重编，把正要起局的宿主盖成「S2A_Init：没链 C#」（幻想水浒、火炬3、激战前锋、假面骑士）。
#   --tree：要编的树（缺省本仓库；pack/stage_extract.sh 给无空格别名），锁和配置戳都在这棵树的 build/ 下。
set -u
T=$(cd "$(dirname "$0")/.." && pwd); [ "${1:-}" = --tree ] && { T=${2:?--tree 要给目录}; shift 2; }
mkdir -p "$T/build" || exit 1
CS=${S2A_CS-1}; grep -q 'S2A_CS=1 ' "$T/build/.host_cfg" 2> /dev/null && CS=1
# 设备端出包环境的预编宿主：Binaries/Prepare/host/raynex-host（载荷组装期已核 ELF 与依赖）。
#   S2A_CS=0 的款（纯 Oodle）直接就位跳过 make——guest rootfs 没有编译器，原先 make 在这里必炸
#   （make: command not found，任何设备同炸）；S2A_CS=1 的款（LZ5 / GLSLC，宿主要 C# 服务层）
#   guest 编不出也起不了，退 3 给抽取段按直连缺口降级（运行时现编兜底）。桌面树没有这个预编件，
#   下面原样走 make。
PB="$T/Binaries/Prepare/host/raynex-host"
if [ -x "$PB" ]; then
  if [ "$CS" != 0 ]; then echo "【黄】host_build：这款的宿主要 C# 服务层（S2A_CS=1，LZ5 / GLSLC 款），guest 载荷没有编译器与 C# 服务层，编不出——直连抽取按缺口降级，运行时现编兜底" >&2; exit 3; fi
  . "$(dirname "$0")/plock.sh" || exit 1
  plock_take "$T/build/.make_host.lock" "${S2A_HOST_LOCK_S:-600}"; rc=$?
  [ $rc = 0 ] || { echo "【红】host_build：等编宿主锁 ${S2A_HOST_LOCK_S:-600} 秒没拿到（$T/build/.make_host.lock，持锁者 $(plock_holder "$T/build/.make_host.lock")）" >&2; [ $rc = 1 ] && exit 75; exit 1; }
  lk=$PLOCK_PID
  cp -f "$PB" "$T/build/.raynex-host.tmp.$$" && mv -f "$T/build/.raynex-host.tmp.$$" "$T/build/raynex-host" && chmod 755 "$T/build/raynex-host" || { plock_release "$lk"; echo "【红】host_build：预编宿主就位失败（${PB}）" >&2; exit 1; }
  plock_release "$lk"
  echo "[s2a] 宿主用预编件（guest 无编译器）：Binaries/Prepare/host/raynex-host"
  exit 0
fi
# 锁用仓库统一的 tools/plock.sh（内核 flock，macOS / Linux 都有）：原先 lockf 是 BSD 命令，Linux 主机上没有，宿主还没开编就失败
. "$(dirname "$0")/plock.sh" || exit 1
plock_take "$T/build/.make_host.lock" "${S2A_HOST_LOCK_S:-600}"; rc=$?
# 等满没拿到退 75（同原先 lockf -t 超时的 EX_TEMPFAIL，调用方按它认「锁没等到」）；起不了持锁进程（plock 2）退 1
[ $rc = 0 ] || { echo "【红】host_build：等编宿主锁 ${S2A_HOST_LOCK_S:-600} 秒没拿到（$T/build/.make_host.lock，持锁者 $(plock_holder "$T/build/.make_host.lock")）" >&2; [ $rc = 1 ] && exit 75; exit 1; }
lk=$PLOCK_PID; S2A_CS=$CS make -C "$T" -s "$@" host; rc=$?; plock_release "$lk"; exit $rc
