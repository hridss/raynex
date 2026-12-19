# SPDX-License-Identifier: Apache-2.0
"""Linux 主机分支：文件系统不拦、XDG 私有目录。期望按规则手写，不依赖真机格式。"""
import os
import sys
import unittest
import unittest.mock as um
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import layout
import libloc


class LinuxFilesystem(unittest.TestCase):
    def test_never_blocks_an_unknown_linux_filesystem(self):
        # 读不到 / 认不出不是物理上做不下去；ext4 / btrfs / xfs 等都能放游戏库。
        for fmt in ("ext4", "btrfs", "xfs", "f2fs", "zfs", "", "msdos", "vfat"):
            self.assertTrue(libloc.format_ok(fmt, system="Linux"), fmt)

    def test_mac_still_blocks_fat32(self):
        self.assertFalse(libloc.format_ok("msdos", system="Darwin"))
        self.assertTrue(libloc.format_ok("exfat", system="Darwin"))

    def test_warns_about_extra_space_only_without_reflink(self):
        # btrfs / xfs 常见 reflink，其余 Linux 格式照用、只提示多占。
        self.assertEqual(libloc.slack_reason("ext4", 0, system="Linux"), "format")
        self.assertEqual(libloc.slack_reason("vfat", 0, system="Linux"), "format")
        self.assertIsNone(libloc.slack_reason("btrfs", 0, system="Linux"))
        self.assertIsNone(libloc.slack_reason("xfs", 0, system="Linux"))
        self.assertIsNone(libloc.slack_reason("", 0, system="Linux"))


class LinuxPrivateDir(unittest.TestCase):
    def test_uses_xdg_data_home(self):
        with um.patch.object(sys, "platform", "linux"), um.patch.dict(os.environ, {"XDG_DATA_HOME": "/x/data"}, clear=False):
            self.assertEqual(layout.standard_private(), Path("/x/data/Raynex"))

    def test_falls_back_to_local_share(self):
        environment = {k: v for k, v in os.environ.items() if k != "XDG_DATA_HOME"}
        with um.patch.object(sys, "platform", "linux"), um.patch.dict(os.environ, environment, clear=True):
            self.assertEqual(layout.standard_private(), Path.home() / ".local" / "share" / "Raynex")


if __name__ == "__main__":
    unittest.main()