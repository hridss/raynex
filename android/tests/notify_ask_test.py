#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
"""出包前问一次通知权限（NotifyAsk + PackActivity 接线），宿主跑、不碰设备：
- 编译跑 NotifyAskTest（判定本身：已授权直接开始、只问一次、等回答才开始、答什么都开始、回答前重建不重复请求、进程被杀后不再问）。
- 读 PackActivity 源码核接线：「开始出包」补齐游戏目录 / prod.keys 后只交给 NotifyAsk、onRequestPermissionsResult 交回答、实例状态存取「在等」、偏好记问过、
  通知权限请求只经 NotifyAsk.Host.request 发。
负对照（改坏后必须红在对应那一条 / 那个用例）：请求后立刻开始；去掉「拒绝后不再问」；重建不恢复「在等」；
点击里绕过 NotifyAsk 直接开始；不接回答；不存实例状态。
"""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ANDROID = Path(__file__).resolve().parents[1]
JAVA = ANDROID / 'app/src/main/java/com/hrids/android'
ASK = JAVA / 'NotifyAsk.java'
TEST = ANDROID / 'tests/NotifyAskTest.java'
ACTIVITY = JAVA / 'PackActivity.java'


def run_java(ask_src):
    """编译（可能改过的）NotifyAsk + NotifyAskTest 并跑；返回 (rc, 输出)。"""
    with tempfile.TemporaryDirectory() as d:
        src = Path(d) / 'NotifyAsk.java'
        src.write_text(ask_src, encoding='utf-8')
        out = Path(d) / 'classes'
        c = subprocess.run(['javac', '-encoding', 'UTF-8', '-Xlint:all', '-Werror', '-d', str(out), str(src), str(TEST)],
                           capture_output=True, text=True)
        if c.returncode:
            return c.returncode, 'javac: ' + c.stdout + c.stderr
        r = subprocess.run(['java', '-ea', '-cp', str(out), 'com.hrids.android.NotifyAskTest'], capture_output=True, text=True)
        return r.returncode, r.stdout + r.stderr


def strip_comments(java):
    java = re.sub(r'/\*.*?\*/', '', java, flags=re.S)
    return re.sub(r'//[^\n]*', '', java)


def method(code, head):
    """head 起、按花括号配平取整个方法体。"""
    i = code.find(head)
    if i < 0:
        return None
    j = code.find('{', i)
    depth = 0
    for k in range(j, len(code)):
        depth += {'{': 1, '}': -1}.get(code[k], 0)
        if depth == 0:
            return code[i:k + 1]
    return None


def wiring_problems(activity):
    bad = []
    code = strip_comments(activity)
    start = method(code, 'private void startClicked(')   # 「开始出包」先补齐目录 / prod.keys（PackSource），再交给 NotifyAsk
    if ('start.setOnClickListener(v -> startClicked());' not in code or start is None or 'ask.startClicked()' not in start
            or 'PackService.start' in start):
        bad.append('activity: start button goes through NotifyAsk only')
    res = method(code, 'public void onRequestPermissionsResult(')
    if res is None or 'ask.answered()' not in res:
        bad.append('activity: permission answer reaches NotifyAsk')
    save = method(code, 'protected void onSaveInstanceState(')
    if save is None or 'ask.waiting()' not in save:
        bad.append('activity: waiting state saved')
    create = method(code, 'protected void onCreate(')
    if create is None or 'ask.restore(' not in create:
        bad.append('activity: waiting state restored')
    if code.count('requestPermissions(') != 1 or 'public void request()' not in code:
        bad.append('activity: the only permission request is NotifyAsk.Host.request')
    if 'putBoolean(ASKED, true)' not in code or 'getBoolean(ASKED, false)' not in code:
        bad.append('activity: asked-once remembered in preferences')
    if 'shouldShowRequestPermissionRationale(' not in code:
        bad.append('activity: denied-before from the system')
    return bad


class NotifyAskTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not shutil.which('javac'):
            raise RuntimeError('找不到 javac（要 JDK 17）')

    def test_decision(self):
        rc, out = run_java(ASK.read_text(encoding='utf-8'))
        print(out.strip().splitlines()[-1])
        self.assertEqual(rc, 0, out)

    def test_decision_negative_controls(self):
        print('【负对照开始】', flush=True)   # 变异按设计红的输出不进门禁红步摘要（tools/test_wired_lint.py 负对照标记）
        self.addCleanup(print, '【负对照结束】', flush=True)
        src = ASK.read_text(encoding='utf-8')
        cases = [
            ('host.request();\n', 'host.request();\n        host.startPack();\n', '请求后等回答、回答前不开始'),
            ('host.granted() || host.asked() || host.deniedBefore()', 'host.granted()', '拒绝后再点不再请求'),
            ('void restore(boolean waiting) { this.waiting = waiting; }', 'void restore(boolean waiting) { }',
             '回答前重建：回答到新实例后开始、不重复请求'),
        ]
        for old, new, case in cases:
            self.assertEqual(src.count(old), 1, old)
            rc, out = run_java(src.replace(old, new))
            self.assertNotEqual(rc, 0, (case, out))
            self.assertIn('✗ ' + case, out, (case, out))
        print(f'notify ask decision negative controls: {len(cases)}')

    def test_wiring(self):
        self.assertEqual(wiring_problems(ACTIVITY.read_text(encoding='utf-8')), [])

    def test_wiring_negative_controls(self):
        print('【负对照开始】', flush=True)   # 变异按设计红的输出不进门禁红步摘要（tools/test_wired_lint.py 负对照标记）
        self.addCleanup(print, '【负对照结束】', flush=True)
        src = ACTIVITY.read_text(encoding='utf-8')
        cases = [
            ('else if (p == null) ask.startClicked();',
             'else if (p == null) { ask.startClicked(); PackService.start(PackActivity.this); }',
             'activity: start button goes through NotifyAsk only'),
            ('if (request == ASK_NOTIFICATIONS) ask.answered();', '', 'activity: permission answer reaches NotifyAsk'),
            ('out.putBoolean(WAITING_ANSWER, ask.waiting());', '', 'activity: waiting state saved'),
            ('if (saved != null) ask.restore(saved.getBoolean(WAITING_ANSWER, false));', '', 'activity: waiting state restored'),
            ('putBoolean(ASKED, true)', 'putBoolean(ASKED, false)', 'activity: asked-once remembered in preferences'),
        ]
        for old, new, expected in cases:
            self.assertEqual(src.count(old), 1, old)
            bad = wiring_problems(src.replace(old, new))
            self.assertTrue(any(b.startswith(expected) for b in bad), (expected, bad))
        print(f'notify ask wiring negative controls: {len(cases)}')


if __name__ == '__main__':
    unittest.main(verbosity=2)
