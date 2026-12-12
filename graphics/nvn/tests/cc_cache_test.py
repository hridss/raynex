#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
"""tools/cc_cache.py（变异测试用的进程内目标文件复用）自身的用例，期望值手写：
① 同一源文件链两次 → 第二次命中，退出码照旧 3
② .c 不变、只改它包含的头文件（3 → 7）→ 不命中旧件，退出码 7（改头文件的变异不会拿到旧目标文件）
③ 同一路径改源文件内容（5 → 6）→ 退出码 6
④ S2A_CC_CACHE_OFF=1 → 不计命中，结果照旧
⑤ 编译错误 → 返回非零，check=True 时抛 CalledProcessError
⑥ 依赖表保留转义空格与续行；只改带空格路径的头文件 → 不命中旧件，退出码 17
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / 'tools'))
import cc_cache  # noqa: E402

CC = os.environ.get('CC', 'cc')
bad, n = [], 0


def ok(cond, what, got=''):
    global n
    n += 1
    print(('✓ ' if cond else '✗ ') + what + ('' if cond else f'（真结果 {got}）'))
    if not cond: bad.append(what)


def build(td, name, code):
    src = Path(td) / (name + '.c'); src.write_text(code)
    exe = Path(td) / name
    r = cc_cache.run([CC, '-std=c11', '-Wall', '-Werror', '-I' + td, str(src), '-o', str(exe)], capture_output=True, text=True)
    return r, exe


with tempfile.TemporaryDirectory(prefix='cc-cache-test-') as td:
    hdr = Path(td) / 'val.h'; hdr.write_text('#define VAL 3\n')
    code = '#include "val.h"\nint main(void) { return VAL; }\n'
    r, exe = build(td, 'hdr', code)
    ok(r.returncode == 0 and subprocess.run([str(exe)]).returncode == 3, '首次编出退出码 3', r.stderr)
    h0 = cc_cache.STATS['hit']
    r, exe = build(td, 'hdr', code)
    ok(cc_cache.STATS['hit'] - h0 == 1 and subprocess.run([str(exe)]).returncode == 3, '① 第二次命中、退出码 3', cc_cache.STATS)
    hdr.write_text('#define VAL 7\n'); h0 = cc_cache.STATS['hit']
    r, exe = build(td, 'hdr', code)
    rc = subprocess.run([str(exe)]).returncode
    ok(cc_cache.STATS['hit'] - h0 == 0 and rc == 7, '② 只改头文件：不命中，退出码 7', rc)
    build(td, 'src', 'int main(void) { return 5; }\n')
    r, exe = build(td, 'src', 'int main(void) { return 6; }\n')
    rc = subprocess.run([str(exe)]).returncode
    ok(rc == 6, '③ 改源文件：退出码 6', rc)
    os.environ['S2A_CC_CACHE_OFF'] = '1'
    try:
        h0 = cc_cache.STATS['hit']
        r, exe = build(td, 'src', 'int main(void) { return 6; }\n')
        ok(cc_cache.STATS['hit'] - h0 == 0 and subprocess.run([str(exe)]).returncode == 6, '④ 关缓存：不计命中，退出码 6')
    finally:
        del os.environ['S2A_CC_CACHE_OFF']
    r, _ = build(td, 'broken', 'int main(void) { return x; }\n')
    ok(r.returncode != 0 and 'x' in r.stderr, '⑤ 编译错误照样非零并带报错', r.returncode)
    try:
        src = Path(td) / 'broken.c'
        cc_cache.run([CC, str(src), '-o', str(Path(td) / 'b2')], check=True, capture_output=True, text=True)
        ok(False, '⑤ check=True 编译错误抛异常', '没抛')
    except subprocess.CalledProcessError:
        ok(True, '⑤ check=True 编译错误抛异常')

    depfile = Path(td) / 'paths.d'
    depfile.write_text('out.o: main.c include/plain.h \\\n include/with\\ space.h\n')
    deps = cc_cache._deps(depfile)
    ok(deps == ['main.c', 'include/plain.h', 'include/with space.h'], '⑥ 保留依赖路径的转义空格与续行', deps)

    hdr = Path(td) / 'with space' / 'val.h'
    hdr.parent.mkdir()
    hdr.write_text('#define VAL 3\n')
    code = '#include "with space/val.h"\nint main(void) { return VAL; }\n'
    r, exe = build(td, 'space', code)
    ok(r.returncode == 0 and subprocess.run([str(exe)]).returncode == 3, '⑥ 首次编译：退出码 3', r.stderr)
    h0 = cc_cache.STATS['hit']
    r, exe = build(td, 'space', code)
    ok(r.returncode == 0 and cc_cache.STATS['hit'] - h0 == 1 and subprocess.run([str(exe)]).returncode == 3,
       '⑥ 头文件不变：命中，退出码 3', cc_cache.STATS)
    hdr.write_text('#define VAL 17\n')
    h0 = cc_cache.STATS['hit']
    r, exe = build(td, 'space', code)
    rc = subprocess.run([str(exe)]).returncode if r.returncode == 0 else None
    hits = cc_cache.STATS['hit'] - h0
    ok(hits == 0 and rc == 17, '⑥ 只改带空格路径的头文件：不命中，退出码 17', f'命中 {hits}，退出码 {rc}')

print(f'期望 {n} 项全符 → 真结果 ' + ('全符' if not bad else f'{len(bad)} 项不符：' + '；'.join(bad)))
sys.exit(1 if bad else 0)
