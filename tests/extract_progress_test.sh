#!/bin/bash
# S2Arm 抽取（graphics/tools/shbake/nxsh_extract.py）最后那段普通文件按文件写进度（约 5 秒）：原先按份（8 × J 份）完成一份进一格，一份要几分钟，
#   一款大型赛车游戏 Windows 出包「抽取着色器 4/4」两小时以上进度不动、看着像卡住（12-02）。期望全部手写：
#   ① wait_progress（线程池 4 份 × 25 个文件、每个文件给共享计数加一，外加 2 个大文件分段）：进度行里出现不是 25 的倍数的计数（比按份细），
#      计数只增不减，最后一行 = 总数 102 / 102。反证：同一组任务按份报（原写法：完成一份 step 一格）只会出现 0 / 1 / … / 6 这 7 种计数
#   ② 端到端：真起 nxsh_extract.py（进程池 spawn，计数经初始化交进工作进程）扫 30 个小文件，J=2：退 0，进度文件里「抽取·S2Arm」最后一行 = 30 / 30
#      （原写法总数是 8 × J = 16 份 + 分段数，不等于文件数）
set -u; H=$(cd "$(dirname "$0")/.." && pwd); PY=${S2A_PY:-$HOME/.raynex/venv/bin/python3}   # 钉版解释器（抽取经 unity_res 用到 lz4），同其它工具单测
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
exec "$PY" - "$H" "$T" <<'PY'
import os, subprocess, sys, time, threading, concurrent.futures as cf, multiprocessing as mp
H, T = sys.argv[1], sys.argv[2]
sys.path.insert(0, os.path.join(H, 'graphics', 'tools', 'shbake')); sys.path.insert(0, os.path.join(H, 'tools'))
bad = 0
def ck(msg, ok):
    global bad
    print(('通 ' if ok else '不通 ') + msg); bad += not ok
import progress, nxsh_extract as nx
def lines(path, stage):
    return [tuple(int(x) for x in l.rstrip('\n').split('\t')[2:4]) for l in open(path, encoding='utf-8') if l.split('\t')[1] == stage]
# ①
pf = os.path.join(T, 'p1.tsv'); os.environ['S2A_PROGRESS'] = pf
cnt = mp.Value('q', 0)
def part(n):
    for _ in range(n):
        time.sleep(0.02)
        with cnt.get_lock(): cnt.value += 1
    return n
if not hasattr(nx, 'wait_progress'): ck('① 按文件报：nxsh_extract 没有 wait_progress', False)
else:
    with cf.ThreadPoolExecutor(4) as ex:
        fw = [ex.submit(part, 25) for _ in range(4)]; fz = [ex.submit(time.sleep, 0.05) for _ in range(2)]
        nx.wait_progress(fw, fz, cnt, 100, progress.Ticker('测', 102, every=0), poll=0.05)
    got = lines(pf, '测'); done = [d for d, _ in got]
    ck(f'① 按文件报：出现非 25 倍数的计数（{sorted(set(done))[:8]}…）、只增不减、最后 102/102（真 {got[-1]}）',
       any(d % 25 and d < 100 for d in done) and done == sorted(done) and got[-1] == (102, 102))
# ② 端到端
R = os.path.join(T, 'rom'); os.makedirs(R)
for i in range(30): open(os.path.join(R, f'f{i:02d}.bin'), 'wb').write(os.urandom(64))
pf2 = os.path.join(T, 'p2.tsv'); open(pf2, 'w').close()
env = dict(os.environ, S2A_PROGRESS=pf2, J='2')
r = subprocess.run([sys.executable, os.path.join(H, 'graphics', 'tools', 'shbake', 'nxsh_extract.py'), os.path.join(T, 'out'), R], env=env, capture_output=True, text=True)
g2 = lines(pf2, '抽取·S2Arm')
ck(f'② 端到端：退 0（真 {r.returncode}）、「抽取·S2Arm」最后一行 = 30/30（真 {g2[-1] if g2 else "无"}）', r.returncode == 0 and g2 and g2[-1] == (30, 30))
if r.returncode: print(r.stderr[-1500:])
# ③ 开跑就报 0（12-05：Windows 首次出包，直连抽取跑满后 S2Arm 抽取的计数要等盘点 / 探字典 / 读文件头做完才第一次出现，整单进度停 33 秒）：
#    两个抽取器起跑先按资源文件总数（这里 30）写一行 0、名字同后面的计数。S2Arm：同一局 ② 里「抽取·S2Arm」第一行 = 0/30、且 0 行有两条（开跑一条 + 最后那段计数起头一条；
#    改前只有后一条）。直连抽取：借仓里一份配置档、给一个不是 NSO 的 main，解析 main 前就该写出「直连库·直连抽取」0/30（改前计数在解析 main 之后，这里一行没有）
z2 = [x for x in g2 if x[0] == 0]
ck(f'③ S2Arm 开跑就报 0：第一行 = 0/30（真 {g2[0] if g2 else "无"}）、0 行 2 条（真 {len(z2)}）', bool(g2) and g2[0] == (0, 30) and len(z2) == 2)
M = os.path.join(T, 'main'); open(M, 'wb').write(b'not an nso')
pf3 = os.path.join(T, 'p3.tsv'); open(pf3, 'w').close()
r3 = subprocess.run([sys.executable, os.path.join(H, 'translator', 'shader_split.py'), R, M, os.path.join(T, 'pkg3'), *(os.path.join(T, n) for n in ('m.tsv', 'f.tsv', 'p.tsv'))],
                    env=dict(os.environ, S2A_PROGRESS=pf3, J='2', DM_GAME='01002B30028F6000'), capture_output=True, text=True)
g3 = lines(pf3, '直连库·直连抽取')
ck(f'③ 直连抽取开跑就报 0：第一行 = 0/30（真 {g3[0] if g3 else "无"}；本局退 {r3.returncode}）', bool(g3) and g3[0] == (0, 30))
# ④ 直连库的步序计数（12-05）：名字 = 出包里程碑这一步的标签「编译着色器库」（整单只对同名步序计数放宽「总数 ≥ 20」），第一步写 0/5、第二步 1/5
sys.path.insert(0, os.path.join(H, 'graphics', 'tools', 'direct')); import direct_lib
G = os.path.join(T, 'g'); os.makedirs(os.path.join(G, 'romfs')); os.makedirs(os.path.join(G, 'exefs')); open(os.path.join(G, 'exefs', 'main'), 'wb').close()
pf4 = os.path.join(T, 'p4.tsv'); os.environ['S2A_PROGRESS'] = pf4
lb = direct_lib.Lib([G, os.path.join(T, 'o4')]); lb.prog('一'); lb.prog('二')
g4 = lines(pf4, '编译着色器库')
ck(f'④ 直连库步序计数名「编译着色器库」：0/5、1/5（真 {g4}）', g4 == [(0, 5), (1, 5)])
print('抽取按文件进度单测全过' if not bad else '抽取按文件进度单测有不通'); sys.exit(1 if bad else 0)
PY
