"""#2660：游戏程序常驻 .programs/<号>/ 跟这款游戏所在的存放位置走（同工具缓存）。
判据：默认位置在一块盘（模拟系统盘）、游戏在另一个库（模拟大盘）时，常驻写在游戏那个库下、默认位置下不新增；
#2660 之前放在默认位置根的旧常驻，用到这款时搬过来（同卷改名；跨卷拷完逐文件核对再删旧的，核对不一致不搬、旧的原样在），
搬完只认新位置；搬游戏时常驻跟着走；删除游戏两处都删。期望值只按口径写，不调被测实现算"""
from pathlib import Path
import unittest
from unittest import mock

from jobcase import JobCase

import core
import layout
import library
import programs
from core import Context, Failure, atomic

A = "0100AAAA00000000"
FILES = {"exefs.tar.zst": b"exefs-bytes", "recipe.tar.zst": b"recipe-bytes", "ios.json": b"{}"}


def tree(root):
    return {p.relative_to(root) for p in Path(root).rglob("*")} if Path(root).exists() else set()


class ProgramsFollowGame(JobCase):
    def setUp(self):
        super().setUp()
        atomic(self.c.library / "catalog.json", dict(schema=1, games=[dict(id=A, name="Alpha")]))
        self.disk = (self.root / "大盘" / "Raynex").resolve()
        self.gdir = layout.game_dir(self.c, A, location=self.disk)
        self.default = Path(self.c.library)

    def job(self):
        return Context(dict(self.request, taskId=f"t{self.sequence}", operation="build", gameId=A))

    def legacy(self):
        d = self.default / ".programs" / A
        d.mkdir(parents=True)
        for k, v in FILES.items():
            (d / k).write_bytes(v)
        return d

    def assert_moved(self, legacy):
        new = self.disk / ".programs" / A
        self.assertEqual({k: (new / k).read_bytes() for k in FILES}, FILES)
        self.assertFalse(legacy.exists())
        self.assertFalse(legacy.parent.exists(), "旧位置留了空的 .programs")
        self.assertFalse((self.disk / ".programs" / (A + ".partial")).exists())

    def test_store_written_under_game_library_not_default(self):
        before = tree(self.default)
        c = self.job()
        self.assertEqual(layout.program_store(c, A, create=True), self.disk / ".programs" / A)
        self.assertEqual(tree(self.default) - before, set(), "默认位置下多出了东西")

    def test_game_in_default_library_keeps_default(self):
        atomic(self.c.library / "catalog.json", dict(schema=1, games=[dict(id=A, name="Alpha"), dict(id="0100BBBB00000000", name="Beta")]))
        layout.game_dir(self.c, "0100BBBB00000000")
        self.assertEqual(layout.program_store(self.job(), "0100BBBB00000000"), self.default.resolve() / ".programs" / "0100BBBB00000000")

    def test_legacy_store_moved_on_first_use_same_volume(self):
        legacy = self.legacy()
        programs.adopt(self.job(), A)
        self.assert_moved(legacy)

    def test_legacy_store_moved_across_volumes_after_verify(self):
        legacy = self.legacy()
        with mock.patch.object(layout, "_same_volume", lambda a, b: False):
            programs.adopt(self.job(), A)
        self.assert_moved(legacy)

    def test_verify_mismatch_keeps_legacy_and_reports(self):
        legacy = self.legacy()
        seen = iter(range(100))
        with mock.patch.object(layout, "_same_volume", lambda a, b: False), mock.patch.object(core, "digest", lambda p, progress=None: next(seen)):
            with self.assertRaises(Failure):
                layout.carry_programs(self.job(), A, self.default, self.disk)
        self.assertEqual({k: (legacy / k).read_bytes() for k in FILES}, FILES)
        self.assertFalse((self.disk / ".programs" / A).exists())
        self.assertFalse((self.disk / ".programs" / (A + ".partial")).exists())

    def test_move_game_carries_store(self):
        c = self.job()
        store = layout.program_store(c, A, create=True)
        (store / "exefs.tar.zst").write_bytes(b"x")
        third = (self.root / "第三块盘" / "Raynex").resolve()
        third.mkdir(parents=True)
        layout.move_game(c, A, third)
        self.assertEqual((third / ".programs" / A / "exefs.tar.zst").read_bytes(), b"x")
        self.assertFalse(store.exists())
        self.assertEqual(layout.program_store(c, A), third / ".programs" / A)

    def test_delete_removes_new_and_legacy_store(self):
        legacy = self.legacy()
        c = self.job()
        store = layout.program_store(c, A, create=True)
        (store / "exefs.tar.zst").write_bytes(b"x")
        library.delete(Context(dict(self.request, taskId="del", operation="deleteGame", gameId=A)))
        library.sweep_trash(c)
        self.assertFalse(store.exists())
        self.assertFalse(legacy.exists())


if __name__ == "__main__":
    unittest.main()
