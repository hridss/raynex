#!/usr/bin/env python3
"""出包时收随包首局预热种子（pack/targets/android/package.py warm_seed）单测：python3 android/tests/pack_warm_seed_test.py

Mac 一键出包与 Windows 编排都只经 package.py 出安卓资源包，种子在这里现收（不再是刷新阶段）。期望全由测试自己算：
  ① 有来源（S2A_VK_WARM_SOURCES）：资源包多出 shaders/direct/warm-vk/seed/{programs-v6.bin, pipes-v2-352.bin}，程序清单与来源逐字节相同；
     index.tsv 追加这两行（路径 / 字节数 / 手算 sha256），整份按路径排序；manifest.json 与 game-build-artifact.json 的 indexSha256 = 手算 index 的 sha256
  ② 默认来源：没给 S2A_VK_WARM_SOURCES 时读 <S2A_RUN_ROOT>/raynex/vk_warm/<程序号>/（程序号取产物根 unpack.tsv 的 title_id）
  ③ 没有来源：index.tsv 逐字节不变、没有 warm-vk 目录
  ④ 资源包里已有旧的 warm-vk 行 / 文件（例如旧产物根带进来的）：先清掉，只剩这次收的
  ⑤ 工具出错（vk_warm_seed.py 不在）：打一行【黄】、返回 0、index 不变、没有 warm-vk 目录（种子是锦上添花，不挡出包）
"""
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
import vk_warm_seed_test as vt   # noqa: E402  同格式的手写清单

TID = '0100ABCD00000000'
RUNNER = r'''
import importlib.util, sys
sys.path.insert(0, sys.argv[1])
spec = importlib.util.spec_from_file_location('android_package', sys.argv[2])
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
from pathlib import Path
print('RET', m.warm_seed(Path(sys.argv[3]), Path(sys.argv[4]), Path(sys.argv[5])))
'''


def sha(b): return hashlib.sha256(b).hexdigest()


class WarmSeed(unittest.TestCase):
    def setUp(self):
        self.t = tempfile.mkdtemp(prefix='pack warm seed ')
        self.root = os.path.join(self.t, 'root'); os.makedirs(self.root)
        with open(os.path.join(self.root, 'unpack.tsv'), 'w') as f: f.write(f'title_id\t{TID.lower()}\n')
        self.pack = os.path.join(self.t, 'pack'); os.makedirs(os.path.join(self.pack, 'ctl'))
        nacp = b'N' * 7
        with open(os.path.join(self.pack, 'ctl/control.nacp'), 'wb') as f: f.write(nacp)
        self.index = f'ctl/control.nacp\t7\t{sha(nacp)}\n'
        self.write_index(self.index)
        self.prog, _ = vt.prog_file([1, 2])
        self.pipe = vt.pipe_file([1, 2, 9])
        self.src = os.path.join(self.t, 'src')
        vt.put(self.src, 'programs-v6.bin', self.prog); vt.put(self.src, 'pipes-v2-352.bin', self.pipe)

    def tearDown(self): shutil.rmtree(self.t, ignore_errors=True)

    def write_index(self, text):
        with open(os.path.join(self.pack, 'index.tsv'), 'w', encoding='utf-8') as f: f.write(text)
        with open(os.path.join(self.pack, 'game-build-artifact.json'), 'w') as f: json.dump({'id': 'x'}, f)

    def run_seed(self, env, tool=None):
        e = {k: v for k, v in os.environ.items() if k not in ('S2A_VK_WARM_SOURCES', 'S2A_RUN_ROOT')}
        e.update(env)
        r = subprocess.run([sys.executable, '-c', RUNNER, REPO, os.path.join(REPO, 'pack/targets/android/package.py'), self.pack, self.root,
                            tool or os.path.join(REPO, 'android/tools')], env=e, capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr)
        return r.stdout

    def read_index(self):
        with open(os.path.join(self.pack, 'index.tsv'), encoding='utf-8') as f: return f.read()

    def expect_seeded(self, out):
        seed = os.path.join(self.pack, 'shaders/direct/warm-vk/seed')
        self.assertEqual(vt.read(os.path.join(seed, 'programs-v6.bin')), self.prog)
        pipe = vt.read(os.path.join(seed, 'pipes-v2-352.bin'))
        self.assertEqual(pipe, vt.pipe_file([1, 2]))   # P9 的程序不在程序清单里：滤掉
        rows = sorted([('ctl/control.nacp', '7', sha(b'N' * 7)),
                       ('shaders/direct/warm-vk/seed/pipes-v2-352.bin', str(len(pipe)), sha(pipe)),
                       ('shaders/direct/warm-vk/seed/programs-v6.bin', str(len(self.prog)), sha(self.prog))])
        want = ''.join('\t'.join(r) + '\n' for r in rows)
        self.assertEqual(self.read_index(), want)
        with open(os.path.join(self.pack, 'manifest.json')) as f: mf = json.load(f)
        with open(os.path.join(self.pack, 'game-build-artifact.json')) as f: art = json.load(f)
        self.assertEqual(mf['index_sha256'], sha(want.encode()))
        self.assertEqual(art['package']['indexSha256'], sha(want.encode()))
        self.assertEqual(art['package']['files'], 3)
        self.assertIn('RET 2', out)
        self.assertIn('程序 2 条、管线 2 条', out)

    def test_1_sources_env(self):
        self.expect_seeded(self.run_seed({'S2A_VK_WARM_SOURCES': self.src}))

    def test_2_default_run_root(self):
        run = os.path.join(self.t, 'run')
        shutil.copytree(self.src, os.path.join(run, 'raynex', 'vk_warm', TID))
        self.expect_seeded(self.run_seed({'S2A_RUN_ROOT': run}))

    def test_3_no_source(self):
        out = self.run_seed({'S2A_RUN_ROOT': os.path.join(self.t, 'empty-run')})
        self.assertEqual(self.read_index(), self.index)
        self.assertFalse(os.path.exists(os.path.join(self.pack, 'shaders')))
        self.assertIn('RET 0', out)
        self.assertIn('空', out)

    def test_4_stale_rows_replaced(self):
        old = os.path.join(self.pack, 'shaders/direct/warm-vk/seed/programs-v1-old.bin'); os.makedirs(os.path.dirname(old))
        with open(old, 'wb') as f: f.write(b'old')
        self.write_index(self.index + f'shaders/direct/warm-vk/seed/programs-v1-old.bin\t3\t{sha(b"old")}\n')
        self.expect_seeded(self.run_seed({'S2A_VK_WARM_SOURCES': self.src}))
        self.assertFalse(os.path.exists(old))

    def test_5_tool_error_is_yellow(self):
        out = self.run_seed({'S2A_VK_WARM_SOURCES': self.src}, tool=os.path.join(self.t, 'no-tools'))
        self.assertIn('【黄】安卓首局预热种子这次没收', out)
        self.assertIn('RET 0', out)
        self.assertEqual(self.read_index(), self.index)
        self.assertFalse(os.path.exists(os.path.join(self.pack, 'shaders/direct/warm-vk')))


if __name__ == '__main__':
    unittest.main(verbosity=2)
