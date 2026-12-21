# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
"""诊断包里每台手机上 Raynex App 的版本（12-05 D-TK48：推完游戏黑屏，包里看不出手机 App 是哪一版，定不了因）。期望按构造手写：
  ① android_export.app_version：dumpsys package 原文 → (versionName, versionCode) 原值；adb 出错 → (None, None)
  ② library.phone_apps：
     ios 按设备记录列、只给序号不给设备键 / 手机名，带 appVersion / 壳号 / 包名 / 外部 App 包名与版本 / 装机时刻 / 机型种类，旧记录没有的项不出；
     android 现查：已授权的读版本、未授权的只给状态，列设备与读版本各限 5 秒；安卓出包关着 / S2A_DIAG_PHONES=0 / 没有 adb / 列设备出错 → {"error"}，都不抛
反证（手跑核过）：改前没有 app_version / phone_apps → 全红"""
import sys
import types
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import android_export  # noqa: E402
import library  # noqa: E402
from core import Failure  # noqa: E402

DUMPSYS = """Packages:
  Package [com.hrids.android] (1a2b3c):
    versionCode=7020 minSdk=34 targetSdk=35
    versionName=0.1.0-dev
"""


class AppVersion(unittest.TestCase):
    def test_reads_raw_values(self):
        with patch.object(android_export, "_adb", return_value=(0, DUMPSYS)) as adb:
            self.assertEqual(android_export.app_version("adb", "S1", timeout=10), ("0.1.0-dev", 7020))
        self.assertEqual(adb.call_args.kwargs["timeout"], 10)
        self.assertEqual(adb.call_args.args[2:], ("shell", "dumpsys", "package", "com.hrids.android"))

    def test_adb_error_gives_none(self):
        with patch.object(android_export, "_adb", return_value=(1, "adb 超时")):
            self.assertEqual(android_export.app_version("adb", "S1"), (None, None))


class PhoneApps(unittest.TestCase):
    RECS = [("UDID-AAAA", dict(shellId="S1", bundleId="io.s2arm.games.team1", appVersion="0.7.1",
                                signed=dict(at=1796481920.5, device="张三的 iPhone", deviceKind="iPhone"))),
            ("UDID-BBBB", dict(shellId="S0", bundleId="io.s2arm.games.team1")),   # 旧记录：没有 appVersion、没有签名信息
            ("UDID-CCCC", dict(externalBundleId="io.s2arm.games.x.ALT", externalAppVersion="0.6.13")),
            ("UDID-DDDD", "坏记录")]

    def run_with(self, devices=None, adb="/x/adb", versions=None, list_error=None, enabled=True, probe="1"):
        c = types.SimpleNamespace()
        def listed(_, timeout):
            self.list_timeout = timeout
            if list_error:
                raise list_error
            return devices or []
        with patch.object(library.layout, "devices", return_value=self.RECS), \
             patch.dict(library.os.environ, {"S2A_DIAG_PHONES": probe}), \
             patch.object(android_export, "find_adb", return_value=adb) as fa, \
             patch.object(android_export, "enabled", return_value=enabled), \
             patch.object(android_export, "list_devices", side_effect=listed), \
             patch.object(android_export, "app_version", side_effect=lambda a, s, timeout: (versions or {})[s]) as av:
            got = library.phone_apps(c)
            self.find_calls = fa.call_count
            return got, av

    def test_ios_records_without_identifiers(self):
        got, _ = self.run_with(devices=[])
        self.assertEqual(got["ios"], [
            dict(index=1, appVersion="0.7.1", shellId="S1", bundleId="io.s2arm.games.team1", installedAt=1796481920, kind="iPhone"),
            dict(index=2, shellId="S0", bundleId="io.s2arm.games.team1"),
            dict(index=3, externalBundleId="io.s2arm.games.x.ALT", externalAppVersion="0.6.13")])
        text = repr(got)
        self.assertNotIn("UDID", text)
        self.assertNotIn("张三", text)

    def test_android_authorized_and_not(self):
        got, av = self.run_with(devices=[dict(serial="SER1", state="device", model="V2405A"), dict(serial="SER2", state="unauthorized", model="")],
                                versions={"SER1": ("0.1.0-dev", 7020)})
        self.assertEqual(got["android"], [dict(index=1, state="device", model="V2405A", versionName="0.1.0-dev", versionCode=7020),
                                          dict(index=2, state="unauthorized", model=None)])
        self.assertEqual(av.call_count, 1)
        self.assertEqual(av.call_args.kwargs["timeout"], 5)
        self.assertNotIn("SER1", repr(got))

    def test_android_export_off_skips_adb(self):
        got, av = self.run_with(enabled=False, devices=[dict(serial="SER1", state="device", model="X")])
        self.assertEqual(got["android"], {"error": "安卓出包关着"})
        self.assertEqual(av.call_count, 0)

    def test_diag_phones_off_skips_adb(self):
        # 作业层单测缺省 S2A_DIAG_PHONES=0（jobcase.py）：不找 adb、不列设备，iOS 记录照列
        got, av = self.run_with(probe="0", devices=[dict(serial="SER1", state="device", model="X")])
        self.assertEqual(got["android"], {"error": "S2A_DIAG_PHONES=0，不查"})
        self.assertEqual((self.find_calls, av.call_count), (0, 0))
        self.assertFalse(hasattr(self, "list_timeout"))
        self.assertEqual(len(got["ios"]), 3)

    def test_list_devices_bounded(self):
        self.run_with(devices=[])
        self.assertEqual(self.list_timeout, 5)

    def test_no_adb(self):
        got, _ = self.run_with(adb=None)
        self.assertEqual(got["android"], {"error": "这台电脑上没有 adb"})

    def test_list_error_does_not_raise(self):
        got, _ = self.run_with(list_error=Failure("adb devices 失败：x", code="adb_failed"))
        self.assertEqual(got["android"], {"error": "列不出安卓手机（Failure）"})
        self.assertEqual(len(got["ios"]), 3)


if __name__ == "__main__":
    unittest.main()
