#!/bin/bash
# Mac-only frontend checks; no game files, device access or network installation.
set -euo pipefail
R=$(cd "$(dirname "$0")/../.." && pwd)
cd "$R"
source "$R/tools/toolchain.sh"   # 门禁用统一工具链（tools/toolchain.env）；S2A_DEVELOPER_DIR 可覆盖
export CLANG_MODULE_CACHE_PATH="$R/build/macos/clang-cache"
export SWIFTPM_MODULECACHE_OVERRIDE="$R/build/macos/swift-cache"
mkdir -p build/macos/tests
# 两套 Python 单测与下面的 Swift 编译 / XCTest 互不依赖（不读 build/macos）：放后台同时跑，输出进日志，末尾按原顺序打印、任一不通整步不通
trap 'kill $(jobs -p) 2> /dev/null || :' EXIT   # 中途失败退出时不留后台单测
# 外层上限到点（tools/gate.sh 给本钩子的墙钟上限，拿锁后计时）发 TERM 时打出还没跑完的各段现场再退 124（11-28 a48f2cc7：负载 63.7 下 602 秒被停，
#   主包 478 个用例都跑完了，前端那段的输出只在日志文件里、要等那段结束才打印，门禁日志里一行前端用例都没有，看不出卡在哪）。
#   各段在 capped 里起止各记一行到 ${live}（后台段是子进程，变量传不回来，只能记文件）；分段用时同时打到输出里
self_pid() { exec sh -c 'echo $PPID'; }   # 当前 shell 自己的进程号（bash 3.2 没有 BASHPID；命令替换里 exec 成 sh，它的父进程就是调用方 shell）
live=build/macos/tests/.live; : > "$live"; main=$(self_pid)
on_term() {   # 后台段（capped 的子 shell）也继承这个陷阱：子 shell 只停自己那条测试命令就退，现场只由主 shell 打一份
  if [ "$(self_pid)" != "$main" ]; then [ -n "${pid:-}" ] && kill -TERM "$pid" 2> /dev/null; exit 124; fi
  echo "【红】启动器钩子被外层上限停掉（$(date +%T)）：还没跑完的段如下"
  local l
  for l in $(sed -n 's/^+ //p' "$live"); do grep -qxF -- "- $l" "$live" && continue
    echo "  段 ${l}：最后开始的用例：$(grep -a "Test Case '.*' started" "$l" 2> /dev/null | tail -1)"
    echo "  日志尾："; tail -15 "$l" 2> /dev/null | sed 's/^/    | /'
  done
  exit 124
}
trap on_term TERM
# 测试进程卡住有上限（11-26：门禁这一步挂了 879 秒，输出都在下面的日志文件里、门禁日志里没有一行用例名或现场，只能等无进展看门狗 300 秒来停）：
#   日志 S2A_UI_STALL_S 秒（缺省 180，短于看门狗）没长 = 卡住 → 打现场（日志尾、最后开始的用例、各测试进程 sample 栈）→ 杀整组 → 退 124 判红。
#   按「日志没长、进程树也没吃 CPU」判，不按总时长：负载高时测试慢但一直在出用例行、编译不出行也在吃 CPU，都不会误杀。
#   11-26 03:26 又挂一次（6bed06c6736b4078）：卡在没包进来的「swift test … list」（编完 Build complete 之后列用例时不动），所以列用例、两套 Python 单测也都经它跑
tree_cpu() {   # tree_cpu <pid>：这个进程连同全部子孙累计 CPU 秒数（ps time 列 [[dd-]hh:]mm:ss.cc）
  ps -A -o pid=,ppid=,time= | awk -v root="$1" '{ p[$1] = $2; t = $3; d = 0; if (t ~ /-/) { split(t, a, "-"); d = a[1]; t = a[2] } n = split(t, b, ":"); s = 0; for (i = 1; i <= n; i++) s = s * 60 + b[i]; c[$1] = s + d * 86400 }
    END { tot = 0; for (k in c) { x = k; while (x != "" && x != 0 && x != root && (x in p)) x = p[x]; if (x == root) tot += c[k] } printf "%d", tot }'
}
capped() {   # capped <日志> <命令…>：前台跑，输出进日志
  local log=$1; shift; "$@" > "$log" 2>&1 & local pid=$! last=-1 lastc=-1 same=0 n cpu t0=$SECONDS rc
  echo "+ $log" >> "$live"
  while kill -0 "$pid" 2> /dev/null; do
    sleep 5; n=$(wc -c < "$log" 2> /dev/null || echo 0); cpu=$(tree_cpu "$pid")
    if [ "$n" = "$last" ] && [ "$cpu" = "$lastc" ]; then same=$((same + 5)); else same=0; last=$n; lastc=$cpu; fi
    if [ "$same" -ge "${S2A_UI_STALL_S:-180}" ]; then
      echo "【红】测试卡住：$log ${same} 秒没新输出、进程树没吃 CPU（${*}）"
      echo "  最后开始的用例：$(grep -a "Test Case '.*' started" "$log" | tail -1)"; echo "  日志尾："; tail -15 "$log" | sed 's/^/    | /'
      local kids; kids=$(pgrep -P "$pid"; for k in $(pgrep -P "$pid"); do pgrep -P "$k"; done)
      for k in $pid $kids; do echo "  进程 ${k}：$(ps -o command= -p "$k" 2> /dev/null | cut -c1-160)"; sample "$k" 2 -file "$log.sample.$k" > /dev/null 2>&1 && grep -a -m12 -E "^ +[0-9]+ " "$log.sample.$k" | sed 's/^/    /'; done
      kill -TERM $kids "$pid" 2> /dev/null; sleep 2; kill -KILL $kids "$pid" 2> /dev/null; wait "$pid" 2> /dev/null; echo "- $log" >> "$live"; return 124
    fi
  done
  wait "$pid" && rc=0 || rc=$?; echo "- $log" >> "$live"   # 不写成 wait; rc=$?：后台段继承 set -e，测试失败时会在记「段已结束」之前就退出
  echo "[分段] $log 用时 $((SECONDS - t0)) 秒 rc=$rc"; return $rc
}
capped build/macos/tests/py-tests.log python3 -B -m unittest discover -s launchers/macos/Tests -p 'test_*.py' -v & py_tests=$!
capped build/macos/tests/py-gui-jobs.log python3 -B -m unittest discover -s launchers/macos/gui_jobs/tests -v & py_gui=$!
python3 launchers/macos/sparkle_vendor.py > /dev/null   # Sparkle 二进制包不随仓库，按校验值备到 frontend/Vendor/
swift_args=(--disable-sandbox --cache-path "$R/build/macos/spm-cache" --package-path launchers/macos --scratch-path build/macos/spm)
# 前端包（launchers/macos/frontend）的编译 + 用例与主包互不依赖（各用各的 scratch 目录），和主包同时跑（11-28：原先主包全跑完才开始前端，
#   关键路径是两者之和）。两边共用的只有 xctest 进程的偏好设置域：界面语言 appLanguage 由 TestLanguage 在每个测试进程放进本进程参数域，
#   谁写盘都不影响对方读（test_language.m）；临时目录、控制口端口、离屏舞台本来就按进程 / UUID 分开
frontend_args=(--disable-sandbox --cache-path "$R/build/macos/spm-cache" --package-path launchers/macos/frontend --scratch-path build/macos/frontend-ui)
frontend_tests() {
  capped build/macos/tests/frontend-discovery.raw swift test "${frontend_args[@]}" list || return $?
  grep -aE '^[A-Za-z0-9_]+\.[^/[:space:]]+/[^[:space:]]+$' build/macos/tests/frontend-discovery.raw > build/macos/tests/frontend-discovery.log || :
  capped build/macos/tests/frontend-execution.log swift test "${frontend_args[@]}"
}
: > build/macos/tests/frontend-execution.log   # 上一趟留下的不算：下面按它非空判前端用例跑过没有
frontend_tests & frontend_pid=$!
capped build/macos/tests/swift-discovery.raw swift test "${swift_args[@]}" list || exit $?
grep -aE '^[A-Za-z0-9_]+\.[^/[:space:]]+/[^[:space:]]+$' build/macos/tests/swift-discovery.raw > build/macos/tests/swift-discovery.log || :   # 列表行（capped 把编译输出也收进同一份日志，按原先的列用例行格式挑出来）
# 三个 XCTest 模块（RaynexLauncherTests / RaynexAppleTests / RaynexAppleAdapterTests）各起一个进程同时跑（11-14 门禁提速：原先一个 swift test 串着跑，
#   约 29 + 25 + 0.6 秒，整步取决于最慢那个模块）。按模块切、不在模块内再切：RaynexAppleTests 里有用例改写 xctest 进程共用的
#   UserDefaults「appLanguage」（跨进程可见），同一模块的用例仍在同一进程里按原顺序跑，与原先完全一样。
#   上面 list 已编好，这里 --skip-build；SwiftPM 默认对 scratch 目录加锁、三个进程会互等，只读跑测试用 --ignore-lock。
#   各模块输出按模块顺序拼成同一份 swift-execution.log，check_xctest.py 照旧核「发现的每个用例恰好跑完一次」——漏切、多切都会红
swift_rc=0; mods=(); while IFS= read -r m; do mods+=("$m"); done < <(sed -nE 's#^([A-Za-z0-9_]+)\.[^/[:space:]]+/[^[:space:]]+$#\1#p' build/macos/tests/swift-discovery.log | LC_ALL=C sort -u)
pids=(); for m in "${mods[@]}"; do
  capped "build/macos/tests/swift-execution.$m.log" swift test "${swift_args[@]}" --skip-build --ignore-lock --filter "^${m}\\." & pids+=($!); done
for i in "${!pids[@]}"; do wait "${pids[$i]}" || swift_rc=$?; done
for m in "${mods[@]}"; do cat "build/macos/tests/swift-execution.$m.log"; done > build/macos/tests/swift-execution.log
py_rc=0; wait "$py_tests" || py_rc=$?; cat build/macos/tests/py-tests.log
wait "$py_gui" || py_rc=$?; cat build/macos/tests/py-gui-jobs.log
[ "$py_rc" = 0 ] || exit "$py_rc"
cat build/macos/tests/swift-execution.log
python3 launchers/macos/check_xctest.py build/macos/tests/swift-discovery.log build/macos/tests/swift-execution.log
[ "$swift_rc" = 0 ] || exit "$swift_rc"
# SwiftPM does not run a dependency package's tests with the parent package.
# Keep frontend layout, controller and language regressions in the standard Mac test entry point.（上面已和主包同时起，这里收结果）
frontend_rc=0; wait "$frontend_pid" || frontend_rc=$?
[ -s build/macos/tests/frontend-execution.log ] || { cat build/macos/tests/frontend-discovery.raw; exit "$frontend_rc"; }   # 前端编译 / 列用例就没过
cat build/macos/tests/frontend-execution.log
python3 launchers/macos/check_xctest.py build/macos/tests/frontend-discovery.log build/macos/tests/frontend-execution.log
[ "$frontend_rc" = 0 ] || exit "$frontend_rc"
# 原生输入（input_test.m）与系统键盘桥接（textinput_test.m）的 C / ObjC 单测挪到 tests/macos_native_input_test.sh（合入前层、按依赖文件路由；
#   11-10：#417 Joy-Con 体感改走 HID 后 input_test 漏链 joycon_imu.m，这里只在合入后层跑，守望才发现）
