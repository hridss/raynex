#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
"""编译 + 链接命令的进程内目标文件复用（变异测试提速，12-03）。

变异测试一个进程里对同一组源文件编几十次可执行文件，每次只有被改的那一份不同（gs_replay 9 次 × 16 份不变源文件）。
run(cmd) 把「cc … a.c b.c … -o exe」拆成逐个源文件编译 + 一次链接：同一编译参数 + 同一源文件内容 + 同一组头文件内容
编出的目标文件相同，按（参数, 源路径, cwd, env）找条目，条目记着 -MD 依赖表里实际读过的全部文件与内容摘要，全部一致才复用；
改 .c 或改头文件拷贝的变异都会重编（头文件在键里，变异不会拿到旧目标文件）。只在本进程内有效，退出整目录删掉。
S2A_CC_CACHE_OFF=1 关闭（原样 subprocess.run，对照用）。不是「编译 + 链接成可执行文件」的命令原样交 subprocess.run。
"""
import atexit
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

SOURCE_SUFFIXES = ('.c', '.m')
VALUE_FLAGS = {'-o', '-include', '-imacros', '-isystem', '-iquote', '-idirafter', '-x', '-MF', '-MT', '-MQ',
               '-I', '-D', '-U', '-L', '-framework', '-arch', '-target', '-isysroot'}
_CACHE = {}       # 键 → [条目 {deps: [(路径, 摘要)], obj, out, err}]
_HASH = {}        # (路径, mtime_ns, size) → 摘要
_DIR = None
STATS = {'hit': 0, 'miss': 0}


def _digest(path):
    try:
        st = os.stat(path)
    except OSError:
        return None
    k = (path, st.st_mtime_ns, st.st_size)
    if k not in _HASH:
        with open(path, 'rb') as f:
            _HASH[k] = hashlib.sha256(f.read()).hexdigest()
    return _HASH[k]


def _deps(depfile):
    text = Path(depfile).read_text(errors='replace').replace('\\\n', ' ')
    paths = re.findall(r'(?:\\[ \t]|\S)+', text.partition(':')[2])
    return [re.sub(r'\\([ \t])', r'\1', path) for path in paths if path != '\\']


def _dir():
    global _DIR
    if _DIR is None:
        _DIR = tempfile.mkdtemp(prefix='cc-cache-')
        atexit.register(shutil.rmtree, _DIR, True)
    return _DIR


def compile_obj(base, src, cwd=None, env=None, timeout=None):
    """base = 编译参数（含编译器，不含 -c / -o / 源文件）；返回 (目标文件, CompletedProcess)。命中时 CompletedProcess 带首次编译的输出。"""
    key = (tuple(base), str(Path(cwd or '.', src).resolve()), str(cwd), tuple(sorted(env.items())) if env else None)
    for ent in _CACHE.get(key, ()):
        if all(_digest(d) == h for d, h in ent['deps']):
            STATS['hit'] += 1
            return ent['obj'], subprocess.CompletedProcess(base, 0, ent['out'], ent['err'])
    STATS['miss'] += 1
    obj = os.path.join(_dir(), f'{sum(len(v) for v in _CACHE.values()):05d}-{Path(src).stem}.o')
    r = subprocess.run(list(base) + ['-MD', '-MF', obj[:-2] + '.d', '-c', str(src), '-o', obj],
                       capture_output=True, text=True, cwd=cwd, env=env, timeout=timeout)
    if r.returncode == 0:
        deps = [str(Path(cwd or '.', d).resolve()) for d in _deps(obj[:-2] + '.d')]
        if deps:
            _CACHE.setdefault(key, []).append({'deps': [(d, _digest(d)) for d in deps], 'obj': obj, 'out': r.stdout, 'err': r.stderr})
    return obj, r


def _split(cmd):
    """「编译 + 链接」命令 → (源文件下标表, 编译参数)；不是这种命令回 None"""
    if any(a in ('-c', '-E', '-S', '-fsyntax-only', '-M', '-MM', '-shared') for a in cmd[1:]):
        return None
    srcs, base, i, has_out = [], [cmd[0]], 1, False
    while i < len(cmd):
        a = cmd[i]
        if a == '-o':
            has_out = True; i += 2; continue
        if a in ('-L', '-framework'):
            i += 2; continue
        if a in VALUE_FLAGS:
            base += [a, cmd[i + 1]]; i += 2; continue
        if not a.startswith('-') and a.endswith(SOURCE_SUFFIXES):
            srcs.append(i)
        elif not (a.startswith(('-l', '-L', '-Wl,')) or a in ('-rdynamic', '-static')):
            base.append(a)
        i += 1
    return (srcs, base) if srcs and has_out else None


def run(cmd, *, check=False, capture_output=False, text=None, timeout=None, cwd=None, env=None, **kw):
    """subprocess.run 的替身，专管「源文件 → 可执行文件」的 cc 命令；其他命令与 S2A_CC_CACHE_OFF=1 原样转交"""
    cmd = [str(a) for a in cmd]
    sp = None if os.environ.get('S2A_CC_CACHE_OFF') == '1' else _split(cmd)
    if sp is None:
        return subprocess.run(cmd, check=check, capture_output=capture_output, text=text, timeout=timeout, cwd=cwd, env=env, **kw)
    srcs, base = sp
    link, outs, errs = list(cmd), [], []
    for i in srcs:
        obj, r = compile_obj(base, cmd[i], cwd=cwd, env=env, timeout=timeout)
        outs.append(r.stdout); errs.append(r.stderr)
        if r.returncode:
            o, e = ''.join(outs), ''.join(errs)
            if not capture_output:
                sys.stdout.write(o); sys.stderr.write(e)
            if check: raise subprocess.CalledProcessError(r.returncode, cmd, o, e)
            return subprocess.CompletedProcess(cmd, r.returncode, o if text else o.encode(), e if text else e.encode())
        link[i] = obj
    r = subprocess.run(link, capture_output=True, text=True, timeout=timeout, cwd=cwd, env=env)
    o, e = ''.join(outs) + r.stdout, ''.join(errs) + r.stderr
    if not capture_output:
        sys.stdout.write(o); sys.stderr.write(e)
    if check and r.returncode:
        raise subprocess.CalledProcessError(r.returncode, cmd, o, e)
    return subprocess.CompletedProcess(cmd, r.returncode, o if text else o.encode(), e if text else e.encode())
