#!/bin/bash
# 门禁覆盖：tools/ab_origin.py tools/ab_fixed.sh
# 对照局起点声明与核对单测（tools/ab_origin.py；tools/ab_fixed.sh perf 接线，约 5 秒）：bash tests/ab_origin_test.sh
# 夹具全合成：小目录当起点、PIL 画两种图当恢复后第 1 秒截图、手写 host.log；ab_fixed.sh 用替身 entry_check（按局环境 STUB_IMG 放截图、写 MARK）。期望按规则手写：
#   declare：cold 不要起点；snapshot / save_seed 没给起点、起点不在、空目录、类型不认 → 退出 2（拒跑）
#   verify：同一快照、第 1 秒画面同基准 → 计入；画面不同 / 缺截图 → 不计入；局里起点被改写（游戏自动存档写回起点）→ 不计入；
#           存档种子灌的是这份 → 计入、是别的 → 不计入；冷启动带了存档 → 不计入；没声明（改前的局）→ 退出 2
#   ab_fixed.sh perf：A1 B1 B2 A2，B 组起点画面与第一局不同 → B 组全不计入、整次不判（退出 3，判据脚本不跑）
set -u; H=$(cd "$(dirname "$0")/.." && pwd); T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; bad=0
PY=${S2A_PY:-$HOME/.raynex/venv/bin/python3}; [ -x "$PY" ] || PY=python3
ck() { if eval "$2"; then echo "通 $1"; else echo "不通 $1"; bad=1; fi; }
O="$PY $H/tools/ab_origin.py"
$PY - "$T" <<'EOF'
import sys
from PIL import Image, ImageDraw
t = sys.argv[1]
a = Image.new('RGB', (640, 360), (30, 120, 40)); ImageDraw.Draw(a).rectangle((200, 80, 440, 300), fill=(200, 180, 90)); a.save(f'{t}/same.png')
b = Image.new('RGB', (640, 360), (20, 30, 160)); ImageDraw.Draw(b).ellipse((40, 40, 300, 330), fill=(240, 240, 240)); b.save(f'{t}/other.png')
EOF
mkdir -p "$T/snap/sub" "$T/seed/account" "$T/empty"; echo x > "$T/snap/mem.bin"; echo y > "$T/snap/sub/s.bin"; echo z > "$T/seed/account/game_data.sav"
$O declare "$T/r_cold" cold > /dev/null; r1=$?
$O declare "$T/r_x" snapshot > /dev/null; r2=$?; $O declare "$T/r_x" snapshot "$T/nope" > /dev/null; r3=$?
$O declare "$T/r_x" save_seed "$T/empty" > /dev/null; r4=$?; $O declare "$T/r_x" weird "$T/snap" > /dev/null; r5=$?
ck "① 声明：cold 0；没给起点 / 起点不在 / 空目录 / 类型不认都拒跑 2（实：$r1 $r2 $r3 $r4 ${r5}）" '[ "$r1 $r2 $r3 $r4 $r5" = "0 2 2 2 2" ]'
for r in s1 s2 s3 s4; do $O declare "$T/$r" snapshot "$T/snap" > /dev/null; echo 'S2A 标记 MARK：帧 1' > "$T/$r/host.log"; done
cp "$T/same.png" "$T/s1/b_after_01s.png"; cp "$T/same.png" "$T/s2/b_after_01s.png"; cp "$T/other.png" "$T/s3/b_after_01s.png"
$O verify "$T/s1" > /dev/null; v1=$?; $O verify "$T/s2" --ref "$T/s1" > /dev/null; v2=$?; $O verify "$T/s3" --ref "$T/s1" > /dev/null; v3=$?; $O verify "$T/s4" --ref "$T/s1" > /dev/null; v4=$?
ck "② 快照：基准局 0、同画面 0、画面不同 1、缺截图 1（实：$v1 $v2 $v3 ${v4}）" '[ "$v1 $v2 $v3 $v4" = "0 0 1 1" ]'
$O declare "$T/s5" snapshot "$T/snap" > /dev/null; echo 'S2A 标记 MARK：帧 1' > "$T/s5/host.log"; cp "$T/same.png" "$T/s5/b_after_01s.png"
echo autosave >> "$T/snap/sub/s.bin"; $O verify "$T/s5" --ref "$T/s1" > "$T/s5.out"; v5=$?
ck "③ 局里起点被改写（自动存档写回起点）→ 不计入 1，原因写明（实：$v5 $(cat "$T/s5.out" | cut -c1-80)）" '[ "$v5" = 1 ] && grep -q "起点在局里被改写" "$T/s5.out"'
$O declare "$T/d1" save_seed "$T/seed" > /dev/null; echo "S2A 带存档起局：account ← /var/mobile/Documents/sv_1/account（1 个文件，2 字节）" > "$T/d1/host.log"
$O declare "$T/d2" save_seed "$T/seed" > /dev/null; echo "S2A 带存档起局：account ← /var/mobile/Documents/sv_1/account（1 个文件，9 字节）" > "$T/d2/host.log"
$O verify "$T/d1" > /dev/null; w1=$?; $O verify "$T/d2" > /dev/null; w2=$?
ck "④ 存档种子：灌入行的文件数 / 字节数与种子相同 0（路径是手机上的副本也认）、字节数不同 1（实：$w1 ${w2}）" '[ "$w1 $w2" = "0 1" ]'
echo '首帧' > "$T/r_cold/host.log"; $O verify "$T/r_cold" > /dev/null; c1=$?
$O declare "$T/c2" cold > /dev/null; echo "S2A 带存档起局：account ← /x/account" > "$T/c2/host.log"; $O verify "$T/c2" > /dev/null; c2=$?
ck "⑤ 冷启动：没带存档 0、带了存档 1（实：$c1 ${c2}）" '[ "$c1 $c2" = "0 1" ]'
mkdir -p "$T/old"; echo 'S2A 标记 MARK：帧 1' > "$T/old/host.log"; $O verify "$T/old" > /dev/null; o1=$?
ck "⑥ 没声明起点的局（改前脚本跑的）→ 2 不计入（实：${o1}）" '[ "$o1" = 2 ]'
hd=$($O head "$T/s1" "$T/s3" "$T/old")
ck "⑦ 报告头三行：计入 / 不计入（原因）/ 没有声明" '[ "$(echo "$hd" | grep -c "^起点：snapshot snap .* · 计入")" = 1 ] && [ "$(echo "$hd" | grep -c "不计入：恢复后第 1 秒画面")" = 1 ] && [ "$(echo "$hd" | grep -c "没有声明")" = 1 ]'
# 清单模式（设备上的起点：调用方在设备上算「sha256  相对路径」清单交进来，同 sha256sum 输出）
mkdir -p "$T/dev/0"; echo a > "$T/dev/0/game_data.sav"; echo b > "$T/dev/0/option.sav"
$PY - "$T/dev" "$T/m1.txt" "$T/m2.txt" "$T/m3.txt" "$T/mbad.txt" <<'EOF2'
import hashlib, os, sys
d = sys.argv[1]; rows = []
for dp, _, fs in os.walk(d):
    for f in fs:
        p = os.path.join(dp, f); rows.append((hashlib.sha256(open(p, 'rb').read()).hexdigest(), './' + os.path.relpath(p, d)))
open(sys.argv[2], 'w').write(''.join(f'{h}  {p}\n' for h, p in sorted(rows, key=lambda r: r[1], reverse=True)))   # 倒序、带 ./：工具要自己规范化
open(sys.argv[3], 'w').write(''.join(f'{h}  {p}\n' for h, p in sorted(rows, key=lambda r: r[1])))
open(sys.argv[4], 'w').write(''.join(f'{("0" * 64) if p.endswith("option.sav") else h}  {p}\n' for h, p in rows))
open(sys.argv[5], 'w').write('不是清单行\n')
EOF2
$O declare "$T/m_a" save_seed --manifest "$T/m1.txt" > /dev/null; ma=$?; $O declare "$T/m_dir" save_seed "$T/dev" > /dev/null
same=$($PY -c "import json,sys; a=json.load(open(sys.argv[1])); b=json.load(open(sys.argv[2])); print(int(a['sha256'] == b['sha256'] and a['files'] == b['files'] == 2))" "$T/m_a/origin.json" "$T/m_dir/origin.json")
ck "⑩ 清单模式声明 0；乱序带 ./ 的清单与本机目录算出的哈希相同（跨平台同一口径）（实：${ma}，同 ${same}）" '[ "$ma" = 0 ] && [ "$same" = 1 ]'
$O verify "$T/m_a" --manifest "$T/m2.txt" > /dev/null; m1=$?
cp -R "$T/m_a" "$T/m_b"; $O verify "$T/m_b" --manifest "$T/m3.txt" > "$T/mb.out"; m2=$?
cp -R "$T/m_a" "$T/m_c"; $O verify "$T/m_c" > /dev/null; m3=$?
$O declare "$T/m_d" save_seed --manifest "$T/mbad.txt" > /dev/null; m4=$?
ck "⑪ 清单模式核：同内容换序 0、改了一个文件 1（点名 option.sav）、收局没交清单 1、清单有坏行声明拒跑 2（实：$m1 $m2 $m3 ${m4}）" \
  '[ "$m1 $m2 $m3 $m4" = "0 1 1 2" ] && grep -q "option.sav" "$T/mb.out"'
# ab_fixed.sh perf 接线：替身 entry_check 同真的一样起局先清空局目录（11-29：声明写进局目录会被删，判据永远不判），再按局环境 STUB_IMG 放第 1 秒截图
rm -f "$T/snap/sub/s.bin"; echo y > "$T/snap/sub/s.bin"
mkdir -p "$T/pt"; cat > "$T/pt/entry_check.sh" <<'EOF'
d=$3; rm -rf "$d"; mkdir -p "$d"; echo 'S2A 标记 MARK：帧 1' > "$d/host.log"; cp "$STUB_IMG" "$d/b_after_01s.png"; touch "$d/frames.tsv"
EOF
echo "0	0	0	0	0	0	0" > "$T/pad.tsv"
S2A_PRIVATE_TOOLS="$T/pt" S2A_PY="$PY" bash "$H/tools/ab_fixed.sh" perf t0 "$T/snap" "$T/pad.tsv@0" "STUB_IMG=$T/same.png" "STUB_IMG=$T/other.png" 2 "$T/perf" > "$T/perf.out" 2>&1; p1=$?
ck "⑧ ab_fixed perf：B 组起点画面不同 → B 组不计入、整次不判 3，判据没跑（实：rc ${p1}；$(grep -a '🔴' "$T/perf.out" | tail -1 | cut -c1-90)）" \
  '[ "$p1" = 3 ] && grep -aq "A 或 B 组一局不剩" "$T/perf.out" && [ -f "$T/perf/a1/origin.json" ] && [ -f "$T/perf/b2/origin.json" ]'
S2A_PRIVATE_TOOLS="$T/pt" S2A_PY="$PY" bash "$H/tools/ab_fixed.sh" perf t0 "$T/snap" "$T/pad.tsv@0" "STUB_IMG=$T/same.png" "STUB_IMG=$T/same.png" 2 "$T/perf2" > "$T/perf2.out" 2>&1; p2=$?
ck "⑨ ab_fixed perf：四局同起点 → 四局计入、进到判据（实：rc ${p2}，计入 $(grep -ac '· 计入' "$T/perf2.out") 局）" \
  '[ "$p2" != 3 ] && [ "$(grep -ac "· 计入" "$T/perf2.out")" = 4 ]'
[ $bad = 0 ] && echo "✓ ab_origin_test" || { echo "✗ ab_origin_test"; exit 1; }
