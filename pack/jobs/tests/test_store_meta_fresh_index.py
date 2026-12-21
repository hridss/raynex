"""后台商店元数据（library.store_meta）拿锁后以盘上的索引为准：作业开头读过一次索引（这款还没有文件夹），
联网取横图那十几秒里出包把这款建在了另一个存放位置——横图要写进那个文件夹，默认位置下不能多出一个只有横图的同名文件夹
（#2660 Windows 实证：导入后立刻出包到 D 盘，C 盘默认位置多出 games/<名>/banner.jpg + 只写了游戏号的 game.json，D 盘那份反而没横图）"""
import os
from pathlib import Path
from types import SimpleNamespace
import unittest
from unittest import mock

from jobcase import JobCase

import layout
import library
from core import Context, atomic

A = "0100AAAA00000000"


class StoreMetaFreshIndex(JobCase):
    def test_banner_goes_to_folder_created_meanwhile(self):
        atomic(self.c.library / "catalog.json", dict(schema=1, games=[dict(id=A, name="Alpha", englishName="Alpha")]))
        disk = (self.root / "大盘" / "Raynex").resolve()
        meta = Context(dict(self.request, taskId="store-meta", operation="storeMeta"))
        self.assertIsNone(layout.find_game(meta, A))   # 作业开头读进索引：这款还没有文件夹

        def fetch_banner(gid, dest):
            layout.game_dir(Context(dict(self.request, taskId="build", operation="build")), gid, location=disk)   # 联网期间出包把这款建在大盘
            Path(dest).write_bytes(b"jpg")
            return True, ""
        fetch = SimpleNamespace(fetch_banner=fetch_banner, store_name=lambda gid: "Alpha", settled=lambda gid: True)
        with mock.patch.object(library, "engine_tool", lambda c, name: fetch), mock.patch.dict(os.environ, {"S2A_BANNER_FETCH": "1"}):   # 测试环境缺省关联网抓图
            self.assertEqual(library.store_meta(meta, ids=[A]), 1)
        folders = list((disk / "games").iterdir())
        self.assertEqual(len(folders), 1)
        self.assertEqual((folders[0] / "banner.jpg").read_bytes(), b"jpg")
        self.assertFalse((Path(self.c.library) / "games").exists() and any((Path(self.c.library) / "games").iterdir()), "默认位置多出了游戏文件夹")


if __name__ == "__main__":
    unittest.main()
