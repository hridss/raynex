"""诊断包补采（pack/jobs/win_diag.py，D-K8NM）。期望手写：
  ① wevtutil 文本按「Event[n]」分段，只留提到我们工具的（dsh_batch / dotnet / python / metal / Raynex），别的程序的崩溃不收
  ② 两份日志都查：应用程序日志正常、Defender 日志读不了 → 正文写明读不了的原因，摘要里 scanned / kept / error 对得上
  ③ 不是 Windows（且没换掉 run）→ 不采（None）
  ④ build.log：同款多次出库留下多个 work.stage.*，取改动时间最新的那份、末尾 80 行；没有 → None
  ⑤ collect：有 build.log 的款收成 logs/direct-build-<游戏号>.log，没有的款摘要记 False"""
import os
import subprocess
import tempfile
import time
import types
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import win_diag  # noqa: E402

APP = """Event[0]
  Log Name: Application
  Source: Application Error
  Description:
Faulting application name: dsh_batch.exe, version: 1.0.0.0
Exception code: 0xc0000005
Event[1]
  Log Name: Application
  Source: Application Error
  Description:
Faulting application name: chrome.exe
Event[2]
  Log Name: Application
  Source: Windows Error Reporting
  Description:
P1: dotnet.exe
"""


class Events(unittest.TestCase):
    def test_split_and_keep_ours(self):
        evs = win_diag.events_of(APP)
        self.assertEqual(len(evs), 3)
        kept = win_diag.ours(evs)
        self.assertEqual([("dsh_batch.exe" in e, "dotnet.exe" in e) for e in kept], [(True, False), (False, True)])
        self.assertFalse(any("chrome.exe" in e for e in kept))

    def test_two_logs_one_unreadable(self):
        calls = []
        def run(args, capture_output, timeout):
            calls.append(args[2])
            if args[2] == "Application":
                return types.SimpleNamespace(returncode=0, stdout=APP.encode(), stderr=b"")
            return types.SimpleNamespace(returncode=5, stdout=b"", stderr="拒绝访问。".encode())
        text, summary = win_diag.windows_events(run=run)
        self.assertEqual(calls, ["Application", win_diag.DEFENDER_LOG])
        self.assertEqual(summary["application"], dict(scanned=3, kept=2, error=None))
        self.assertEqual((summary["defender"]["scanned"], summary["defender"]["kept"]), (0, 0))
        self.assertIn("退出码 5", summary["defender"]["error"])
        self.assertIn("dsh_batch.exe", text)
        self.assertIn("读不了：退出码 5", text)
        self.assertNotIn("chrome.exe", text)

    def test_gbk_output(self):   # 中文 Windows：wevtutil 按 GBK 输出（中文 Windows 出包机实测），中文不能成乱码
        gbk = "Event[0]\n  Source: Application Error\n  Description:\n错误应用程序名称: dsh_batch.exe\n".encode("gbk")
        def run(args, capture_output, timeout):
            return types.SimpleNamespace(returncode=0, stdout=gbk if args[2] == "Application" else b"", stderr=b"")
        text, summary = win_diag.windows_events(run=run)
        self.assertIn("错误应用程序名称: dsh_batch.exe", text)
        self.assertEqual(summary["application"]["kept"], 1)

    def test_no_wevtutil(self):
        def run(*a, **k): raise FileNotFoundError()
        _, summary = win_diag.windows_events(run=run)
        self.assertEqual(summary["application"]["error"], "没有 wevtutil")

    @unittest.skipIf(os.name == "nt", "只在非 Windows 上核「不采」")
    def test_not_windows(self):
        self.assertEqual(win_diag.windows_events(), (None, None))


class BuildTail(unittest.TestCase):
    def setUp(self):
        self.t = Path(tempfile.mkdtemp()); self.addCleanup(lambda: __import__("shutil").rmtree(self.t, True))

    def log(self, stage, n, age):
        d = self.t / f"work.stage.{stage}"; d.mkdir()
        p = d / "build.log"; p.write_text("".join(f"{stage} 第 {i} 行\n" for i in range(n)), encoding="utf-8")
        t = time.time() - age; os.utime(p, (t, t))

    def test_newest_last_80(self):
        self.log(111, 200, age=100); self.log(222, 100, age=10)
        body, _ = win_diag.build_tail(self.t)
        lines = body.splitlines()
        self.assertEqual(len(lines), 80)
        self.assertEqual((lines[0], lines[-1]), ("222 第 20 行", "222 第 99 行"))

    def test_none(self):
        self.assertEqual(win_diag.build_tail(self.t), (None, None))
        self.assertEqual(win_diag.build_tail(self.t / "不存在"), (None, None))

    def test_collect(self):
        self.log(333, 5, age=1)
        dirs = {"0400A3A01EE4C000": self.t, "0100000000010000": self.t / "空"}
        got = win_diag.collect(None, ["0400a3a01ee4c000", "0100000000010000", None], lambda c, g: dirs[g])
        names = [m for m, _ in got["files"] if m.startswith("logs/direct-build-")]
        self.assertEqual(names, ["logs/direct-build-0400A3A01EE4C000.log"])
        self.assertEqual(got["summary"]["directBuildLogs"], {"0100000000010000": False, "0400A3A01EE4C000": True})


if __name__ == "__main__":
    unittest.main()
