#!/usr/bin/env python3
# 门禁输入：launchers/shared/experience.v1.json launchers/macos/frontend/Sources/NX2Apple/ launchers/macos/adapter/Sources/RaynexAppleAdapter/ launchers/macos/Sources/RaynexLauncher/ launchers/macos/frontend/l10n/ launchers/windows/launcher/ launchers/linux/launcher/ launchers/shared/l10n/ pack/jobs/
"""故障报修 / 上传诊断 / 导出诊断包入口已从玩家界面移除（12-16）：负向门禁，只读源码与共享规格，标准库。
期望（按需求手写）：
  ① 共享规格 launcher.items 不再有 report.button / report.hint / console.help.report / diag.fileWord / game.diag /
     diag.upload.* / failcopy.*；errors.items 不再有 diag_upload_failed；规格里不含「故障报修 / 上传诊断 / 导出诊断包 /
     保存诊断包 / 复制错误摘要」玩家句
  ② macOS 新前端 / 适配层 / 旧启动器源码不再出现报修、上传诊断、导出诊断包入口（UploadDiagnosticsSheet、
     CopyReportButton、ReportHint、diagUploadFor、top.report、export.fail.feedback / .copy、diag.upload.* 等）
  ③ Windows / Linux 启动器源码不再出现同类入口（CopyReportButton、ReportHintText、DiagUpload.cs、reportBtn、
     ExportDiagnosticsAsync、console.help.report 等）；Windows UI.Snapshots 的 ReportProbe 已删
  ④ 玩家文案层（Mac 前端 l10n / 共享 l10n 的 launcher 块）不再有 s2arm.diagUpload.* / s2arm.play.diagnostics /
     已删 item 键
  ⑤ 保留项还在（射程对照）：内部诊断导出（Mac Store.exportDiagnostics、RaynexLauncherModel.copyErrorReport、
     控制接口 pull/export、pack/jobs/library.py diagnostics、settings.diagCode）
"""
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
SPEC = ROOT / "launchers/shared/experience.v1.json"
MAC = ROOT / "launchers/macos/frontend/Sources/NX2Apple"
MAC_ADAPTER = ROOT / "launchers/macos/adapter/Sources/RaynexAppleAdapter"
MAC_OLD = ROOT / "launchers/macos/Sources/RaynexLauncher"
MAC_L10N = ROOT / "launchers/macos/frontend/l10n"
WIN = ROOT / "launchers/windows/launcher"
LINUX = ROOT / "launchers/linux/launcher"
SHARED_L10N = ROOT / "launchers/shared/l10n"
PACK_JOBS = ROOT / "pack/jobs"

BANNED_MAC = (
    "UploadDiagnosticsSheet", "CopyReportButton", "ReportHint", "reportHint",
    "UploadNoCode", "DiagUploadCommand", "DiagUploadReceipt", "diagUploadFor", "uploadDiagnostics",
    "top.report", "report.button", "report.hint", "game.diag", "diag.upload.", "diag.fileWord",
    "failcopy.", "export.fail.feedback", "export.fail.copy", "console.help.report",
)
BANNED_CS = (
    "CopyReportButton", "ReportHintText", "ReportHint", "DiagUpload", "reportBtn",
    "top.report", "report.button", "report.hint", "game.diag", "diag.upload", "diag.fileWord",
    "failcopy", "console.help.report", "export.fail.feedback", "export.fail.copy", "ExportDiagnosticsAsync",
)
BANNED_ITEMS = {"report.button", "report.hint", "console.help.report", "diag.fileWord", "game.diag"}
BANNED_PREFIXES = ("diag.upload.", "failcopy.")


def read(p): return p.read_text(encoding="utf-8")


def swift_files(root): return list(root.rglob("*.swift"))


def cs_files(root):
    return [p for p in root.rglob("*.cs") if "/obj/" not in str(p) and "/bin/" not in str(p)]


def hits(files, tokens):
    out = []
    for p in files:
        s = read(p)
        out += [f"{p.relative_to(ROOT)}: {t}" for t in tokens if t in s]
    return sorted(out)


class ReportButtonRemoved(unittest.TestCase):
    def test_spec_keys_removed(self):   # ①
        spec = json.loads(read(SPEC))
        items = {i["id"]: i for i in spec["launcher"]["items"]}
        self.assertFalse(BANNED_ITEMS & set(items), sorted(BANNED_ITEMS & set(items)))
        self.assertFalse([k for k in items if k.startswith(BANNED_PREFIXES)])
        errs = {i.get("id") for i in spec["errors"]["items"]}
        self.assertNotIn("diag_upload_failed", errs)
        text = read(SPEC)
        for phrase in ("故障报修", "上传诊断", "导出诊断包", "保存诊断包", "复制错误摘要"):
            self.assertNotIn(phrase, text)

    def test_mac_sources_removed(self):   # ②
        files = swift_files(MAC) + swift_files(MAC_ADAPTER) + swift_files(MAC_OLD)
        self.assertGreaterEqual(len(files), 100)   # 射程：扫少了说明路径失效
        self.assertEqual(hits(files, BANNED_MAC), [])

    def test_windows_linux_sources_removed(self):   # ③
        files = cs_files(WIN / "App") + cs_files(WIN / "Protocol") + cs_files(LINUX / "App") + cs_files(LINUX / "Protocol")
        self.assertGreaterEqual(len(files), 100)
        self.assertEqual(hits(files, BANNED_CS), [])
        for rel in ("launchers/windows/launcher/App/DiagUpload.cs", "launchers/linux/launcher/App/DiagUpload.cs",
                    "launchers/windows/launcher/UI.Snapshots/ReportProbe.cs"):
            self.assertFalse((ROOT / rel).exists(), rel)
        self.assertNotIn("report-probe", read(WIN / "tests/run.py"))
        self.assertNotIn("reportProbe", read(WIN / "UI.Snapshots/Program.cs"))

    def test_player_l10n_keys_removed(self):   # ④
        for p in sorted(MAC_L10N.glob("*.json")):
            d = json.loads(read(p))
            bad = [k for k in d if k.startswith("s2arm.diagUpload.") or k in ("s2arm.play.diagnostics", "ios.ui.forBugReport")]
            self.assertEqual(bad, [], p.name)
        for p in sorted(SHARED_L10N.glob("*.json")):
            d = json.loads(read(p))
            launcher = d.get("launcher", {})
            bad = [k for k in launcher if k in BANNED_ITEMS or k.startswith(BANNED_PREFIXES) or k == "diag_upload_failed"]
            self.assertEqual(bad, [], p.name)

    def test_internal_diagnostics_kept(self):   # ⑤
        self.assertIn("func exportDiagnostics()", read(MAC_OLD / "Store.swift"))
        self.assertIn("func copyErrorReport(", read(MAC / "RaynexLauncherModel.swift"))
        self.assertIn("POST /diagnostics", read(MAC / "S2ArmControl.swift"))
        self.assertIn("def diagnostics(", read(PACK_JOBS / "library.py"))
        self.assertFalse((PACK_JOBS / "diag_upload.py").exists())
        main = read(PACK_JOBS / "main.py")
        self.assertNotIn("diag_upload", main)
        self.assertNotIn("diagnosticsUpload", main)
        self.assertIn('"settings.diagCode"', read(SPEC))


if __name__ == "__main__":
    unittest.main()
