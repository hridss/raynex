#!/bin/bash
# 门禁覆盖：runtime/fix/feae83dc9e9fb34c.tsv runtime/rewriter/rewriter.c
# 0100ACD0163D0000 1.0.5 游戏缺陷修补表（runtime/fix/feae83dc9e9fb34c.tsv，任务环入队 / 出队补屏障；社区实测、我方未验）：bash tests/fix_bat_queue_test.sh
# 仓库不带游戏原件：合成模块代码段 0x100 起放入队 4 条（真偏移 0xc5ae24..0xc5ae30）+ 随后的 str w8,[x19,#0x18] + ret，
#   0x120 起放出队三条（真偏移 0xc5ab8c / 0xc5ab94 / 0xc5ab98；中间 0xc5ab90 原文不在表里，用 nop 占位）+ ret；原字原样取自真表。
# 期望按 AArch64 编码手写，不跑被测实现：
#   ① 真表恰好七行 c main word
#   ② 平移后改写：0x100 and x11, x10, #0xffff / str x8, [x9, x11, lsl #3] / dmb ishst / add w8, w10, #1 / str w8, [x19, #0x18] / ret，
#      0x120 dmb ishld / nop / and x9, x8, #0xffff / ldr x8, [x19] / ret；日志七行「游戏缺陷修补」、0 缺口、退出码 0
#   ③ 反证：不给表时两段仍是原指令（入队重读队尾、出队重读队首，没有屏障）
set -u; H=$(cd "$(dirname "$0")/.." && pwd); T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; bad=0
ck() { if eval "$2"; then echo "通 $1"; else echo "不通 $1"; bad=1; fi; }
PY=${S2A_PY:-$HOME/.raynex/venv/bin/python3}; [ -x "$PY" ] || PY=python3
REW=${REW:-$(python3 "$H/pack/rewriter.py" c-path 2>/dev/null | tail -1)}; [ -x "$REW" ] || { echo "不通 取不到 C 改写器（python3 pack/rewriter.py c-path）"; exit 1; }
TAB=$H/runtime/fix/feae83dc9e9fb34c.tsv
mkdir -p "$T/exefs"
$PY - "$T/exefs/main" <<'EOF'
import struct, sys
code = [0x92403d4a, 0xf82a7928, 0xb9401a68, 0x11000508, 0xb9001a68, 0xd65f03c0, 0xd503201f, 0xd503201f,   # 0x100 入队 4 条 + str w8,[x19,#0x18] + ret，0x118 / 0x11c 补位
        0xf9400268, 0xd503201f, 0xb9401e69, 0x92403d29, 0xd65f03c0]                                         # 0x120 出队：ldr x8,[x19] / nop / ldr w9,[x19,#0x1c] / and x9,x9,#0xffff / ret
text = bytearray(0x1000); struct.pack_into('<II', text, 0, 0x14000040, 0x1000); struct.pack_into('<%dI' % len(code), text, 0x100, *code)
ro = bytearray(0x1000); EH, EF = 0x100, 0x200
struct.pack_into('<4sIIIii', ro, 0, b'MOD0', 0, 0, 0, EH, EH + 0x20)
struct.pack_into('<BBBBiIii', ro, EH, 1, 0x1B, 0x03, 0x3B, (0x1000 + EF) - (0x1000 + EH + 4), 1, 0x100 - (0x1000 + EH), (0x1000 + EF + 0x18) - (0x1000 + EH))
cie = struct.pack('<II', 0x14, 0) + bytes([1]) + b'zR\0' + bytes([4, 0x78, 30, 1, 0x1B]) + bytes(7)
ro[EF:EF + 0x18] = cie; f = 0x1000 + EF + 0x18
struct.pack_into('<IIii', ro, EF + 0x18, 0x10, (f + 4) - (0x1000 + EF), 0x100 - (f + 8), 4 * len(code))
text, ro, data = bytes(text), bytes(ro), bytes(0x1000)
h = bytearray(0x100); h[:4] = b'NSO0'; fo = 0x100
for k, (mo, seg) in enumerate(((0, text), (0x1000, ro), (0x2000, data))):
    struct.pack_into('<III', h, 0x10 + 0x10 * k, fo + 0x1000 * k, mo, len(seg)); struct.pack_into('<I', h, 0x60 + 4 * k, len(seg))
h[0x40:0x50] = bytes(range(16))
open(sys.argv[1], 'wb').write(bytes(h) + text + ro + data)
EOF
rows=$(grep -v '^#' "$TAB" | awk -F'\t' '$1 == "c" && $2 == "main" && $4 == "word"' | grep -c .)
ck "① 真表七行 c main word（实：${rows} 行）" '[ "$rows" = 7 ] && [ "$(grep -v "^#" "$TAB" | grep -c .)" = 7 ]'
dis() { $PY - "$1/main.patched.bin" <<'EOF'
import sys
from capstone import Cs, CS_ARCH_ARM64, CS_MODE_ARM
b = open(sys.argv[1], 'rb').read(); md = Cs(CS_ARCH_ARM64, CS_MODE_ARM)
print(';'.join(f'{i.mnemonic} {i.op_str}'.strip() for i in md.disasm(b[0x100:0x118] + b[0x120:0x134], 0x100)))
EOF
}
gaps() { local c; c=$(grep -vc '^#' "$1/main.gaps.tsv" 2>/dev/null); echo "${c:-0}"; }
want2='and x11, x10, #0xffff;str x8, [x9, x11, lsl #3];dmb ishst;add w8, w10, #1;str w8, [x19, #0x18];ret;dmb ishld;nop;and x9, x8, #0xffff;ldr x8, [x19];ret'
want3='and x10, x10, #0xffff;str x8, [x9, x10, lsl #3];ldr w8, [x19, #0x18];add w8, w8, #1;str w8, [x19, #0x18];ret;ldr x8, [x19];nop;ldr w9, [x19, #0x1c];and x9, x9, #0xffff;ret'
# 入队四行平移到 0x100 起、出队三行平移到 0x120 起（各段相对真偏移的位移不同）
$PY -c "import sys
for l in open(sys.argv[1]):
    if not l.strip() or l.startswith('#'): continue
    f = l.rstrip('\\n').split('\\t'); o = int(f[2], 16)
    f[2] = '%x' % (o - 0xc5ae24 + 0x100 if o >= 0xc5ae24 else o - 0xc5ab8c + 0x120); print('\\t'.join(f))" "$TAB" > "$T/shift.tsv"
mkdir -p "$T/fix"; S2A_FIX_TSV="$T/shift.tsv" "$REW" "$T/exefs/main" "$T/fix" main > "$T/fix.log" 2>&1; r2=$?; d2=$(dis "$T/fix")
ck "② 入队存储屏障、出队读取屏障，日志七行修补、0 缺口、rc 0（实：${d2}，修补行 $(grep -c '游戏缺陷修补：main+0x1[0-3]' "$T/fix.log")，缺口 $(gaps "$T/fix")，rc ${r2}）" \
  '[ "$d2" = "$want2" ] && [ "$(grep -c "游戏缺陷修补：main+0x1[0-3]" "$T/fix.log")" = 7 ] && [ "$(gaps "$T/fix")" = 0 ] && [ "$r2" = 0 ]'
mkdir -p "$T/none"; env -u S2A_FIX_TSV "$REW" "$T/exefs/main" "$T/none" main > "$T/none.log" 2>&1; r3=$?; d3=$(dis "$T/none")
ck "③ 反证：不给表仍是原指令、没有屏障（实：${d3}，rc ${r3}）" '[ "$d3" = "$want3" ] && [ "$r3" = 0 ]'
[ $bad = 0 ] && echo "✓ fix_bat_queue_test" || { echo "✗ fix_bat_queue_test"; exit 1; }
