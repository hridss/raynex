#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
"""Nextendo 在线联机设置契约：纯 Java 策略 + 安卓启动接线 + 服务层读同一份配置。"""
from pathlib import Path
import subprocess
import tempfile
import unittest

ANDROID = Path(__file__).resolve().parents[1]
JAVA = ANDROID / 'app/src/main/java/com/hrids/android'
RES = ANDROID / 'app/src/main/res'
ROOT = ANDROID.parent


class NextendoSettingsTest(unittest.TestCase):
    def test_release_startup_wiring(self):
        main = (JAVA / 'MainActivity.java').read_text(encoding='utf-8')
        self.assertIn('AndroidNextendoSettings.apply(this);', main)
        self.assertLess(main.index('AndroidNextendoSettings.apply(this);'), main.index('NativeBridge.createGame()'))

        library = (JAVA / 'LibraryActivity.java').read_text(encoding='utf-8')
        self.assertIn('AndroidNextendoSettings.show(this)', library)
        self.assertIn('R.string.appsettings_nextendo', library)

        adapter = (JAVA / 'AndroidNextendoSettings.java').read_text(encoding='utf-8')
        self.assertIn('Os.setenv("NEXTENDO_CONFIG", file(context).getAbsolutePath(), true)', adapter)
        self.assertIn('getFilesDir()', adapter)
        self.assertNotIn('BuildConfig.DEBUG', adapter)

        config = (ROOT / 'services/S2A.Services/Online/NextendoConfig.cs').read_text(encoding='utf-8')
        self.assertIn('NEXTENDO_CONFIG', config)

    def test_strings(self):
        for lang in ('values', 'values-zh'):
            text = (RES / lang / 'strings.xml').read_text(encoding='utf-8')
            for key in ('nextendo_settings', 'nextendo_enable', 'nextendo_sign_in', 'nextendo_sign_out',
                        'nextendo_status_signed_out', 'nextendo_status_signed_in', 'nextendo_help',
                        'nextendo_error_timeout', 'nextendo_sign_in_channel', 'nextendo_sign_in_waiting'):
                self.assertIn(f'<string name="{key}">', text, f'{lang} missing {key}')
        status = (RES / 'values' / 'strings.xml').read_text(encoding='utf-8')
        self.assertIn('%1$s', status)
        self.assertIn('%2$s', status)

    def test_sign_in_keeps_process_alive(self):
        """回环回调只能由本进程的 ServerSocket 收到；切到浏览器后进程会被冻结/回收。

        真机现象：授权后浏览器跳 http://127.0.0.1:<port>/callback 一直挂起。
        登录期间必须由前台服务把进程固定在 foreground-service 优先级。
        """
        adapter = (JAVA / 'AndroidNextendoSettings.java').read_text(encoding='utf-8')
        self.assertIn('NextendoSignInService.start(activity);', adapter)
        self.assertIn('NextendoSignInService.stop(activity.getApplicationContext());', adapter)

        service = JAVA / 'NextendoSignInService.java'
        self.assertTrue(service.is_file(), 'foreground keepalive service missing')
        text = service.read_text(encoding='utf-8')
        self.assertIn('startForeground(', text)
        self.assertIn('ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE', text)

        manifest = (ANDROID / 'app/src/main/AndroidManifest.xml').read_text(encoding='utf-8')
        self.assertIn('android:name=".NextendoSignInService"', manifest)
        self.assertIn('android:foregroundServiceType="specialUse"', manifest)

    def run_policy(self, mutation=None):
        source = (JAVA / 'NextendoSettings.java').read_text(encoding='utf-8')
        if mutation:
            self.assertIn(mutation[0], source)
            source = source.replace(*mutation)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            policy = root / 'NextendoSettings.java'
            policy.write_text(source, encoding='utf-8')
            subprocess.run(['javac', '-encoding', 'UTF-8', '-d', tmp, str(policy),
                            str(ANDROID / 'tests/NextendoSettingsTest.java')], check=True)
            return subprocess.run(['java', '-ea', '-cp', tmp, 'com.hrids.android.NextendoSettingsTest'],
                                  capture_output=True, text=True)

    def test_login_feedback_and_commit(self):
        source = (JAVA / 'AndroidNextendoSettings.java').read_text(encoding='utf-8')
        self.assertNotIn('登录成功', source)
        self.assertNotIn('new FileOutputStream(path)', source)
        self.assertIn('NextendoSettings.setEnabled(', source)
        self.assertIn('NextendoSettings.signOut(', source)
        self.assertIn('NextendoSettings.signIn(', source)
        self.assertIn('R.string.nextendo_save_error', source)

    def test_policy(self):
        result = self.run_policy()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_stale_settings_negative_control(self):
        result = self.run_policy(('latest -> latest.enabled = enabled',
                                  'latest -> { latest.enabled = enabled; latest.onlineBlocked = false; }'))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('switch must preserve service fields', result.stderr)

    def test_sha256_negative_control(self):
        result = self.run_policy(('MessageDigest.getInstance("SHA-256")', 'MessageDigest.getInstance("SHA-1")'))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('S256 challenge must match RFC 7636 vector', result.stderr)

    def test_scope_negative_control(self):
        result = self.run_policy(('static final String SCOPE = "game.matchmaking identity";',
                                  'static final String SCOPE = "identity";'))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('scope must request the game token', result.stderr)


if __name__ == '__main__':
    unittest.main()
