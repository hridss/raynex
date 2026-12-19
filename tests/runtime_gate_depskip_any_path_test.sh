#!/bin/bash
# 门禁覆盖：runtime/gate.sh tools/include_closure.py
# 原生层钩子按改动跳组不分目录（11-26：原先只认 runtime/ graphics/ 下的 C 源——只改 android/native 下的测试 C 文件时 480 组全编；
#   runtime 源和 android/native 源同批改时后者被忽略，编到它的组被跳 = 假绿；目录外的头文件 / 生成器脚本改了也被忽略）。临时仓库，期望手写：
#   组：a（t_a.c + android/native/x.c）、b（t_b.c）、h（t_h.c include android/native/inc/h.h）。
#   ① 只编、只改没有组编到的 android/native/tests/y.c → 一组都不编（旧：清单空，三组全编）
#   ② 只编、改 t_b.c + android/native/x.c → 编 a b（旧：x.c 被忽略，只编 b，a 被跳）
#   ③ 只编、只改被 h 组包含的 android/native/inc/h.h → 只编 h（旧：目录外头文件被忽略，清单空，三组全编）
#   ④ 完整门禁（当天已全跑过）、同 ② → 跑 a b（旧：只跑 b）
#   ⑤ 只编、改 t_b.c + 生成器脚本 tools/gen_flags.py → 三组全编（非源文件可能改编译结果；旧：脚本被忽略，只编 b）
#   ⑥ 完整门禁（当天已全跑过）、只改 android/native/inc/h.h → 只跑 h（11-27 起完整门禁头文件也按 include 闭包收窄；旧：三组全跑）
#   ⑦ 完整门禁（当天已全跑过）、改 t_b.c + 没有源 include 的 android/native/inc/lone.h → 三组全跑（没人 include 的头可能是脚本 / 数据在读）
#   ⑧ 只编、改 t_b.c + h.h、闭包脚本出错 → 三组全编（旧：脚本失败时 h.h 被静默丢掉、只编 b = 假绿）
#   ⑨ 完整门禁、Makefile 用绝对路径（$(CURDIR)/…，同门禁工作树里 make -n 打出的样子）、只改 t_b.c → 跑 b（11-27 假绿：旧缓存存绝对路径、对不上相对的 GATE_CHANGED，三组全跳）
#   ⑩ 完整门禁、只改共用前置的源 android/native/lib.c（只在 native-test-prereq 里编；组 a 的 mk 分片点名 NVN_TEST_LIB）→ 跑 a（旧：前置的源不在任何组清单里，全跳）
set -u; H=$(cd "$(dirname "$0")/.." && pwd); T=$(mktemp -d "${TMPDIR:-/tmp}/rgdap.XXXXXX"); trap 'rm -rf "$T"' EXIT; bad=0
ck() { if eval "$2"; then echo "通 $1"; else echo "不通 $1"; bad=1; fi; }
mk() {   # mk <目录>：搭一份临时仓库
  mkdir -p "$1/runtime/tests" "$1/android/native/inc" "$1/android/native/tests" "$1/tools"; cd "$1" || exit 1
  cp "$H/runtime/gate.sh" runtime/; cp "$H/tools/build_only_shell.sh" "$H/tools/include_closure.py" tools/
  printf 'int x(void){return 1;}\n' > android/native/x.c; printf 'int y(void){return 2;}\n' > android/native/tests/y.c
  printf '#define HV 3\n' > android/native/inc/h.h; printf '#define LONE 1\n' > android/native/inc/lone.h; printf 'print("flags")\n' > tools/gen_flags.py
  printf '#include <stdio.h>\nint x(void);\nint main(void){puts("✓ t_a");return x()-1;}\n' > runtime/tests/t_a.c
  printf '#include <stdio.h>\nint main(void){puts("✓ t_b");return 0;}\n' > runtime/tests/t_b.c
  printf '#include <stdio.h>\n#include "../../android/native/inc/h.h"\nint main(void){puts("✓ t_h");return HV-3;}\n' > runtime/tests/t_h.c
  { echo 'host: ; @true'
    printf 'native-test-a:\n\t@mkdir -p build/tests\n\tcc -o build/tests/t_a runtime/tests/t_a.c android/native/x.c\n\tbuild/tests/t_a\n'
    for k in b h; do printf 'native-test-%s:\n\t@mkdir -p build/tests\n\tcc -o build/tests/t_%s runtime/tests/t_%s.c\n\tbuild/tests/t_%s\n' $k $k $k $k; done; } > Makefile
  git init -q && git add -A && git -c user.email=t@t -c user.name=t commit -qm t
}
built() { local o=; for k in a b h; do [ -x build/tests/t_$k ] && o="$o $k"; done; echo "${o# }"; }
fullday() { mkdir -p "$1/raynex/gate_depskip" && : > "$1/raynex/gate_depskip/full.$(date +%Y%m%d)"; }   # 当天这台已全跑过（否则完整门禁首跑全量）
mk "$T/1"; GATE_BUILD_ONLY=1 GATE_CHANGED=android/native/tests/y.c S2A_RUN_ROOT=$T/rr1 bash runtime/gate.sh > "$T/1.out" 2>&1
ck "① 只编、只改没有组编到的安卓 C 源：一组都不编（真「$(built)」）" '[ -z "$(built)" ]'
mk "$T/2"; GATE_BUILD_ONLY=1 GATE_CHANGED="runtime/tests/t_b.c android/native/x.c" S2A_RUN_ROOT=$T/rr2 bash runtime/gate.sh > "$T/2.out" 2>&1
ck "② 只编、runtime 源 + 编到的安卓源：编 a b（真 $(built)）" '[ "$(built)" = "a b" ]'
mk "$T/3"; GATE_BUILD_ONLY=1 GATE_CHANGED=android/native/inc/h.h S2A_RUN_ROOT=$T/rr3 bash runtime/gate.sh > "$T/3.out" 2>&1
ck "③ 只编、只改被 h 组包含的目录外头文件：只编 h（真「$(built)」）" '[ "$(built)" = "h" ]'
mk "$T/4"; fullday "$T/rr4"; GATE_CHANGED="runtime/tests/t_b.c android/native/x.c" S2A_RUN_ROOT=$T/rr4 bash runtime/gate.sh > "$T/4.out" 2>&1
ck "④ 完整门禁、同 ②：跑 a b（真 $(built)）" '[ "$(built)" = "a b" ]'
mk "$T/5"; GATE_BUILD_ONLY=1 GATE_CHANGED="runtime/tests/t_b.c tools/gen_flags.py" S2A_RUN_ROOT=$T/rr5 bash runtime/gate.sh > "$T/5.out" 2>&1
ck "⑤ 只编、源 + 生成器脚本：三组全编（真 $(built)）" '[ "$(built)" = "a b h" ]'
mk "$T/6"; fullday "$T/rr6"; GATE_CHANGED=android/native/inc/h.h S2A_RUN_ROOT=$T/rr6 bash runtime/gate.sh > "$T/6.out" 2>&1
ck "⑥ 完整门禁、只改被 h 组包含的目录外头文件：只跑 h（真「$(built)」）" '[ "$(built)" = "h" ]'
mk "$T/7"; fullday "$T/rr7"; GATE_CHANGED="runtime/tests/t_b.c android/native/inc/lone.h" S2A_RUN_ROOT=$T/rr7 bash runtime/gate.sh > "$T/7.out" 2>&1
ck "⑦ 完整门禁、源 + 没人 include 的头：三组全跑（真 $(built)）" '[ "$(built)" = "a b h" ]'
mk "$T/8"; printf 'import sys\nsys.exit(3)\n' > tools/include_closure.py
GATE_BUILD_ONLY=1 GATE_CHANGED="runtime/tests/t_b.c android/native/inc/h.h" S2A_RUN_ROOT=$T/rr8 bash runtime/gate.sh > "$T/8.out" 2>&1
ck "⑧ 只编、源 + 头、闭包脚本出错：三组全编（真 $(built)）" '[ "$(built)" = "a b h" ]'
mk "$T/9"; fullday "$T/rr9"; sed -i.bak 's#cc -o build/tests/t_\([a-z]\) runtime/tests/#cc -o build/tests/t_\1 $(CURDIR)/runtime/tests/#' Makefile && rm -f Makefile.bak && git -c user.email=t@t -c user.name=t commit -qam abs
GATE_CHANGED=runtime/tests/t_b.c S2A_RUN_ROOT=$T/rr9 bash runtime/gate.sh > "$T/9.out" 2>&1
ck "⑨ 完整门禁、Makefile 绝对路径、只改 t_b.c：跑 b（真「$(built)」）" '[ "$(built)" = "b" ]'
mk "$T/10"; fullday "$T/rr10"; mkdir -p runtime/tests/mk; printf '# 用 NVN_TEST_LIB\n' > runtime/tests/mk/a.mk
printf 'int lib(void){return 0;}\n' > android/native/lib.c
printf 'native-test-prereq:\n\t@mkdir -p build\n\tcc -c -o build/lib.o android/native/lib.c\n' >> Makefile
git add -A && git -c user.email=t@t -c user.name=t commit -qm pre
GATE_CHANGED=android/native/lib.c S2A_RUN_ROOT=$T/rr10 bash runtime/gate.sh > "$T/10.out" 2>&1
ck "⑩ 完整门禁、只改共用前置的源：用前置的 a 照跑（真「$(built)」）" 'case " $(built) " in *" a "*) true;; *) false;; esac'
h=android/native/inc/h.h; alias_h=android/native/inc/alias.h; lone=android/native/inc/lone.h
mk "$T/11"; fullday "$T/rr11"
printf '#pragma once\n#include "./h.h"\n' > "$alias_h"
printf '#pragma once\n#define HV 3\n#include "./alias.h"\n' > "$h"
printf '#include "../../android/native/inc/alias.h"\n' >> runtime/tests/t_a.c
git add "$alias_h"
roots=("$h" "./$alias_h" "$lone")
expected=$(for root in "${roots[@]}"; do
  printf '%s\n' "$root"; python3 -B tools/include_closure.py "$root"; echo .
done)
batch=$(python3 -B tools/include_closure.py --per-root "${roots[@]}")
ck "⑪ 逐头批量闭包等于单头结果（循环、路径别名、空闭包）" \
  '[ "$batch" = "$expected" ] && [ "$(python3 -B tools/include_closure.py "$alias_h")" = "$(printf "runtime/tests/t_a.c\nruntime/tests/t_h.c")" ]'

real_python=$(command -v python3); mkdir "$T/bin"
printf '%s\n' '#!/bin/sh' 'case "$*" in *tools/include_closure.py*) printf "\n" >> "$CLOSURE_CALLS";; esac' \
  'exec "$REAL_PYTHON" "$@"' > "$T/bin/python3"
chmod +x "$T/bin/python3"; : > "$T/calls"
PATH="$T/bin:$PATH" REAL_PYTHON="$real_python" CLOSURE_CALLS="$T/calls" GATE_CHANGED="$h $alias_h" S2A_RUN_ROOT=$T/rr11 \
  bash runtime/gate.sh > "$T/11.out" 2>&1
calls=$(wc -l < "$T/calls" | tr -d ' ')
ck "⑫ 完整门禁、两个有源依赖的头：只跑 a h（真 $(built)），闭包脚本只起一次（真 ${calls}）" \
  '[ "$(built)" = "a h" ] && [ "$calls" = 1 ]'

mk "$T/12"; fullday "$T/rr12"
GATE_CHANGED="$h $lone" S2A_RUN_ROOT=$T/rr12 bash runtime/gate.sh > "$T/12.out" 2>&1
ck "⑬ 完整门禁、两个头中有一个空闭包：三组全跑（真 $(built)）" '[ "$(built)" = "a b h" ]'

mk "$T/13"; fullday "$T/rr13"
printf 'print("%s\\nruntime/tests/t_h.c\\n.\\n%s\\nruntime/tests/t_a.c\\n.")\nraise SystemExit(3)\n' "$h" "$lone" > tools/include_closure.py
GATE_CHANGED="$h $lone" S2A_RUN_ROOT=$T/rr13 bash runtime/gate.sh > "$T/13.out" 2>&1
ck "⑭ 完整门禁、闭包脚本输出后退出失败：三组全跑（真 $(built)）" '[ "$(built)" = "a b h" ]'

mk "$T/14"; fullday "$T/rr14"
printf 'print("%s\\nruntime/tests/t_h.c\\n.\\n%s\\nruntime/tests/t_a.c")\n' "$h" "$lone" > tools/include_closure.py
GATE_CHANGED="$h $lone" S2A_RUN_ROOT=$T/rr14 bash runtime/gate.sh > "$T/14.out" 2>&1
ck "⑮ 完整门禁、闭包输出在第二个头截断：三组全跑（真 $(built)）" '[ "$(built)" = "a b h" ]'

mk "$T/15"; fullday "$T/rr15"
printf 'print("%s\\nruntime/tests/t_h.c\\n.\\n%s\\nnot-a-source\\n.")\n' "$h" "$lone" > tools/include_closure.py
GATE_CHANGED="$h $lone" S2A_RUN_ROOT=$T/rr15 bash runtime/gate.sh > "$T/15.out" 2>&1
ck "⑯ 完整门禁、闭包输出格式不对：三组全跑（真 $(built)）" '[ "$(built)" = "a b h" ]'
[ $bad = 0 ] || { for i in {1..15}; do echo "== $i"; tail -5 "$T/$i.out"; done; }
exit $bad
