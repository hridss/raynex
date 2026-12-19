#!/bin/bash
# 门禁覆盖：runtime/fix/e0f3ccfaf50065ae.tsv runtime/rewriter/rewriter.c
# 0400486024DEC000 主程序 e0f3ccfaf50065ae 修补表里影片播放器的 6 处改字（取自 nxnative MATCH_CUTS）：bash tests/fix_oot_movie_test.sh
# 仓库不带游戏原件：合成模块代码段 0x100 起放四段（各段后接 ret），原字原样取自真表：
#   0x100 cinc w8, w28, ge（1a9cb788）  0x108 ldr w9, [x0, #0x20]（b9402009）
#   0x110 ldr w8, [x20, #0x2f8]; add w8, w8, #1（b942fa88 11000508）  0x11c 同上（首次绘制）
# 期望按 AArch64 编码手写，不跑被测实现：
#   ① 真表里影片的改字恰好 6 行 c main word，原字依次 1a9cb788 / b9402009 / b942fa88 / 11000508 / b942fa88 / 11000508
#   ② 平移后改写：mov w8, #2 / mov w9, #3 / ldr x8, [x20, #0x10]; ldr w8, [x8, #0xc] ×2，日志六行修补、0 缺口、退出码 0
#   ③ 反证：不给表仍是原指令
set -u; H=$(cd "$(dirname "$0")/.." && pwd); T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; bad=0
ck() { if eval "$2"; then echo "通 $1"; else echo "不通 $1"; bad=1; fi; }
PY=${S2A_PY:-$HOME/.raynex/venv/bin/python3}; [ -x "$PY" ] || PY=python3
REW=${REW:-$(python3 "$H/pack/rewriter.py" c-path 2>/dev/null | tail -1)}; [ -x "$REW" ] || { echo "不通 取不到 C 改写器（python3 pack/rewriter.py c-path）"; exit 1; }
TAB=$H/runtime/fix/e0f3ccfaf50065ae.tsv
mkdir -p "$T/exefs"
$PY - "$T/exefs/main" <<'EOF'
import struct, sys
code = [0x1a9cb788, 0xd65f03c0, 0xb9402009, 0xd65f03c0, 0xb942fa88, 0x11000508, 0xd65f03c0, 0xb942fa88, 0x11000508, 0xd65f03c0]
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
grep -v '^#' "$TAB" | awk -F'\t' '$1 == "c" && $4 == "word" && $3 ~ /^3b5/' > "$T/movie.tsv"
orig=$(awk -F'\t' '{print $5}' "$T/movie.tsv" | tr '\n' ' ')
ck "① 真表影片改字六行，原字依次对（实：$(grep -c . "$T/movie.tsv") 行 ${orig}）" '[ "$(grep -c . "$T/movie.tsv")" = 6 ] && [ "$orig" = "1a9cb788 b9402009 b942fa88 11000508 b942fa88 11000508 " ]'
# 真偏移 → 合成段：0x3b5d084 → 0x100、0x3b5cb20 → 0x108、0x3b5c7c4 / c8 → 0x110 / 0x114、0x3b5c908 / 0c → 0x11c / 0x120
$PY -c "import sys
m = {0x3b5d084: 0x100, 0x3b5cb20: 0x108, 0x3b5c7c4: 0x110, 0x3b5c7c8: 0x114, 0x3b5c908: 0x11c, 0x3b5c90c: 0x120}
for l in open(sys.argv[1]):
    f = l.rstrip('\\n').split('\\t'); f[2] = '%x' % m[int(f[2], 16)]; print('\\t'.join(f))" "$T/movie.tsv" > "$T/shift.tsv"
dis() { $PY - "$1/main.patched.bin" <<'EOF'
import sys
from capstone import Cs, CS_ARCH_ARM64, CS_MODE_ARM
b = open(sys.argv[1], 'rb').read(); md = Cs(CS_ARCH_ARM64, CS_MODE_ARM)
print(';'.join(f'{i.mnemonic} {i.op_str}'.strip() for i in md.disasm(b[0x100:0x128], 0x100)))
EOF
}
gaps() { local c; c=$(grep -vc '^#' "$1/main.gaps.tsv" 2>/dev/null); echo "${c:-0}"; }
want2='mov w8, #2;ret;mov w9, #3;ret;ldr x8, [x20, #0x10];ldr w8, [x8, #0xc];ret;ldr x8, [x20, #0x10];ldr w8, [x8, #0xc];ret'
want3='cinc w8, w28, ge;ret;ldr w9, [x0, #0x20];ret;ldr w8, [x20, #0x2f8];add w8, w8, #1;ret;ldr w8, [x20, #0x2f8];add w8, w8, #1;ret'
mkdir -p "$T/fix"; S2A_FIX_TSV="$T/shift.tsv" "$REW" "$T/exefs/main" "$T/fix" main > "$T/fix.log" 2>&1; r2=$?; d2=$(dis "$T/fix")
ck "② 改写成每帧最多 2 张 / 上限 3 / 帧号读播放器已取张数，日志六行修补、0 缺口、rc 0（实：${d2}，修补行 $(grep -c '游戏缺陷修补：main+0x1[0-2]' "$T/fix.log")，缺口 $(gaps "$T/fix")，rc ${r2}）" \
  '[ "$d2" = "$want2" ] && [ "$(grep -c "游戏缺陷修补：main+0x1[0-2]" "$T/fix.log")" = 6 ] && [ "$(gaps "$T/fix")" = 0 ] && [ "$r2" = 0 ]'
mkdir -p "$T/none"; env -u S2A_FIX_TSV "$REW" "$T/exefs/main" "$T/none" main > "$T/none.log" 2>&1; r3=$?; d3=$(dis "$T/none")
ck "③ 反证：不给表仍是原指令（实：${d3}，rc ${r3}）" '[ "$d3" = "$want3" ] && [ "$r3" = 0 ]'
[ $bad = 0 ] && echo "✓ fix_oot_movie_test" || { echo "✗ fix_oot_movie_test"; exit 1; }
