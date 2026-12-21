#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
"""安卓四键布局（PadFace.java，#528 第 10 项）逐值对共用头 runtime/include/s2a_pad_face.h：
同一张表由 C 程序（include 共用头）和 Java 各打一遍：-1..256 每个字节的 valid、0..255 的四个源编号、64 种按键组合经 apply 的结果。
参照是共用头本身（Mac 走的同一份），不是被测的 Java。负对照：把 Java apply 换成反向排列 / valid 放宽，表必须对不上。
"""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest

ANDROID = Path(__file__).resolve().parents[1]
JAVA = ANDROID / 'app/src/main/java/com/hrids/android/PadFace.java'
HEADER_DIR = ANDROID.parent / 'runtime/include'

C_PROBE = r'''#include "s2a_pad_face.h"
#include <stdio.h>
int main(void) {
    for (int m = -1; m <= 256; m++) {
        printf("%d %d", m, s2a_face_valid(m));
        if (m >= 0 && m <= 255) for (int t = 0; t < 4; t++) printf(" %d", s2a_face_source(m, t));
        for (unsigned b = 0; b < 64; b++) printf(" %llu", (unsigned long long)s2a_face_apply(b, m));
        printf("\n");
    }
    return 0;
}
'''

JAVA_PROBE = r'''package com.hrids.android;
public final class PadFaceProbe {
    public static void main(String[] a) {
        StringBuilder out = new StringBuilder();
        for (int m = -1; m <= 256; m++) {
            out.append(m).append(' ').append(PadFace.valid(m) ? 1 : 0);
            if (m >= 0 && m <= 255) for (int t = 0; t < 4; t++) out.append(' ').append(PadFace.source(m, t));
            for (int b = 0; b < 64; b++) out.append(' ').append(PadFace.apply(b, m));
            out.append('\n');
        }
        System.out.print(out);
    }
}
'''


def compiler():
    for name in (os.environ.get('CC'), 'cc', 'gcc', 'clang'):
        if name and shutil.which(name):
            return name
    raise unittest.SkipTest('no C compiler')


class PadFaceReferenceTest(unittest.TestCase):
    def table_c(self, tmp):
        src = tmp / 'probe.c'
        src.write_text(C_PROBE, encoding='utf-8')
        subprocess.run([compiler(), '-std=c11', '-O1', '-I', str(HEADER_DIR), str(src), '-o', str(tmp / 'probe')], check=True)
        return subprocess.run([str(tmp / 'probe')], check=True, capture_output=True, text=True).stdout

    def table_java(self, tmp, source):
        pkg = tmp / 'src/com/hrids/android'
        pkg.mkdir(parents=True, exist_ok=True)
        (pkg / 'PadFace.java').write_text(source, encoding='utf-8')
        (pkg / 'PadFaceProbe.java').write_text(JAVA_PROBE, encoding='utf-8')
        subprocess.run(['javac', '-encoding', 'UTF-8', '-d', str(tmp / 'out'), str(pkg / 'PadFace.java'), str(pkg / 'PadFaceProbe.java')], check=True)
        return subprocess.run(['java', '-cp', str(tmp / 'out'), 'com.hrids.android.PadFaceProbe'], check=True, capture_output=True, text=True).stdout

    def test_java_matches_shared_header(self):
        with tempfile.TemporaryDirectory() as t:
            tmp = Path(t)
            want, got = self.table_c(tmp), self.table_java(tmp, JAVA.read_text(encoding='utf-8'))
            self.assertEqual(len(want.splitlines()), 258)
            self.assertEqual(sum(1 for line in want.splitlines() if line.split()[1] == '1'), 24, 'header: 24 permutations')
            self.assertEqual(got, want, 'PadFace.java differs from runtime/include/s2a_pad_face.h')
            print('PadFace = s2a_pad_face.h: 258 bytes × (valid, sources, 64 button patterns)')

    def test_negative_controls(self):
        source = JAVA.read_text(encoding='utf-8')
        print('【负对照开始】', flush=True)   # 变异按设计对不上的输出不进门禁红步摘要（tools/test_wired_lint.py 负对照标记）
        self.addCleanup(lambda: print('【负对照结束】', flush=True))
        for old, new in [
            ('result |= ((buttons >> source(map, i)) & 1) << i;', 'result |= ((buttons >> i) & 1) << source(map, i);'),   # 反向排列
            ('return seen == 15;', 'return seen != 0;'),                                                                    # 不核是不是排列
            ('if (!valid(map)) map = IDENTITY;', ''),                                                                       # 不合法不回落
        ]:
            with self.subTest(mutant=new):
                self.assertEqual(source.count(old), 1, old)
                with tempfile.TemporaryDirectory() as t:
                    tmp = Path(t)
                    self.assertNotEqual(self.table_java(tmp, source.replace(old, new)), self.table_c(tmp), new)


if __name__ == '__main__':
    unittest.main()
