#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
"""launchers/shared/experience_strings.py：从体验规格生成 iOS .strings 片段。期望值按规格与 errors.py 手写"""
import json, shutil, subprocess, sys, tempfile, unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / "launchers/shared/experience_strings.py"


def run(*args):
    return subprocess.run([sys.executable, "-B", str(TOOL), *args], capture_output=True, text=True, encoding="utf-8")


class ExperienceStrings(unittest.TestCase):
    def test_both_languages_cover_every_ios_code(self):
        codes = sorted(i["code"] for i in json.loads((ROOT / "launchers/shared/experience.v1.json").read_text(encoding="utf-8"))["errors"]["items"] if i["code"].startswith(("ios_install_", "ios_import_")))
        self.assertEqual(len(codes), 13)   # 11-13 加着色器更新包两个码；11-16 加导入来的 IMG 坏（ios_import_img_corrupt）
        for lang in ("zh-Hans", "zh-Hant", "en"):
            with self.subTest(lang=lang):
                p = run("--lang", lang)
                self.assertEqual(p.returncode, 0, p.stderr)
                keys = [l.split('"')[1] for l in p.stdout.splitlines() if l.startswith('"')]
                alert = ("ios_install_no_space", "ios_install_write_failed")   # 12-01：提示框专用的下一步（errors.py PHONE_ALERT_RECOVERY）
                self.assertEqual(keys, [f"error.{c}.{k}" for c in codes for k in (("title", "next", "nextAlert") if c in alert else ("title", "next"))])

    def test_zh_hant_from_table_and_missing_sentence_is_red(self):
        # 繁中按简中原句查 experience_zh_hant.json（手写台港用语）；对照表少一句 → 退出 1 并点名那句，不出半套
        out = run("--lang", "zh-Hant").stdout
        self.assertIn('"error.ios_install_no_space.title" = "手機空間不足";', out)
        self.assertIn('"error.ios_install_unknown.next" = "重新安裝 Raynex 後再試。";', out)
        table = ROOT / "launchers/shared/experience_zh_hant.json"
        saved = table.read_text(encoding="utf-8")
        try:
            t = json.loads(saved); del t["手机空间不够"]
            table.write_text(json.dumps(t, ensure_ascii=False), encoding="utf-8")
            p = run("--lang", "zh-Hant")
            self.assertEqual(p.returncode, 1)
            self.assertIn("手机空间不够", p.stderr)
        finally:
            table.write_text(saved, encoding="utf-8")

    def test_known_values(self):
        self.assertIn('"error.ios_install_unknown.title" = "未知原因";', run("--lang", "zh-Hans").stdout)
        self.assertIn('"error.ios_install_no_space.next" = "Free up some space, then tap Retry.";', run("--lang", "en").stdout)

    def test_alert_next_never_names_a_button_the_alert_lacks(self):
        # 12-01 D-Y2GA：手机上 .s2arm 导入 / 「放这里导入」认领失败只弹一个「好」的提示框，正文却说「清出空间后点「重试」」。
        # 期望（手写）：六种语言里，凡是 .next 叫玩家点「重试」的码都有 .nextAlert，且 .nextAlert 不再提「重试」；
        #   ios_install_no_space 的简中提示框下一步 = 「清出空间后，重新打开 S2Arm 再导入一次。」
        retry = {"zh-Hans": "重试", "zh-Hant": "重試", "en": "Retry", "ja": "再試行", "es": "Reintentar", "fr": "Réessayer"}
        for lang, word in retry.items():
            with self.subTest(lang=lang):
                p = run("--lang", lang); self.assertEqual(p.returncode, 0, p.stderr)
                rows = dict((l.split('"')[1], l.split('" = "', 1)[1].rsplit('";', 1)[0]) for l in p.stdout.splitlines() if l.startswith('"'))
                needs = sorted(k[:-len(".next")] for k, v in rows.items() if k.endswith(".next") and word in v)
                self.assertTrue(needs, f"{lang}：没有一个码提到「{word}」，判据失灵")
                for base in needs:
                    self.assertIn(base + ".nextAlert", rows, f"{lang}：{base}.next 叫点「{word}」，提示框里没有这个按钮，缺 .nextAlert")
                    self.assertNotIn(word, rows[base + ".nextAlert"], f"{lang}：{base}.nextAlert 还在叫点「{word}」")
        zh = run("--lang", "zh-Hans").stdout
        self.assertIn('"error.ios_install_no_space.nextAlert" = "清出空间后，重新打开 Raynex 再导入一次。";', zh)

    def test_alert_call_sites_ask_for_the_alert_wording(self):
        # ios/app.m：两处只有「好」的提示框（.s2arm 导入、「放这里导入」认领）要取提示框版的下一步（第二个参数 1）；
        #   游戏库卡片有「重试」按钮，照旧 install_error_text（= 不取提示框版）。期望手写：提示框那两行都调 install_error_text_ex(…, 1)；
        #   空间不够时写「手机现在剩多少」的句子六种语言都在（不写「要多少」：.s2arm 是压缩包，文件大小说明不了要多少空间）
        src = (ROOT / "ios/app.m").read_text(encoding="utf-8")
        alert_lines = [l for l in src.splitlines() if "install_error_text" in l and ("UIAlertController" in l or "top_alert(" in l)]
        self.assertEqual(len(alert_lines), 2, alert_lines)
        for l in alert_lines:
            self.assertRegex(l, r"install_error_text_ex\([^;]*?, 1\)", l)
        for lang in ("zh-Hans", "zh-Hant", "en", "ja", "es", "fr"):
            strings = (ROOT / f"ios/l10n/{lang}.lproj/RaynexHost.strings").read_text(encoding="utf-8")
            for key, slots in (("error.space.left", ("%@",)),):
                line = next((l for l in strings.splitlines() if l.startswith(f'"{key}" = ')), "")
                with self.subTest(lang=lang, key=key):
                    self.assertTrue(line, f"{lang} 缺 {key}")
                    for s in slots: self.assertIn(s, line)

    @unittest.skipUnless(shutil.which("plutil"), "只有 macOS 带 plutil")
    def test_output_is_a_valid_strings_file(self):
        for lang in ("zh-Hans", "en"):
            with tempfile.TemporaryDirectory() as d:
                f = Path(d, "RaynexHost.strings"); f.write_text(run("--lang", lang).stdout, encoding="utf-8")
                self.assertEqual(subprocess.run(["plutil", "-lint", str(f)], capture_output=True).returncode, 0, lang)

    def test_missing_english_fails_and_names_the_code(self):
        spec = json.loads((ROOT / "launchers/shared/experience.v1.json").read_text(encoding="utf-8"))
        spec["errors"]["items"].append({"code": "ios_install_zz_probe", "title": {"zh-Hans": "探针", "en": ""}, "detail": {}, "next_action": {"from": "pack/jobs/errors.py"}})
        with tempfile.TemporaryDirectory() as d:
            f = Path(d, "spec.json"); f.write_text(json.dumps(spec, ensure_ascii=False), encoding="utf-8")
            p = run("--lang", "en", "--spec", str(f))
        self.assertEqual(p.returncode, 1); self.assertIn("ios_install_zz_probe", p.stderr)
        self.assertEqual(p.stdout, "")   # 不出半套


if __name__ == "__main__":
    unittest.main()
