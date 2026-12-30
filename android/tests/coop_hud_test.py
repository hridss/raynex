#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
"""合作联机地图箭头的启动、窗口清理和宿主帧契约。"""
from pathlib import Path
import subprocess
import tempfile
import unittest

ANDROID = Path(__file__).resolve().parents[1]
JAVA = ANDROID / 'app/src/main/java/com/hrids/android'


class CoopHudTest(unittest.TestCase):
    def test_wiring(self):
        main = (JAVA / 'MainActivity.java').read_text(encoding='utf-8')
        self.assertIn('gameMode && runtimeLoaded && CoopSettings.hudEnabled(getIntent())', main)
        self.assertLess(main.index('root.addView(surface)'), main.index('root.addView(coopHud'))
        self.assertLess(main.index('root.addView(coopHud'), main.index('root.addView(touchPad'))
        self.assertIn('openCoopHudRoom()', main)
        for start, cleanup in [('void onPause()', 'setActive(false)'),
                               ('void surfaceDestroyed(', 'setActive(false)'),
                               ('void stopGame(String why, boolean normal, boolean cleanEnd)', 'destroy()')]:
            body = main.split(start, 1)[1].split('\n    }', 1)[0]
            self.assertIn('coopHud.frames.' + cleanup, body)
        self.assertIn('stopGame("activity destroyed", false)', main)
        settings = (JAVA / 'CoopSettings.java').read_text(encoding='utf-8')
        self.assertIn('getBoolean(key(titleId, KEY_HUD), false)', settings)
        self.assertIn('getBooleanExtra(EXTRA_HUD, false)', settings)
        self.assertIn('intent.putExtra(EXTRA_HUD,', settings)

    def run_model(self, mutation=None):
        source = (JAVA / 'CoopHud.java').read_text(encoding='utf-8')
        if mutation:
            self.assertIn(mutation[0], source)
            source = source.replace(*mutation)
        with tempfile.TemporaryDirectory() as tmp:
            model = Path(tmp) / 'CoopHud.java'
            model.write_text(source, encoding='utf-8')
            subprocess.run(['javac', '-encoding', 'UTF-8', '-d', tmp, str(model),
                            str(ANDROID / 'tests/CoopHudTest.java')], check=True)
            return subprocess.run(['java', '-ea', '-cp', tmp, 'com.hrids.android.CoopHudTest'],
                                  capture_output=True, text=True)

    def test_model(self):
        result = self.run_model()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_dropped_clear(self):
        result = self.run_model(('room = null;\n                update(null);', 'room = null;'))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('leave clears the last frame', result.stderr)


if __name__ == '__main__':
    unittest.main()
