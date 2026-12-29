"""S1 联机存档隔离：分代副本 / 清单原子提交 / CURRENT 切换 / 损坏恢复 / 空间不足 / 路径与符号链接拒绝。"""
import sys
import tempfile
import unittest
import shutil
import os
from pathlib import Path

JOBS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(JOBS))
import coop_save as cs  # noqa: E402

USER = "0123456789abcdef0123456789abcdef"
PID = "01007EF00011E000"


class CoopSaveTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="s2a coop save ")
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name).resolve()
        self.src = self.root / "SaveData"
        (self.src / "0").mkdir(parents=True)
        (self.src / "option.sav").write_bytes(b"option-1")
        (self.src / "0" / "game_data.sav").write_bytes(b"save-1")

    def world(self, wid="world-a", mode="guest"):
        return cs.world_path(self.root, USER, PID, mode, wid)

    def test_world_path_namespace_and_validation(self):
        w = cs.world_path(self.root, "user1", PID, "guest", "w1")
        self.assertEqual(w, self.root / "coop" / "user1" / PID.lower() / "guest" / "w1")
        with self.assertRaises(cs.CoopSaveError):
            cs.world_path(self.root, USER, PID, "guest", "123456/../../x")
        with self.assertRaises(cs.CoopSaveError):
            cs.world_path(self.root, USER, PID, "guest", "room code")
        with self.assertRaises(cs.CoopSaveError):
            cs.world_path(self.root, USER, PID, "other", "w1")
        with self.assertRaises(cs.CoopSaveError):
            cs.world_path(self.root, "../u", PID, "guest", "w1")
        with self.assertRaises(cs.CoopSaveError):
            cs.world_path(self.root, USER, "beef", "guest", "w1")

    def test_generation_commit_and_current(self):
        w = self.world()
        self.assertIsNone(cs.current(w))
        g1 = cs.create_generation(w, self.src)
        self.assertIsNone(cs.current(w))   # 只复制完、没切 CURRENT 不算当前代
        cs.commit(w, g1.name)
        self.assertEqual(cs.current(w), g1)
        info = cs.inspect(w)
        self.assertEqual(info["current"], g1.name)
        self.assertEqual(info["recoverable"], [g1.name])
        # 新一代不改旧代，切 CURRENT 后旧代仍保留
        (self.src / "0" / "game_data.sav").write_bytes(b"save-2")
        g2 = cs.create_generation(w, self.src)
        self.assertEqual(cs.current(w), g1)
        cs.commit(w, g2.name)
        self.assertEqual(cs.current(w), g2)
        self.assertEqual(sorted(cs.inspect(w)["recoverable"]), sorted([g1.name, g2.name]))
        ov = (cs.open_generation(w, g2.name)["exchange"] / "0" / "game_data.sav").read_bytes()
        self.assertEqual(ov, b"save-2")
        self.assertEqual((g1 / "exchange" / "0" / "game_data.sav").read_bytes(), b"save-1")

    def test_incomplete_or_corrupt_generation_not_current(self):
        w = self.world()
        g1 = cs.create_generation(w, self.src)
        cs.commit(w, g1.name)
        # 模拟未提交的临时副本（崩溃在改名之前）
        tmp = w / "generations" / ".tmp-gen-crashed"
        tmp.mkdir(parents=True)
        (tmp / "runtime").mkdir()
        (tmp / "runtime" / "x").write_bytes(b"partial")
        info = cs.inspect(w)
        self.assertIn("gen-crashed", info["incomplete"])
        self.assertEqual(cs.current(w), g1)
        with self.assertRaises(cs.CoopSaveError):
            cs.commit(w, "gen-crashed")
        # 清单被改坏 / 内容被改坏 → 不算可恢复代，CURRENT 指向它时 current() 返回 None（不回退单机档）
        g2 = cs.create_generation(w, self.src)
        original = (g2 / "exchange" / "option.sav").read_bytes()
        (g2 / "exchange" / "option.sav").write_bytes(b"tampered")
        self.assertFalse(cs.generation_valid(g2))
        with self.assertRaises(cs.CoopSaveError):
            cs.commit(w, g2.name)
        (g2 / "exchange" / "option.sav").write_bytes(original)
        cs.commit(w, g2.name)
        (w / "CURRENT").write_text("gen-missing\n")
        self.assertIsNone(cs.current(w))
        info = cs.inspect(w)
        self.assertEqual(info["current"], None)
        self.assertEqual(sorted(info["recoverable"]), sorted([g1.name, g2.name]))

    def test_source_symlink_aliases_and_space(self):
        w = self.world()
        link = self.root / "link"
        link.symlink_to(self.src, target_is_directory=True)
        with self.assertRaises(cs.CoopSaveError):
            cs.create_generation(w, link)
        with self.assertRaises(cs.CoopSaveError):
            cs.create_generation(w.parent, w)   # 源和目标是同一棵
        # 符号链接的存档树被拒
        bad = self.root / "bad"
        bad.mkdir()
        (bad / "a").write_bytes(b"x")
        (bad / "l").symlink_to(bad / "a")
        with self.assertRaises(cs.CoopSaveError):
            cs.create_generation(w, bad)
        # 空间不足：模拟剩余 0
        orig = shutil.disk_usage
        try:
            shutil.disk_usage = lambda p: shutil._ntuple_diskusage(100, 100, 0)
            with self.assertRaises(cs.CoopSaveError):
                cs.create_generation(w, self.src)
        finally:
            shutil.disk_usage = orig

    def test_prepare_session_copy_commit_crash_safe(self):
        info = cs.inspect(self.world("w-prep", "guest"))
        self.assertIsNone(info["current"])
        s1 = cs.prepare_session(self.root, USER, PID, "guest", "w-prep", self.src)
        self.assertEqual((s1["exchange"] / "option.sav").read_bytes(), b"option-1")
        self.assertIsNone(cs.current(cs.world_path(self.root, USER, PID, "guest", "w-prep")))
        cs.commit(s1["world"], s1["generation"])
        # 第二次启动：从当前代 runtime 复制出新代；本轮写进度；崩溃未提交前 CURRENT 仍是上一代
        s2 = cs.prepare_session(self.root, USER, PID, "guest", "w-prep")
        self.assertEqual(s2["parent"], s1["generation"])
        (s2["exchange"] / "option.sav").write_bytes(b"coop-progress")
        self.assertEqual(cs.current(s2["world"]).name, s1["generation"])
        cs.commit(s2["world"], s2["generation"], reseal=True)
        # 正常退出后再启动，拿到的是新代的进度，不是单机档
        s3 = cs.prepare_session(self.root, USER, PID, "guest", "w-prep", self.src)
        self.assertEqual((s3["exchange"] / "option.sav").read_bytes(), b"coop-progress")
        # 不同模式 / 世界互为命名空间
        other = cs.prepare_session(self.root, USER, PID, "host", "w-prep")
        self.assertNotEqual(other["exchange"], s1["exchange"])
        self.assertIsNone(other["parent"])

    def test_read_coop_ini(self):
        ini = self.root / "coop.ini"
        ini.write_text("enabled=1\npeer=192.168.1.20:47000\ncode= 123456 \nname=Ray\n", encoding="utf-8")
        cfg = cs.read_coop_ini(ini)
        self.assertEqual((cfg["enabled"], cfg["peer"], cfg["code"], cfg["name"]),
                         (True, "192.168.1.20:47000", "123456", "Ray"))
        ini.write_text("enabled=0\npeer=x\n", encoding="utf-8")
        self.assertFalse(cs.read_coop_ini(ini)["enabled"])
        self.assertFalse(cs.read_coop_ini(self.root / "missing.ini")["enabled"])

    def test_empty_new_world_and_layout(self):
        w = self.world("fresh", "duel")
        g = cs.create_generation(w, None)
        cs.commit(w, g.name)
        paths = cs.open_generation(w, g.name)
        self.assertTrue(paths["runtime"].is_dir() and paths["exchange"].is_dir() and paths["snapshot"].is_dir())
        self.assertEqual(cs.tree_digest(paths["exchange"])[0], 0) and cs.tree_digest(paths["runtime"])[0] == 0
        self.assertEqual(cs.inspect(w)["current"], g.name)


    def test_write_session_config(self):
        cfg = {"enabled": True, "peer": "192.168.1.9:47000", "code": "abc123", "name": "Raynex"}
        world = self.root / "coop" / "user1" / PID.lower() / "guest" / "w1"
        world.mkdir(parents=True, exist_ok=True)
        path = cs.write_session_config(world, cfg)
        self.assertEqual(path, world / cs.SESSION_CONFIG)
        self.assertEqual(oct(path.stat().st_mode & 0o777), "0o600")
        back = cs.read_coop_ini(path)
        self.assertTrue(back["enabled"])
        self.assertEqual(back["peer"], "192.168.1.9:47000")
        self.assertEqual(back["code"], "abc123")
        self.assertEqual(back["name"], "Raynex")
        self.assertFalse((world / "generations").exists())
        with self.assertRaises(cs.CoopSaveError):
            cs.write_session_config(world, {"peer": "a\nb", "code": "c", "name": ""})
        self.assertTrue(cs.clear_session_config(path))
        self.assertFalse(path.exists())
        self.assertTrue(cs.clear_session_config(path))   # 已删再删不报错

    def test_flat_room_rules_and_invalid_values(self):
        cfg = dict(enabled=True, duel=True, peer="127.0.0.1", code="synthetic", name="test", pvp=0, story=0,
                   world=1, inv=1, liveworld=1, lwhits=0, revive=2, enemy_hp=2, rupees=1, hostsave=1, prog=1)
        path = cs.write_session_config(self.root, cfg)
        before = path.read_text()
        self.assertEqual(dict(line.split("=", 1) for line in before.splitlines()),
                         {k: "1" if v is True else str(v) for k, v in cfg.items()})
        for bad in ({"rules": {"world": "1\npvp=1"}}, {"rules": {"extra": 1}}, {"revive": 4}):
            with self.subTest(cfg=bad), self.assertRaises(cs.CoopSaveError):
                cs.write_session_config(self.root, bad)
        self.assertEqual(path.read_text(), before)

    def test_no_rules_keeps_ini_unchanged(self):
        """没传房规的旧调用：本局配置只写老字段，不替玩家补 pvp/world 等任何规则。"""
        path = cs.write_session_config(self.root, {"peer": "1.2.3.4:47000", "code": "abc", "name": "N"})
        self.assertEqual(path.read_text(), "enabled=1\npeer=1.2.3.4:47000\ncode=abc\nname=N\n")

if __name__ == "__main__":
    unittest.main()
