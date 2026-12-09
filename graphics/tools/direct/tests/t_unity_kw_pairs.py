#!/usr/bin/env python3
# Unity 着色器按 Pass + 关键字配对（translator/shader_split.py unity_kw_pairs / unity_pass_index / var_pairs）。Unity 2019.3 之前（Ori and the Will of the Wisps，2018.4）
#   每个子程序只存一个阶段，同一 Pass 的顶点 / 片元子程序分开编号，原先只配同条目 vs + ps → 0 对（该款配对表 34 对，序章用到的 51 对一对不在）。期望按规则手写，不跑被测实现推：
#   ① 同一（平台, SubShader, Pass, 档位）内关键字集合相等的顶点 / 片元成对：{A}↔{A}、{A,B}↔{A,B}，不交叉配 {A}↔{A,B}
#   ② 顶点 {A,C} 没有相等的片元：取差最少的 {A}（差 1），不取 {A,B}（差 2）；差一样多的全取
#   ③ 不同 Pass / 不同档位 / 不同平台不交叉；只有顶点没有片元的组不配
#   ④ unity_pass_index：m_ParsedForm 的 SubShader / Pass / 阶段 / 档位按条目号登记
#   ⑤ var_pairs：同条目 vs + ps 照旧成对，并入 UNITY_PAIRS 后清空（下一个文件不带上一个文件的对）
#   反证：去掉 unity_shaders 里 UNITY_PAIRS.update 那行 → Ori 2 抽取配对表回到 34 对（11-19 实测：改后 26418 对、序章 51/51、众包种子 2155 对里覆盖 2152，改前 0）
import collections, os, random, sys, tempfile, unittest
from pathlib import Path
TOOLS = Path(__file__).resolve().parents[4] / 'translator'
SS = None
A, B, C = 'A', 'B', 'C'

def _ref_unity_kw_pairs(progs):
    """规格参考实现（按组 O(V*P) 扫描），用于随机等价回归核对。"""
    by = collections.defaultdict(lambda: ([], []))
    for g, st, kw, key in progs:
        by[g][0 if st == 'vs' else 1].append((kw, key))
    pairs = set()
    for vss, pss in by.values():
        if not pss:
            continue
        for kw, vk in vss:
            same = [pk for pkw, pk in pss if pkw == kw]
            if not same:
                d = min(len(kw ^ pkw) for pkw, _ in pss)
                same = [pk for pkw, pk in pss if len(kw ^ pkw) == d]
            pairs.update((vk, pk) for pk in same)
    return pairs

class _CountingKw(frozenset):
    eq_calls = 0
    xor_calls = 0
    __hash__ = frozenset.__hash__
    def __eq__(self, other):
        _CountingKw.eq_calls += 1
        return frozenset.__eq__(self, other)
    def __xor__(self, other):
        _CountingKw.xor_calls += 1
        return frozenset.__xor__(self, other)

class UnityKwPairs(unittest.TestCase):
    def test_equal(self):
        g = ('19', 0, 0, 0)
        got = SS.unity_kw_pairs([(g, 'vs', frozenset({A}), 'v1'), (g, 'vs', frozenset({A, B}), 'v2'), (g, 'ps', frozenset({A}), 'p1'), (g, 'ps', frozenset({A, B}), 'p2')])
        self.assertEqual(got, {('v1', 'p1'), ('v2', 'p2')})
    def test_nearest(self):
        g = ('19', 0, 0, 0)
        got = SS.unity_kw_pairs([(g, 'vs', frozenset({A, C}), 'v'), (g, 'ps', frozenset({A}), 'p1'), (g, 'ps', frozenset({A, B}), 'p2')])
        self.assertEqual(got, {('v', 'p1')})
        got = SS.unity_kw_pairs([(g, 'vs', frozenset({C}), 'v'), (g, 'ps', frozenset({A}), 'p1'), (g, 'ps', frozenset({B}), 'p2')])
        self.assertEqual(got, {('v', 'p1'), ('v', 'p2')})
    def test_no_cross(self):
        got = SS.unity_kw_pairs([(('19', 0, 0, 0), 'vs', frozenset(), 'v0'), (('19', 0, 1, 0), 'ps', frozenset(), 'p1'), (('19', 0, 0, 1), 'ps', frozenset(), 'pt'),
                                 (('20', 0, 0, 0), 'ps', frozenset(), 'pp'), (('19', 1, 0, 0), 'vs', frozenset(), 'lonely')])
        self.assertEqual(got, set())
    def test_pass_index(self):
        o = {'m_ParsedForm': {'m_SubShaders': [{'m_Passes': [{'progVertex': {'m_SubPrograms': [{'m_BlobIndex': 3, 'm_ShaderHardwareTier': 1}]}, 'progFragment': {'m_SubPrograms': [{'m_BlobIndex': 7}]}}]},
                                                {'m_Passes': [{}, {'progVertex': {'m_SubPrograms': [{'m_BlobIndex': 3}]}}]}]}}
        m = SS.unity_pass_index(o)
        self.assertEqual(sorted(m[3]), [(0, 0, 'vs', 1), (1, 1, 'vs', 0)]); self.assertEqual(m[7], [(0, 0, 'ps', 0)])
    def test_var_pairs_merge(self):
        SS.UNITY_PAIRS.clear(); SS.UNITY_PAIRS.add(('uv', 'up'))
        c1, c2 = bytes(0x880), bytes([1]) * 0x880   # Switch 1 控制段长度（+0x20 为 0：取 0x880）
        found = [('x#var19.1', 'vs', c1, b'd1'), ('x#var19.1', 'ps', c2, b'd2')]
        got = SS.var_pairs(found)
        self.assertEqual(got, {(SS.skey(c1, b'd1'), SS.skey(c2, b'd2')), ('uv', 'up')})
        self.assertEqual(SS.var_pairs([]), set())   # 用完清空
    def test_parity_randomized(self):
        rng = random.Random(20261208)
        kw_pool = [f'K{i}' for i in range(8)]
        self.assertEqual(SS.unity_kw_pairs([]), set())
        for case in range(48):
            ng = rng.randint(1, 4)
            groups = [('19', rng.randint(0, 1), rng.randint(0, 2), rng.randint(0, 1)) for _ in range(ng)]
            progs = []
            for g in groups:
                mode = rng.choice(('normal', 'normal', 'normal', 'vs_only', 'ps_only'))
                n_vs = 0 if mode == 'ps_only' else rng.randint(0, 12)
                n_ps = 0 if mode == 'vs_only' else rng.randint(0, 12)
                distinct_kws = [frozenset(rng.sample(kw_pool, rng.randint(0, 4))) for _ in range(rng.randint(1, 6))]
                vs_keys = [f'v{case}_{i}' for i in range(rng.randint(1, max(1, n_vs)))]
                ps_keys = [f'p{case}_{i}' for i in range(rng.randint(1, max(1, n_ps)))]
                for _ in range(n_vs):
                    progs.append((g, 'vs', rng.choice(distinct_kws), rng.choice(vs_keys)))
                for _ in range(n_ps):
                    progs.append((g, 'ps', rng.choice(distinct_kws), rng.choice(ps_keys)))
            rng.shuffle(progs)
            self.assertEqual(SS.unity_kw_pairs(progs), _ref_unity_kw_pairs(progs), f'case {case}')
    def test_indexed_exact_match_scaling(self):
        g = ('19', 0, 0, 0)
        n = 512
        progs_exact = []
        expected_exact = set()
        for i in range(n):
            raw = (f'K{i}', f'G{i & 15}')
            progs_exact.append((g, 'vs', _CountingKw(raw), f'v{i}'))
            progs_exact.append((g, 'ps', _CountingKw(raw), f'p{i}'))
            expected_exact.add((f'v{i}', f'p{i}'))
        _CountingKw.eq_calls = _CountingKw.xor_calls = 0
        got_exact = SS.unity_kw_pairs(progs_exact)
        self.assertEqual(got_exact, expected_exact)
        self.assertLessEqual(_CountingKw.eq_calls, 4 * n, f'exact match scanned quadratically: eq_calls={_CountingKw.eq_calls}')
        self.assertEqual(_CountingKw.xor_calls, 0)
    def test_deduped_nearest_fallback(self):
        # 未命中最近邻去重：4 种片元关键字集合 × 50 重复，4 种未命中顶点关键字集合 × 50 重复
        g = ('19', 0, 0, 0)
        ps_specs = [('P0',), ('P1',), ('P0', 'P2'), ('P1', 'P2')]
        vs_specs = [('P0', 'X'), ('P1', 'X'), ('P2',), ('Z',)]
        progs_miss = []
        for idx, spec in enumerate(ps_specs):
            for r in range(50):
                progs_miss.append((g, 'ps', _CountingKw(spec), f'p{idx}_{r}'))
        for idx, spec in enumerate(vs_specs):
            for r in range(50):
                progs_miss.append((g, 'vs', _CountingKw(spec), f'v{idx}_{r}'))
        expected_miss = _ref_unity_kw_pairs([(grp, st, frozenset(kw), key) for grp, st, kw, key in progs_miss])
        _CountingKw.eq_calls = _CountingKw.xor_calls = 0
        got_miss = SS.unity_kw_pairs(progs_miss)
        self.assertEqual(got_miss, expected_miss)
        self.assertLessEqual(_CountingKw.eq_calls, 4 * len(progs_miss), f'miss lookup scanned quadratically: eq_calls={_CountingKw.eq_calls}')
        self.assertLessEqual(_CountingKw.xor_calls, len(vs_specs) * len(ps_specs), f'nearest-neighbor fallback not deduplicated: xor_calls={_CountingKw.xor_calls}')

def main():
    global SS
    with tempfile.TemporaryDirectory(prefix='unity-kw-') as tmp:
        (Path(tmp) / 'game.tsv').write_text('shader_groups\tsynthetic=synthetic\nshader_note\tsynthetic\n')
        previous = os.environ.get('DM_GAME'); os.environ['DM_GAME'] = tmp
        try:
            sys.path.insert(0, str(TOOLS)); import shader_split
            SS = shader_split; SS.COMMON = {}
            result = unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromTestCase(UnityKwPairs))
        finally:
            if previous is None: os.environ.pop('DM_GAME', None)
            else: os.environ['DM_GAME'] = previous
    print(f'Unity 按 Pass + 关键字配对：{result.testsRun} 项，失败 {len(result.failures)}，错误 {len(result.errors)}')
    return 0 if result.wasSuccessful() else 1

if __name__ == '__main__':
    sys.exit(main())
