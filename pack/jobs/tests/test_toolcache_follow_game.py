"""#2660：出包的中间文件（工具缓存 tool-cache：编库中间件、这款的直连 / 追加内容缓存、前台临时活、程序缓存）跟这款游戏所在的存放位置走。
判据：默认位置在一块盘（模拟系统盘）、游戏在另一个库（模拟大盘）时，出包作业起步后默认位置下不多出任何东西，中间文件全在游戏那个库下；
#2660 之前放在这款文件夹第一层 / 默认位置工具缓存里的直连缓存挪过来照用（不重编）。期望值只按口径写，不调被测实现算"""
import os
from pathlib import Path
import unittest

from jobcase import JobCase

import layout
import library
import programs
from core import Context, atomic

A = "0100AAAA00000000"


def tree(root):
    return {p.relative_to(root) for p in Path(root).rglob("*")} if Path(root).exists() else set()


class ToolCacheFollowsGame(JobCase):
    def setUp(self):
        super().setUp()
        atomic(self.c.library / "catalog.json", dict(schema=1, games=[dict(id=A, name="Alpha")]))
        self.disk = (self.root / "大盘" / "Raynex").resolve()
        self.gdir = layout.game_dir(self.c, A, location=self.disk)

    def job(self, **extra):
        return Context(dict(self.request, taskId=f"t{self.sequence}", operation="build", **extra))

    def test_game_in_other_library_writes_nothing_under_default(self):
        before = tree(self.c.library)
        c = self.job(gameId=A)
        want = self.disk / "tool-cache"
        self.assertEqual(c.work_root, want)
        env = c.env()
        self.assertEqual(Path(env["S2A_DIRECT_CACHE"]), want / "run" / "raynex" / "cache" / "direct" / A)
        self.assertEqual(Path(env["S2A_AOC_CACHE"]), want / "run" / "raynex" / "cache" / "aoc")
        for k in ("S2A_CS_CACHE", "GAL_AIR_CACHE", "GAL_PSO_CACHE", "S2A_SHCOLLECT"):
            self.assertTrue(Path(env[k]).is_relative_to(want), k)
        self.assertTrue(library.scratch_root(c, A).is_relative_to(want))
        self.assertEqual(programs.cache(c, A), want / "cache" / "programs" / A)
        self.assertTrue(all(p.is_relative_to(want) for p in library.shared_compiler_caches(c, A)))
        self.assertEqual(tree(self.c.library) - before, set(), "默认位置下多出了东西")

    def test_game_in_default_library_and_no_game_stay_on_default(self):
        default = Path(self.c.library).resolve() / "tool-cache"
        self.assertEqual(self.job().work_root, default)
        atomic(self.c.library / "catalog.json", dict(schema=1, games=[dict(id=A, name="Alpha"), dict(id="0100BBBB00000000", name="Beta")]))
        layout.game_dir(self.c, "0100BBBB00000000")
        self.assertEqual(self.job(gameId="0100BBBB00000000").work_root, default)

    def test_legacy_caches_adopted_not_rebuilt(self):
        legacy = self.gdir / "direct-cache" / "store"
        legacy.mkdir(parents=True); (legacy / "entry").write_bytes(b"x" * 16)
        aoc = self.gdir / "aoc-cache" / f"t{A.lower()}-k1"
        aoc.mkdir(parents=True); (aoc / "f").write_text("dlc")
        self.job(gameId=A).env()
        new = self.disk / "tool-cache" / "run" / "raynex" / "cache"
        self.assertEqual((new / "direct" / A / "store" / "entry").read_bytes(), b"x" * 16)
        self.assertEqual((new / "aoc" / f"t{A.lower()}-k1" / "f").read_text(), "dlc")
        self.assertFalse((self.gdir / "direct-cache").exists())
        self.assertFalse((self.gdir / "aoc-cache").exists())

    def test_legacy_direct_in_default_tool_cache_adopted(self):
        old = Path(self.c.library).resolve() / "tool-cache" / "run" / "raynex" / "cache" / "direct" / A / "store"
        old.mkdir(parents=True); (old / "entry").write_text("kept")
        self.job(gameId=A).env()
        self.assertEqual((self.disk / "tool-cache" / "run" / "raynex" / "cache" / "direct" / A / "store" / "entry").read_text(), "kept")
        self.assertFalse(old.exists())


if __name__ == "__main__":
    unittest.main()
