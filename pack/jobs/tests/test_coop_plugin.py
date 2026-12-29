"""U 线：按款合作联机插件描述符 / 按用户偏好 / 一次性入房意图 / 旧配置迁移 / 起局消费。"""
import json
import os
import shutil
import stat
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

JOBS = Path(__file__).resolve().parents[1]
ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(JOBS))
import coop_plugin as cp  # noqa: E402
import coop_save  # noqa: E402
import layout  # noqa: E402
from core import Failure  # noqa: E402

GID = cp.PROGRAM_ID


class Ctx:
    def __init__(self, root):
        self.library = root / "lib"
        self.private = root / "priv"
        self.engine = root / "engine"
        self.logs = root / "logs"
        self.work_root = root / "work"
        self.r = {"gameId": GID}
        self.tool_root = lambda gid=None: self.work_root
        self.begin = lambda *a, **k: None

    def env(self):
        return dict(os.environ)


def game_doc(display="1.9.0", build="b1", gid=GID):
    return {"id": gid, "name": "Synthetic", "packages": [
        {"type": "base", "version": 0, "display": "1.0.0", "builds": {"main": "old"}},
        {"type": "update", "version": 1 << 16, "display": display, "builds": {"main": build}},
    ]}


def make_ctx(root, game=None):
    c = Ctx(root)
    (c.library).mkdir(parents=True)
    (c.private).mkdir(parents=True)
    (c.library / "catalog.json").write_text(json.dumps({"games": [game or game_doc()]}), encoding="utf-8")
    # 社区页面读取需要定义表（真表）
    table = c.engine / "launchers/shared/game_settings.v1.json"
    table.parent.mkdir(parents=True)
    (c.engine / "launchers/shared").mkdir(parents=True, exist_ok=True)
    shutil.copyfile(ROOT / "launchers/shared/game_settings.v1.json", table)
    return c


class CoopPluginTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="s2a coop plugin ")
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.game = game_doc()
        self.c = make_ctx(self.root, self.game)

    def test_descriptor_capability_and_build_match(self):
        d = cp.describe(self.c, self.game)
        self.assertEqual(d["pluginID"], cp.PLUGIN_ID)
        self.assertEqual(d["programId"], GID)
        self.assertEqual(d["nameKey"], "settings.coop")
        self.assertTrue(d["available"])
        self.assertEqual(d["actions"], ["join", "host"])
        self.assertEqual(d["configVersion"], cp.CONFIG_VERSION)
        self.assertEqual(d["apply"], "restart")
        self.assertEqual(d["build"], {"required": "1.9.0", "actual": "1.9.0", "match": True})
        old = cp.describe(self.c, game_doc(display="1.8.0"))
        self.assertFalse(old["available"])
        self.assertEqual(old["reason"], "build_mismatch")
        self.assertEqual(old["actions"], [])
        self.assertFalse(old["build"]["match"])
        other = game_doc(gid="0100C2500FC20000")
        self.assertIsNone(cp.describe(self.c, other))
        self.assertEqual(cp.plugins_for(self.c, other), [])
        self.assertEqual(len(cp.plugins_for(self.c, self.game)), 1)

    def test_platform_ohos_and_other(self):
        # D2 鸿蒙按款设置：同一份描述符在 ohos 上也给配置与动作，远程互通标记为真
        d = cp.describe(self.c, self.game, platform="ohos")
        self.assertTrue(d["available"])
        self.assertEqual(d["reason"], "")
        self.assertEqual(d["actions"], ["join", "host"])
        self.assertEqual(d["platform"], "ohos")
        self.assertTrue(d["remote"])
        ok, reason = cp.availability(self.game, platform="ohos")
        self.assertEqual((ok, reason), (True, ""))
        self.assertEqual(len(cp.plugins_for(self.c, self.game, platform="ohos")), 1)
        # 版本不符时照样按 build_mismatch 报，而不是退回「平台不支持」
        old = cp.describe(self.c, game_doc(display="1.8.0"), platform="ohos")
        self.assertFalse(old["available"])
        self.assertEqual(old["reason"], "build_mismatch")
        # 没接的平台明确不可用，并给出玩家能看懂的文案
        android = cp.describe(self.c, self.game, platform="android")
        self.assertFalse(android["available"])
        self.assertEqual(android["reason"], "platform")
        self.assertEqual(android["actions"], [])
        self.assertFalse(android["remote"])
        self.assertIn("Mac 与鸿蒙", android["disabledText"])

    def test_remember_per_user_and_no_secret(self):
        layout.game_dir(self.c, GID)
        st = cp.handle_save(self.c, self.game, {"remember": True, "peer": "192.168.1.20:47000", "name": "林克"},
                            user="u1")
        self.assertTrue(st["remembered"])
        self.assertEqual((st["peer"], st["name"]), ("192.168.1.20:47000", "林克"))
        self.assertEqual(cp.status(self.c, GID, "u2")["remembered"], False)
        path = layout.path(self.c, GID, cp.STATE_FILE, create=False)
        self.assertEqual(stat.S_IMODE(path.stat().st_mode), 0o600)
        raw = path.read_text(encoding="utf-8")
        self.assertIn("192.168.1.20:47000", raw)
        self.assertNotIn("code", raw)
        st = cp.remember(self.c, GID, "u1", False)
        self.assertFalse(st["remembered"])
        with self.assertRaises(Failure):
            cp.remember(self.c, GID, "u1", True, "1.2.3.4\n5", "N")

    def test_arm_consume_once_and_match_build_user(self):
        layout.game_dir(self.c, GID)
        st = cp.arm(self.c, self.game, "u1", True, "192.168.1.20:47000", "secret123", "N")
        self.assertTrue(st["armed"])
        self.assertEqual(st["armedMode"], "guest")
        self.assertNotIn("code", json.dumps(st))
        self.assertNotIn("secret123", json.dumps(st))
        intent_path = layout.path(self.c, GID, cp.INTENT_FILE, create=False)
        self.assertEqual(stat.S_IMODE(intent_path.stat().st_mode), 0o600)
        self.assertIn("secret123", intent_path.read_text(encoding="utf-8"))
        state_text = layout.path(self.c, GID, cp.STATE_FILE, create=False).read_text(encoding="utf-8") \
            if layout.path(self.c, GID, cp.STATE_FILE, create=False).exists() else ""
        self.assertNotIn("secret123", state_text)
        d = cp.describe(self.c, self.game, user="u1")
        self.assertNotIn("secret123", json.dumps(d))
        self.assertTrue(d["config"]["armed"])
        # 不匹配的玩家 / 构建不消费
        self.assertIsNone(cp.consume(self.c, self.game, "u2"))
        self.assertTrue(intent_path.exists())
        self.assertIsNone(cp.consume(self.c, game_doc(display="1.9.0", build="b2"), "u1"))
        self.assertTrue(intent_path.exists())
        self.assertIsNone(cp.consume(self.c, game_doc(display="1.8.0", build="b1"), "u1"))
        self.assertTrue(intent_path.exists())
        cfg = cp.consume(self.c, self.game, "u1")
        self.assertEqual((cfg["mode"], cfg["peer"], cfg["code"], cfg["name"]),
                         ("guest", "192.168.1.20:47000", "secret123", "N"))
        self.assertFalse(intent_path.exists())
        self.assertIsNone(cp.consume(self.c, self.game, "u1"))
        # 开房：peer 为空
        st = cp.arm(self.c, self.game, "u1", True, "", "room9", "Host")
        self.assertEqual(st["armedMode"], "host")
        self.assertEqual(cp.consume(self.c, self.game, "u1")["mode"], "host")
        # 取消预约
        cp.arm(self.c, self.game, "u1", True, "1.2.3.4", "c", "n")
        st = cp.arm(self.c, self.game, "u1", False)
        self.assertFalse(st["armed"])
        self.assertFalse(intent_path.exists())
        # 不可用 / 缺房间码
        with self.assertRaises(Failure):
            cp.arm(self.c, game_doc(display="1.8.0"), "u1", True, "1.2.3.4", "c", "n")
        with self.assertRaises(Failure):
            cp.arm(self.c, self.game, "u1", True, "1.2.3.4", "", "n")
        with self.assertRaises(Failure):
            cp.arm(self.c, game_doc(gid="0100C2500FC20000"), "u1", True, "1.2.3.4", "c", "n")

    def test_handle_save_combined_and_validation(self):
        layout.game_dir(self.c, GID)
        st = cp.handle_save(self.c, self.game,
                            {"remember": True, "peer": "10.0.0.2:47000", "name": "A", "arm": True, "code": "xyz"},
                            user="u1")
        self.assertTrue(st["remembered"] and st["armed"])
        self.assertNotIn("xyz", json.dumps(st))
        self.assertNotIn("xyz", layout.path(self.c, GID, cp.STATE_FILE, create=False).read_text(encoding="utf-8"))
        cfg = cp.consume(self.c, self.game, "u1")
        self.assertEqual((cfg["peer"], cfg["name"], cfg["code"]), ("10.0.0.2:47000", "A", "xyz"))
        with self.assertRaises(Failure):
            cp.handle_save(self.c, self.game, {"nope": 1}, user="u1")
        with self.assertRaises(Failure):
            cp.handle_save(self.c, self.game, {"peer": "1.2.3.4"}, user="u1")
        with self.assertRaises(Failure):
            cp.handle_save(self.c, self.game, {"code": "1"}, user="u1")
        with self.assertRaises(Failure):
            cp.handle_save(self.c, game_doc(gid="0100C2500FC20000"), {"remember": True}, user="u1")

    def test_legacy_preview_and_migration(self):
        layout.game_dir(self.c, GID)
        legacy = self.c.private / "coop.ini"
        text = "enabled=1\npeer=192.168.1.138:47000\ncode=123456\nname=Ray\n"
        legacy.write_text(text, encoding="utf-8")
        pv = cp.legacy_preview(self.c, GID, "u1")
        self.assertTrue(pv["available"])
        self.assertEqual(pv["peerMasked"], "192.168.1.*:47000")
        self.assertEqual(pv["nameMasked"], "R***")
        self.assertNotIn("192.168.1.138", json.dumps(pv))
        self.assertNotIn("Ray", json.dumps(pv))
        self.assertNotIn("123456", json.dumps(pv))
        # 跳过：标记已处理，旧文件原样保留
        st = cp.migrate_legacy(self.c, GID, "u1", "skip")
        self.assertFalse(st["legacy"]["available"])
        self.assertTrue(st["legacy"]["handled"])
        self.assertEqual(legacy.read_text(encoding="utf-8"), text)
        self.assertTrue(cp.legacy_preview(self.c, GID, "u2")["available"])
        # 导入：只拿地址与昵称，不拿房间码 / enabled，不删旧文件
        st = cp.migrate_legacy(self.c, GID, "u2", "import")
        self.assertTrue(st["remembered"])
        self.assertEqual((st["peer"], st["name"]), ("192.168.1.138:47000", "Ray"))
        self.assertFalse(st["armed"])
        self.assertEqual(legacy.read_text(encoding="utf-8"), text)
        state_path = layout.path(self.c, GID, cp.STATE_FILE, create=False)
        state_text = state_path.read_text(encoding="utf-8")
        self.assertIn("192.168.1.138:47000", state_text)
        self.assertNotIn("123456", state_text)
        # 写入失败前不动旧文件、不标已处理
        (self.root / "fresh").mkdir()
        c2 = make_ctx(self.root / "fresh", self.game)
        layout.game_dir(c2, GID)
        (c2.private / "coop.ini").write_text(text, encoding="utf-8")
        with mock.patch.object(cp, "atomic", side_effect=OSError("disk full")):
            with self.assertRaises(OSError):
                cp.migrate_legacy(c2, GID, "u3", "import")
        self.assertEqual((c2.private / "coop.ini").read_text(encoding="utf-8"), text)
        self.assertTrue(cp.legacy_preview(c2, GID, "u3")["available"])
        with self.assertRaises(Failure):
            cp.migrate_legacy(self.c, GID, "u1", "other")

    def test_build_launch_consumes_intent_only(self):
        import build
        layout.game_dir(self.c, GID)
        # 旧全局 coop.ini 开着也不能让普通启动进入联机
        (self.c.private / "coop.ini").write_text("enabled=1\npeer=1.2.3.4:47000\ncode=abc\nname=N\n",
                                                 encoding="utf-8")
        env = {}
        self.assertIsNone(build.coop_launch_session(self.c, self.game, env))
        self.assertEqual(env, {})
        # 预约后起局：消费意图、写本局 session 配置并设置环境变量
        cp.arm(self.c, self.game, "default", True, "1.2.3.4:47000", "abc", "N")
        env = {}
        s = build.coop_launch_session(self.c, self.game, env)
        self.assertIsNotNone(s)
        self.assertEqual(s["mode"], "guest")
        self.assertIn("S2A_COOP_CONFIG", env)
        pinned = Path(env["S2A_COOP_CONFIG"])
        self.assertEqual(stat.S_IMODE(pinned.stat().st_mode), 0o600)
        ini = pinned.read_text(encoding="utf-8")
        self.assertIn("peer=1.2.3.4:47000", ini)
        self.assertIn("code=abc", ini)
        self.assertFalse(layout.path(self.c, GID, cp.INTENT_FILE, create=False).exists())
        # 第二次启动：意图已消费，回到普通启动
        env = {}
        self.assertIsNone(build.coop_launch_session(self.c, self.game, env))
        self.assertEqual(env, {})

    def test_changed_intent_is_kept_for_next_launch(self):
        cp.arm(self.c, self.game, "default", True, "", "first", "N", role="host")
        first = cp.session_config(self.c, self.game, "default", consume_intent=False)
        cp.arm(self.c, self.game, "default", True, "", "second", "N", role="host")
        self.assertIsNone(cp.consume(self.c, self.game, "default", expected_token=first["token"]))
        self.assertEqual(cp.consume(self.c, self.game, "default")["code"], "second")

    def test_recovery_confirmation_preserves_one_shot_intent(self):
        import build
        cp.arm(self.c, self.game, "default", True, "", "first", "N", role="host")
        env = {}
        first = build.coop_launch_session(self.c, self.game, env)
        build.coop_cleanup(env)
        world = first["world"]
        good = coop_save.commit(world, first["generation"])
        (world / coop_save.CURRENT).write_bytes(b"missing")
        cp.arm(self.c, self.game, "default", True, "", "second", "N", role="host")
        with self.assertRaises(Failure) as error:
            build.coop_launch_session(self.c, self.game, {})
        self.assertEqual(error.exception.code, "save_recovery")
        self.c.r["overrideRecovery"] = True
        env = {}
        fresh = build.coop_launch_session(self.c, self.game, env)
        self.assertIsNotNone(fresh)
        self.assertEqual(fresh["world"], world)
        self.assertIsNone(fresh["parent"])
        self.assertIn(good.name, coop_save.inspect(world)["recoverable"])
        self.assertEqual((world / coop_save.CURRENT).read_bytes(), b"missing")
        build.coop_cleanup(env)
        self.assertIsNone(build.coop_launch_session(self.c, self.game, {}))

    def test_duel_intent_writes_session_config(self):
        import build
        layout.game_dir(self.c, GID)
        cp.arm(self.c, self.game, "default", True, "1.2.3.4:47000", "abc", "N", duel=True)
        env = {}
        s = build.coop_launch_session(self.c, self.game, env)
        self.assertIsNotNone(s)
        self.assertTrue(s.get("duel"))
        ini = Path(env["S2A_COOP_CONFIG"]).read_text(encoding="utf-8")
        self.assertIn("duel=1", ini)
        build.coop_cleanup(env)
        # 默认不带 duel
        cp.arm(self.c, self.game, "default", True, "1.2.3.4:47000", "abc", "N")
        env = {}
        s = build.coop_launch_session(self.c, self.game, env)
        self.assertFalse(s.get("duel"))
        self.assertNotIn("duel=1", Path(env["S2A_COOP_CONFIG"]).read_text(encoding="utf-8"))
        build.coop_cleanup(env)

    def test_duel_does_not_read_or_replace_coop_progress(self):
        import build

        single = layout.path(self.c, GID, "SaveData")
        single.mkdir(exist_ok=True)
        (single / "progress").write_text("single")
        previous = {}
        # 前两局分别留下合作进度。决斗交换主客后续用决斗档，再切回两份合作档。
        for i, (role, duel, namespace) in enumerate((
            ("host", False, "host"), ("join", False, "guest"),
            ("host", True, "duel"), ("join", True, "duel"),
            ("host", False, "host"), ("join", False, "guest"),
        )):
            peer = "" if role == "host" else "127.0.0.1:47000"
            if i < 3:
                cp.arm(self.c, self.game, "default", True, peer, "abc", "N", duel=duel, role=role)
            else:
                cp.configure(self.c, self.game, "default", dict(role=role, peer=peer, code="abc", duel=duel))
            env = {}
            session = build.coop_launch_session(self.c, self.game, env)
            try:
                self.assertEqual(session["mode"], "guest" if peer else "host")
                self.assertEqual(coop_save.read_coop_ini(env["S2A_COOP_CONFIG"])["peer"], peer)
                parent = previous.get(namespace)
                exchange = Path(env["S2A_SAVE_FOLDER"]) / "progress"
                runtime = Path(env["S2A_RYU_DATA"]) / "progress"
                self.assertEqual(exchange.read_text(), namespace if parent else "single")
                self.assertEqual(runtime.read_text() if runtime.exists() else None, namespace if parent else None)
                self.assertEqual(session["parent"], parent)
                self.assertEqual(session["world"].parent.name, namespace)
                exchange.write_text(namespace)
                runtime.write_text(namespace)
                coop_save.commit(session["world"], session["generation"], reseal=True)
                previous[namespace] = session["generation"]
            finally:
                build.coop_cleanup(env)
        self.assertEqual((single / "progress").read_text(), "single")

    def test_build_cleanup_removes_session_config(self):
        import build
        path = self.root / "session-coop.ini"
        path.write_text("enabled=1\ncode=secret\n", encoding="utf-8")
        env = {"S2A_COOP_CONFIG": str(path), "OTHER": "1"}
        build.coop_cleanup(env)
        self.assertFalse(path.exists())
        self.assertNotIn("S2A_COOP_CONFIG", env)
        self.assertEqual(env["OTHER"], "1")
        build.coop_cleanup(env)   # 没有路径再调不报错

    def test_community_listing_and_save_plugins(self):
        import community
        layout.game_dir(self.c, GID)
        r = community.listing(self.c)
        self.assertEqual(len(r["plugins"]), 1)
        self.assertEqual(r["plugins"][0]["pluginID"], cp.PLUGIN_ID)
        self.c.r = {"gameId": GID, "coop": {"arm": True, "peer": "1.2.3.4:47000", "code": "topsecret", "name": "N"}}
        out = community.save(self.c)
        self.assertTrue(out["plugins"][0]["config"]["armed"])
        self.assertEqual(out["plugins"][0]["config"]["peer"], "1.2.3.4:47000")
        self.assertNotIn("topsecret", json.dumps(out))
        # 非匹配游戏不返回插件
        other = game_doc(gid="0100C2500FC20000")
        (self.c.library / "catalog.json").write_text(json.dumps({"games": [self.game, other]}), encoding="utf-8")
        layout.game_dir(self.c, "0100C2500FC20000")
        self.c.r = {"gameId": "0100C2500FC20000"}
        self.assertEqual(community.listing(self.c)["plugins"], [])


if __name__ == "__main__":
    unittest.main()


class UnknownVersionTests(unittest.TestCase):
    """导入记录里没有包版本（只有程序号）时，插件照常可用（起局再按构建校验），不把玩家挡在「保存」外面。"""

    def test_missing_version_is_provisional_not_mismatch(self):
        root = Path(tempfile.mkdtemp())
        c = make_ctx(root, {"id": GID})
        d = cp.describe(c, {"id": GID})
        self.assertTrue(d["available"])
        self.assertEqual(d["reason"], "")
        self.assertFalse(cp.availability(game_doc(display="2.0.0"))[0], "读得到版本且不符时照旧不可用")


class RoleTests(unittest.TestCase):
    """创建房间 / 加入房间：开房不带对端地址，加入必须带；角色记住，下次打开照旧。"""

    def setUp(self):
        self.root = Path(tempfile.mkdtemp())
        self.game = game_doc()
        self.c = make_ctx(self.root, self.game)

    def test_host_role_drops_peer(self):
        st = cp.handle_save(self.c, self.game, {"remember": True, "role": "host", "peer": "1.2.3.4", "name": "N"})
        self.assertEqual(st["role"], "host")
        st = cp.handle_save(self.c, self.game, {"arm": True, "code": "abc", "peer": "1.2.3.4", "name": "N"})
        self.assertTrue(st["armed"])
        self.assertEqual(st["armedMode"], "host", "创建房间：不带对端地址，按房主开房")
        import build
        env = {}
        s = build.coop_launch_session(self.c, self.game, env)
        self.assertEqual(s["mode"], "host")
        build.coop_cleanup(env)

    def test_join_role_keeps_peer_and_persists(self):
        st = cp.handle_save(self.c, self.game, {"remember": True, "role": "join", "peer": "1.2.3.4:47000", "name": "N"})
        self.assertEqual(st["role"], "join")
        self.assertEqual(cp.status(self.c, cp.PROGRAM_ID, "default", self.game)["role"], "join")
        st = cp.handle_save(self.c, self.game, {"arm": True, "code": "abc", "peer": "1.2.3.4:47000", "name": "N"})
        self.assertEqual(st["armedMode"], "guest")
        import build
        env = {}
        s = build.coop_launch_session(self.c, self.game, env)
        self.assertEqual(s["mode"], "guest")
        build.coop_cleanup(env)

    def test_bad_role_rejected(self):
        with self.assertRaises(Failure):
            cp.handle_save(self.c, self.game, {"arm": True, "code": "abc", "peer": "1.2.3.4", "role": "duel"})


class PersistentConfigTests(unittest.TestCase):
    """常驻联机配置（coop-mac.json）：不要打勾、不消费即删；'下次启动时加入' 以后每次起局都按它联机。"""

    def setUp(self):
        self.root = Path(tempfile.mkdtemp())
        self.game = game_doc()
        self.c = make_ctx(self.root, self.game)

    def test_configure_persists_and_launches_every_time(self):
        import build
        cp.configure(self.c, self.game, "default", {"role": "join", "peer": "1.2.3.4:47000", "code": "abc", "name": "N"})
        path = layout.path(self.c, GID, cp.MAC_CONFIG_FILE, create=False)
        self.assertTrue(path.exists(), "配置落到游戏文件夹的 coop-mac.json")
        self.assertEqual(stat.S_IMODE(path.stat().st_mode), 0o600, "私有权限")
        for _ in range(2):   # 连续两次起局：都在联机，不消费
            env = {}
            s = build.coop_launch_session(self.c, self.game, env)
            self.assertIsNotNone(s)
            self.assertEqual(s["mode"], "guest")
            ini = Path(env["S2A_COOP_CONFIG"]).read_text(encoding="utf-8")
            self.assertIn("peer=1.2.3.4:47000", ini)
            self.assertIn("code=abc", ini)
            build.coop_cleanup(env)
            coop_save.commit(s["world"], s["generation"])

    def test_host_role_rejects_missing_peer_only_for_join(self):
        with self.assertRaises(Failure):
            cp.configure(self.c, self.game, "default", {"role": "join", "peer": "", "code": "abc"})
        cp.configure(self.c, self.game, "default", {"role": "host", "code": "abc", "name": "N"})
        import build
        env = {}
        s = build.coop_launch_session(self.c, self.game, env)
        self.assertEqual(s["mode"], "host")
        build.coop_cleanup(env)

    def test_reenable_then_clear(self):
        cp.configure(self.c, self.game, "default", {"role": "host", "code": "abc", "name": "N"})
        cp.configure(self.c, self.game, "default", {"role": "host", "code": "abc", "name": "N", "enabled": False})
        import build
        env = {}
        self.assertIsNone(build.coop_launch_session(self.c, self.game, env), "关掉后回普通启动")


class RoomRulesTests(unittest.TestCase):
    # 按 s2a_coop_config_parse 的缺省与整数范围独立写期望。测试每个开关的非缺省值。
    defaults = dict(pvp=1, world=1, story=1, liveworld=0, lwhits=1, revive=0, respawn=0,
                    enemy_hp=0, prog=0, inv=0, rupees=0, hostsave=0)
    custom = dict(pvp=0, world=0, story=0, liveworld=1, lwhits=0, revive=3, respawn=2,
                  enemy_hp=400, prog=1, inv=1, rupees=1, hostsave=1)

    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="coop rules ")
        self.addCleanup(tmp.cleanup)
        self.game = game_doc()
        self.c = make_ctx(Path(tmp.name), self.game)
        layout.game_dir(self.c, GID)

    def launch(self):
        import build
        env = {}
        session = build.coop_launch_session(self.c, self.game, env)
        self.assertIsNotNone(session)
        try:
            return dict(line.split("=", 1) for line in Path(env["S2A_COOP_CONFIG"]).read_text().splitlines())
        finally:
            build.coop_cleanup(env)
            coop_save.commit(session["world"], session["generation"])

    def test_saved_rules_from_community_to_session(self):
        import community
        self.c.r["coop"] = dict(role="host", code="private-123", name="N", duel=True, rules=self.custom)
        saved = community.coop_configure(self.c)
        for response in (saved, community.listing(self.c)):
            self.assertNotIn("private-123", json.dumps(response))
            cfg = response["plugins"][0]["config"]
            self.assertTrue(cfg["enabled"] and cfg["configured"] and cfg["hasCode"] and cfg["duel"])
            self.assertEqual(cfg["rules"], self.custom)
        for _ in range(2):
            ini = self.launch()
            self.assertEqual(ini["duel"], "1")
            self.assertEqual({k: int(ini[k]) for k in self.custom}, self.custom)

    def test_empty_code_reuse_and_role_switch(self):
        user = "default"
        st = cp.configure(self.c, self.game, user, dict(role="join", code="", enabled=False))
        self.assertFalse(st["enabled"] or st["hasCode"])
        cp.configure(self.c, self.game, user, dict(role="host", code="secret", rules=self.custom, duel=True))
        st = cp.configure(self.c, self.game, user, dict(role="host", code="", enabled=False))
        self.assertTrue(st["configured"] and st["hasCode"])
        self.assertFalse(st["enabled"])
        self.assertIsNone(cp.session_config(self.c, self.game, user))
        with self.assertRaises(Failure):
            cp.configure(self.c, self.game, "other", dict(role="host", code=""))
        cp.configure(self.c, self.game, user, dict(role="join", peer="127.0.0.1:47000", code="", enabled=True))
        ini = self.launch()
        self.assertEqual((ini["duel"], ini["code"], ini["peer"]), ("1", "secret", "127.0.0.1:47000"))
        self.assertFalse(self.custom.keys() & ini.keys(), "访客不能套用自己开房时的禁友伤和世界开关")
        cp.configure(self.c, self.game, user, dict(role="host", code="", rules={"world": 1}, duel=False))
        ini = self.launch()
        self.assertEqual((ini["peer"], ini["world"], ini["inv"], ini["pvp"]), ("", "1", "1", "0"))
        self.assertNotIn("duel", ini)

    def test_legacy_persistent_defaults_and_redaction(self):
        path = layout.path(self.c, GID, cp.MAC_CONFIG_FILE, create=True)
        path.write_text(json.dumps(dict(schema=1, userId="default", code="private-123", role="host")))
        cfg = cp.describe(self.c, self.game)["config"]
        self.assertNotIn("private-123", json.dumps(cfg))
        self.assertTrue(cfg["enabled"] and cfg["hasCode"])
        self.assertFalse(cfg["duel"])
        self.assertEqual(cfg["rules"], self.defaults)
        self.assertFalse(cp.status(self.c, GID, "other")["hasCode"])
        cp.configure(self.c, self.game, "other", dict(role="host", code="other-secret", duel=True))
        self.assertNotIn("other-secret", json.dumps(cp.describe(self.c, self.game)))
        cp.configure(self.c, self.game, "default", dict(role="host", code="", rules={"pvp": 0}))
        self.assertEqual(self.launch()["code"], "private-123")
        self.assertEqual(cp.session_config(self.c, self.game, "other")["code"], "other-secret")

    def test_one_shot_rules_and_duel(self):
        st = cp.handle_save(self.c, self.game, dict(arm=True, role="host", code="abc", rules=self.custom, duel=True))
        self.assertTrue(st["armed"] and st["duel"])
        self.assertEqual(st["rules"], self.custom)
        ini = self.launch()
        self.assertEqual(ini["duel"], "1")
        self.assertEqual({k: int(ini[k]) for k in self.custom}, self.custom)
        self.assertIsNone(cp.session_config(self.c, self.game, "default"))

    def test_invalid_options_do_not_replace_existing_config(self):
        cp.configure(self.c, self.game, "default", dict(role="host", code="kept"))
        bad = [{"duel": "0"}, {"enabled": "0"}, {"rules": None}, {"rules": []}]
        bad.extend({"rules": {k: v}} for k, v in (("inv", "1"), ("world", 2), ("story", -1), ("revive", 4),
                                                   ("respawn", 3), ("enemy_hp", 401), ("enemy_hp", 1.2),
                                                   ("revive", True), ("other", 1)))
        for extra in bad:
            with self.subTest(options=extra), self.assertRaises(Failure):
                cp.configure(self.c, self.game, "default", dict(role="host", code="changed", **extra))
        self.assertEqual(self.launch()["code"], "kept")


class LaunchWiringTests(unittest.TestCase):
    """起局：存下的常驻配置一定被用（不因版本记录缺失而跳过），联机 Mod 复制进本局世界并给宿主 S2A_MOD_PATH。"""

    def test_saved_config_used_even_when_version_unknown(self):
        import build
        root = Path(tempfile.mkdtemp())
        game = {"id": GID}   # 库记录没有包版本：起局仍要用玩家存下的配置
        c = make_ctx(root, {"id": "${ID}"})   # 占位，只用来建目录骨架
        c.library.mkdir(parents=True, exist_ok=True)
        (c.library / "catalog.json").write_text(json.dumps({"games": [game]}), encoding="utf-8")
        cp.configure(c, game, "default", {"role": "join", "peer": "1.2.3.4:47000", "code": "abc", "name": "N"})
        env = {}
        s = build.coop_launch_session(c, game, env)
        self.assertIsNotNone(s, "配置在 → 起局进联机")
        self.assertEqual(s["mode"], "guest")
        self.assertIn("S2A_COOP_CONFIG", env)
        build.coop_cleanup(env)

    def test_mod_copied_into_session_world(self):
        import build
        orig = build.coop_mod_path
        fake = Path(tempfile.mkdtemp()) / "botw_coop.dylib"
        fake.write_bytes(b"FAKE-DYLIB")
        build.coop_mod_path = lambda: fake
        try:
            root = Path(tempfile.mkdtemp())
            game = game_doc()
            c = make_ctx(root, game)
            cp.configure(c, game, "default", {"role": "host", "code": "abc", "name": "N"})
            env = {}
            session = build.coop_launch_session(c, game, env)
            self.assertEqual(Path(env["S2A_MOD_PATH"]).read_bytes(), b"FAKE-DYLIB")
            self.assertIn("/coop-saves/", str(Path(env["S2A_MOD_PATH"]).resolve()), "放在本局联机世界下的 coop-mod/")
            build.coop_cleanup(env)
            coop_save.commit(session["world"], session["generation"])
            fake.write_bytes(b"NEXT-DYLIB")
            build.coop_launch_session(c, game, env)
            self.assertEqual(Path(env["S2A_MOD_PATH"]).read_bytes(), b"NEXT-DYLIB")
            self.assertEqual(env["S2A_MOD_PRESEAL"], "1")
            build.coop_cleanup(env)
        finally:
            build.coop_mod_path = orig


class EntrancePatchTests(unittest.TestCase):
    """「塞尔达专用」启用时，入口补丁（VFR→跳板）自动进这款的补丁选择：玩家不用另找开关。"""

    def test_configure_enables_entrance_patch(self):
        import community
        root = Path(tempfile.mkdtemp())
        game = game_doc()
        c = make_ctx(root, game)
        src = c.engine / "launchers/shared/coop-patches/full/botw"
        src.mkdir(parents=True)
        (src / "INDEX.tsv").write_text("title_id\tpath\thost_targets\n01007EF00011E000\tcoop.pchtxt\t4000000\n", encoding="utf-8")
        (src / "coop.pchtxt").write_text("@nsobid-CD57B23FA4BBAD65803D9788C01821EE\n@flag offset_shift 0x100\n@enabled\n0151d494 db8aab14\n@stop\n", encoding="utf-8")
        c.r = {"gameId": GID, "coop": {"role": "host", "code": "abc", "name": "N", "enabled": True}}
        out = community.coop_configure(c)
        self.assertTrue(out["entrance"] and out["entrance"]["id"].startswith("other:"), out["entrance"])
        launch = json.loads(community.launch_path(c, GID).read_text())
        self.assertIs(launch["patches"][out["entrance"]["id"]], True, "入口补丁进这款的补丁选择")

    def test_entrance_toggle(self):
        import community
        root = Path(tempfile.mkdtemp())
        game = game_doc()
        c = make_ctx(root, game)
        src = c.engine / "launchers/shared/coop-patches/full/botw"
        src.mkdir(parents=True)
        (src / "coop.pchtxt").write_text("@nsobid-CD57B23FA4BBAD65803D9788C01821EE\n@enabled\n0151d494 db8aab14\n@stop\n", encoding="utf-8")
        c.r = {"gameId": GID, "coop": {"role": "host", "code": "abc", "name": "N", "enabled": True}, "entrance": False}     # 界面上单独那一行的开关
        out = community.coop_configure(c)
        self.assertIs(out["entrance"]["enabled"], False, "界面关掉入口补丁时写进补丁选择 = 关")
        import build
        env = {}
        self.assertIsNone(build.coop_launch_session(c, game, env))
        self.assertNotIn("S2A_MOD_PATH", env)
        c.r = {"gameId": GID, "coop": {"role": "host", "code": "abc", "name": "N2", "enabled": True}}
        self.assertIs(community.coop_configure(c)["entrance"]["enabled"], False, "编辑配置不覆盖明确关闭的入口")
        c.r = {"gameId": GID, "coop": {"role": "host", "code": "abc", "name": "N", "enabled": True}, "entrance": True}
        out = community.coop_configure(c)
        self.assertIs(out["entrance"]["enabled"], True)

    def test_disabled_config_leaves_patch_choice_alone(self):
        import community
        root = Path(tempfile.mkdtemp())
        game = game_doc()
        c = make_ctx(root, game)
        c.r = {"gameId": GID, "coop": {"role": "host", "code": "abc", "name": "N", "enabled": False}}
        community.coop_configure(c)
        launch = json.loads(community.launch_path(c, GID).read_text()) if community.launch_path(c, GID, create=False).exists() else {"patches": {}}
        self.assertFalse(any(v is True for v in (launch.get("patches") or {}).values()))


class EntranceOnlySaveTests(unittest.TestCase):
    """界面那一行开关只发 {"entrance": 真/假}：不带 coop 段也要能存（走联机配置自己的保存，不经过补丁列表校验）。"""

    def test_toggle_without_coop_payload(self):
        import community
        root = Path(tempfile.mkdtemp())
        game = game_doc()
        c = make_ctx(root, game)
        src = c.engine / "launchers/shared/coop-patches/full/botw"
        src.mkdir(parents=True)
        (src / "coop.pchtxt").write_text("@nsobid-CD57B23FA4BBAD65803D9788C01821EE\n@enabled\n0151d494 db8aab14\n@stop\n", encoding="utf-8")
        c.r = {"gameId": GID, "entrance": True}
        out = community.coop_configure(c)
        self.assertIs(out["entrance"]["enabled"], True, "只发 entrance 也能打开")
        c.r = {"gameId": GID, "entrance": False}
        out = community.coop_configure(c)
        self.assertIs(out["entrance"]["enabled"], False, "只发 entrance 也能关")
