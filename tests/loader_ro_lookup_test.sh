#!/bin/bash
# 门禁覆盖：runtime/src/loader.c
# nn::ro::LookupSymbol 直连跳板：直连命中 → 宿主图形层地址（= 导入槽）、不命中 → sdk 原定义、通用模式不挂、sdk 无定义 → 0xA16。
set -u
H=$(cd "$(dirname "$0")/.." && pwd)
cd "$H"
CC=${CC:-cc}
# 被测的跳板是 AArch64 汇编（loader.c s2a_ro_lookup_tramp 在 __aarch64__ 下才编）：别的架构（x86_64 的 Linux 门禁机）测不了，退 75 = 未就绪，不算红
case $("$CC" -dumpmachine 2> /dev/null) in aarch64*|arm64*) ;; *) echo "loader_ro_lookup 跳过：编译目标不是 AArch64（$("$CC" -dumpmachine 2> /dev/null)），跳板只在 AArch64 上有"; exit 75;; esac
mkdir -p build/tests
INC="-Iruntime/include -Iruntime/src -Itests/support/hoststub"
"$CC" -std=c11 -Wall -Wextra -Werror -DS2A_UNIT_TEST -D_GNU_SOURCE $INC \
  -c runtime/src/loader.c -o build/tests/loader_ro_lookup_loader.o || { echo "不通 loader.c 编译"; exit 1; }
"$CC" -std=c11 -Wall -Wextra -Werror -D_GNU_SOURCE -Iruntime/include -Iruntime/src \
  -o build/tests/loader_ro_lookup tests/loader_ro_lookup.c runtime/src/nrodefer.c runtime/src/snapsw.c build/tests/loader_ro_lookup_loader.o -pthread \
  || { echo "不通 loader_ro_lookup 链接"; exit 1; }
build/tests/loader_ro_lookup && echo "loader_ro_lookup 自测 通过" || { echo "loader_ro_lookup 自测 失败"; exit 1; }
