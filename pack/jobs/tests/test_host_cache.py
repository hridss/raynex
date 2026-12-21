"""Mac 宿主缓存复用判定（build.host_cache_ok，10-24 issue #100 作者场景）：
缓存的 RaynexGame.app 里删掉 / 改掉地址窗口护栏库 libs2a_vaguard.dylib，或 ready.json 是旧格式（没记护栏库摘要），都不许判命中；
宿主包没带六张界面文字表（建时还没拷表的旧缓存）同样不许判命中：面板的界面文字得是打包时那张表，不然只剩英文兜底。
期望按规则手写：完整且签名有效 → 命中；其余五种 → 不命中。另核 stage_host_lproj 把六张表拷进宿主包 Resources。
用 clang 现编一个最小可执行文件与动态库、codesign 临时签名，约 2 秒"""
import shutil
import plistlib
import contextlib
import io
from types import SimpleNamespace
from unittest.mock import patch
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

JOBS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(JOBS))
from core import digest
import build


@unittest.skipUnless(shutil.which("clang") and shutil.which("codesign"), "需要 clang 与 codesign（Mac）")
class HostCacheTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="s2arm host cache ")
        root = Path(self.tmp.name)
        self.app = root / "RaynexGame.app"
        mac = self.app / "Contents/MacOS"
        mac.mkdir(parents=True)
        src = root / "m.c"
        src.write_text("int main(void) { return 0; }\n")
        subprocess.run(["clang", "-o", str(mac / "raynex-host"), str(src)], check=True)
        lib = root / "g.c"
        lib.write_text("void s2a_vaguard_open(void) {}\n")
        subprocess.run(["clang", "-dynamiclib", "-o", str(mac / build.VAGUARD), str(lib)], check=True)
        (self.app / "Contents/Info.plist").write_text(
            '<?xml version="1.0" encoding="UTF-8"?><plist version="1.0"><dict><key>CFBundleExecutable</key><string>raynex-host</string>'
            '<key>CFBundleIdentifier</key><string>com.hrids.test</string><key>CFBundlePackageType</key><string>APPL</string></dict></plist>')
        for lang in build.HOST_LANGS:   # 六张界面文字表（签名前放进去，签名封条才验得过）
            table = self.app / "Contents/Resources" / f"{lang}.lproj" / build.HOST_LPROJ
            table.parent.mkdir(parents=True, exist_ok=True)
            table.write_text(f'"cheats.title" = "{lang}";\n', encoding="utf-8")
        subprocess.run(["codesign", "--force", "--sign", "-", str(mac / build.VAGUARD)], check=True, capture_output=True)
        subprocess.run(["codesign", "--force", "--sign", "-", str(self.app)], check=True, capture_output=True)
        self.stamp = dict(schema=2, sha256=digest(mac / "raynex-host"), guard_sha256=digest(mac / build.VAGUARD),
                          lproj_sha256=build.host_lproj_digest(self.app))
        self.guard = mac / build.VAGUARD

    def tearDown(self):
        self.tmp.cleanup()

    def test_generated_game_bundle_supports_macos15(self):
        private = self.app.parent / "private"
        host_build = private / "tools/mac-host/fixture/build"
        run_root = private / "tool cache/run"
        cache_root = private / "tool cache/cache"
        fixture = self.app / "Contents/MacOS"
        def run(args, log, env):
            if args[0] == "make":
                # make 会把未转义的绝对路径按空格拆成多个目标；本树的临时目录名故意带空格。
                self.assertNotIn(" ", str(args[2]))
                build_arg = next((str(a) for a in args if str(a).startswith("BUILD=")), "")
                root_arg = next((str(a) for a in args if str(a).startswith("ROOT=")), "")
                self.assertTrue(build_arg and " " not in build_arg)
                self.assertTrue(root_arg and " " not in root_arg)
                for key in ("S2A_RUN_ROOT", "S2A_CS_CACHE", "S2A_VPX_CACHE",
                            "S2A_OPUS_CACHE", "S2A_DAV1D_CACHE"):
                    self.assertIn(key, env)
                    self.assertNotIn(" ", env[key])
                    self.assertTrue(Path(env[key]).is_dir())
                host_build.mkdir(parents=True, exist_ok=True)
                for name in ("raynex-host", build.VAGUARD):
                    shutil.copy2(fixture / name, host_build / name)
            else:
                subprocess.run([str(x) for x in args], check=True, capture_output=True)
        env = {
            "DEVELOPER_DIR": "fixture",
            "S2A_RUN_ROOT": str(run_root),
            "S2A_CS_CACHE": str(cache_root / "nxaot"),
            "S2A_VPX_CACHE": str(cache_root / "vpx"),
            "S2A_OPUS_CACHE": str(cache_root / "opus"),
            "S2A_DAV1D_CACHE": str(cache_root / "dav1d"),
        }
        context = SimpleNamespace(private=private, engine=self.app.parent / "engine",
                                  run=run, emit=lambda *a, **k: None)
        with patch("embedded.artifact", return_value=None):
            app = build.compile_host(context, "fixture", env, self.app.parent)
        info = plistlib.loads((app / "Contents/Info.plist").read_bytes())
        self.assertEqual(info["LSMinimumSystemVersion"], "15.0")
        self.assertEqual(info["CFBundleExecutable"], "raynex-host")
        # 本地联机·同一 Wi-Fi（Mac 宿主编进 ios/ldn_lan.m）：系统「本地网络」授权要说明文字，Bonjour 服务名与 iOS App 同一个
        self.assertEqual(info["NSBonjourServices"], ["_s2arm-ldn._tcp"])
        self.assertIn("same Wi-Fi", info["NSLocalNetworkUsageDescription"])

    def test_complete_signed_cache_hits(self):
        self.assertTrue(build.host_cache_ok(self.app, self.stamp))

    def test_deleted_guard_misses(self):   # 作者的复现：删掉副本里的护栏库
        self.guard.unlink()
        self.assertFalse(build.host_cache_ok(self.app, self.stamp))

    def test_modified_guard_misses(self):
        with self.guard.open("ab") as f:
            f.write(b"\0")
        self.assertFalse(build.host_cache_ok(self.app, self.stamp))

    def test_old_stamp_without_guard_digest_misses(self):
        self.assertFalse(build.host_cache_ok(self.app, dict(schema=1, sha256=self.stamp["sha256"])))

    def test_old_stamp_without_lproj_digest_misses(self):   # 建时还没拷界面文字表的旧缓存：面板只剩英文兜底，不许复用
        self.assertFalse(build.host_cache_ok(self.app, dict(schema=1, sha256=self.stamp["sha256"], guard_sha256=self.stamp["guard_sha256"])))

    def test_missing_lproj_tables_miss(self):   # 宿主包里少了一张界面文字表：摘要对不上，不许复用
        (self.app / "Contents/Resources/zh-Hans.lproj" / build.HOST_LPROJ).unlink()
        self.assertFalse(build.host_cache_ok(self.app, self.stamp))

    def test_broken_app_signature_misses(self):   # 摘要都对、App 签名被破坏（往 Contents 加了没签进去的文件）
        (self.app / "Contents/extra.txt").write_text("x")
        self.assertFalse(build.host_cache_ok(self.app, self.stamp))

    def test_stage_host_lproj_copies_six_tables(self):
        engine = Path(self.tmp.name) / "engine"
        for lang in build.HOST_LANGS:
            table = engine / "ios/l10n" / f"{lang}.lproj" / build.HOST_LPROJ
            table.parent.mkdir(parents=True, exist_ok=True)
            table.write_text(f'"cheats.title" = "{lang}";\n', encoding="utf-8")
        app = Path(self.tmp.name) / "staged/RaynexGame.app"
        context = SimpleNamespace(engine=engine, emit=lambda *a, **k: None)
        staged = build.stage_host_lproj(context, app)
        self.assertEqual(sorted(staged), sorted(build.HOST_LANGS))
        for lang in build.HOST_LANGS:
            copied = app / "Contents/Resources" / f"{lang}.lproj" / build.HOST_LPROJ
            self.assertTrue(copied.is_file(), lang)
            self.assertEqual(copied.read_bytes(), (engine / "ios/l10n" / f"{lang}.lproj" / build.HOST_LPROJ).read_bytes())

    def test_stage_host_lproj_keeps_going_without_tables(self):   # 引擎快照里没有表（老快照）：不挡起局，面板退回英文兜底
        engine = Path(self.tmp.name) / "empty-engine"
        engine.mkdir(parents=True, exist_ok=True)
        app = Path(self.tmp.name) / "staged-empty/RaynexGame.app"
        context = SimpleNamespace(engine=engine, emit=lambda *a, **k: None)
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            staged = build.stage_host_lproj(context, app)
        self.assertEqual(staged, [])
        self.assertIn("ios/l10n", err.getvalue())   # 作业日志里留一行（不是给玩家看的句子）


if __name__ == "__main__":
    unittest.main()
