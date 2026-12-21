#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
"""金手指面板（Cheats.java）逐个对参照，参照都不是被测的 Java：
- 切段：服务层 services/S2A.Services/Cheats.cs 的 Entry / Parse 原文取出来编成 C# 小程序，按服务层读法（File.ReadAllText）读同一批 txt，
  条目名与主代码标记逐个对（开关键「文件名/条目名」要和服务层认的一样，开了才真生效）；
- 版本对不对得上：服务层 Cheats.cs 的 BuildMatches / HeaderMatches 原文（同上编进去），按 Load 里那一行组合
  （BuildMatches(主名) && (没有条目 || HeaderMatches(全文))，主名 = Path.GetFileNameWithoutExtension），在一批构造的文件 × 本局构建号上逐个对
  （维护者 #2496 定：面板向服务层看齐）；公开库来源且不符的不列（Mac #2489）：Java 不列的恰好是服务层判不符的。
负对照：主名不止 16 位也比、比构建号分大小写、按 Unicode 折大小写（.NET 不折 ı）、BID= 分大小写、本局构建号不知道当对得上、没有条目也看首行、等号后的空白跳过、
去掉公开库不列、切行用 Java strip、没有指令的段也算、不去 BOM，各自要红在想证的那一项，别处崩了不算。
"""
from pathlib import Path
import os
import random
import shutil
import subprocess
import tempfile
import unittest

ANDROID = Path(__file__).resolve().parents[1]
REPO = ANDROID.parent
JAVA = ANDROID / 'app/src/main/java/com/hrids/android'
CHEATS_CS = REPO / 'services/S2A.Services/Cheats.cs'

JAVA_PROBE = r'''package com.hrids.android;
import java.nio.file.*; import java.util.*;
public final class CheatsProbe {
    public static void main(String[] a) throws Exception {
        StringBuilder out = new StringBuilder();
        if (a[0].equals("parse")) {
            for (String p : Files.readAllLines(Path.of(a[1]))) {
                out.append("== ").append(Path.of(p).getFileName()).append('\n');
                List<Cheats.Section> r;
                try { r = Cheats.parse(Cheats.text(Files.readAllBytes(Path.of(p)))); }
                catch (RuntimeException e) { out.append("<crash ").append(e.getClass().getSimpleName()).append(">\n"); continue; }
                if (r == null) { out.append("null\n"); continue; }
                for (Cheats.Section s : r) out.append(s.name).append('\t').append(s.master ? 1 : 0).append('\n');
            }
        } else {
            for (String line : Files.readAllLines(Path.of(a[1]))) {
                String[] f = line.split("\t", -1);   // 编号<TAB>文件<TAB>本局构建号
                Path p = Path.of(f[1]);
                String name = p.getFileName().toString(), text = Cheats.text(Files.readAllBytes(p)), r;
                try {
                    Cheats.File player = Cheats.view(name, text, "player", f[2]), library = Cheats.view(name, text, "library", f[2]);
                    r = (player.bad ? "bad" : player.versionOk ? "1" : "0") + "\t" + (library == null ? "absent" : "present");
                } catch (RuntimeException e) { r = "<crash " + e.getClass().getSimpleName() + ">\t-"; }
                out.append(f[0]).append('\t').append(r).append('\n');
            }
        }
        System.out.print(out);
    }
}
'''

CS_PROGRAM = r'''using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
internal static class Cheats
{
%s
%s
%s
%s
}
internal static class Program
{
    private static void Main(string[] args)
    {
        var o = new StringBuilder();
        if (args[0] == "parse")
        {
            foreach (string p in File.ReadAllLines(args[1]))
            {
                o.Append("== ").Append(Path.GetFileName(p)).Append('\n');
                var r = Cheats.Parse(Path.GetFileName(p), File.ReadAllText(p));
                if (r == null) { o.Append("null\n"); continue; }
                foreach (var e in r) o.Append(e.Name).Append('\t').Append(e.Master ? 1 : 0).Append('\n');
            }
        }
        else
        {
            // 同 Cheats.cs Load：stem = Path.GetFileNameWithoutExtension；作废的只报「格式不对」；
            //   match = BuildMatches(stem, buildId) && (entries.Count == 0 || HeaderMatches(File.ReadAllText(path), buildId))
            foreach (string line in File.ReadAllLines(args[1]))
            {
                string[] f = line.Split('\t');
                string path = f[1], buildId = f[2];
                var entries = Cheats.Parse(Path.GetFileName(path), File.ReadAllText(path));
                string r = entries == null ? "bad"
                    : Cheats.BuildMatches(Path.GetFileNameWithoutExtension(path), buildId) && (entries.Count == 0 || Cheats.HeaderMatches(File.ReadAllText(path), buildId)) ? "1" : "0";
                o.Append(f[0]).Append('\t').Append(r).Append('\n');
            }
        }
        Console.Out.Write(o.ToString());
    }
}
'''

CSPROJ = '''<Project Sdk="Microsoft.NET.Sdk">
  <PropertyGroup>
    <OutputType>Exe</OutputType>
    <TargetFramework>net10.0</TargetFramework>
    <InvariantGlobalization>true</InvariantGlobalization>
    <Nullable>disable</Nullable>
  </PropertyGroup>
</Project>
'''


def block(source, start):
    """从 start 那一行起，到花括号配平为止的原文（Cheats.cs 里的 Entry / Parse）；字符串、字符、注释里的括号不算。"""
    i = source.index(start)
    k = source.index('{', i)
    depth = 0
    while k < len(source):
        c = source[k]
        if source.startswith('//', k):
            k = source.index('\n', k)
            continue
        if c in '"\'':
            k += 1
            while source[k] != c:
                k += 2 if source[k] == '\\' else 1
        elif c == '{':
            depth += 1
        elif c == '}':
            depth -= 1
            if depth == 0:
                return source[i:k + 1]
        k += 1
    raise AssertionError('unbalanced ' + start)


SPACES = [' ', ' ', '　', '​', '\u0085', ' ', '\x0b', '\x0c', '﻿']


def parse_corpus(root):
    """一批 txt：iOS 单测的写法、各种空白、括号、BOM、CRLF、随机拼的段（固定种子）。"""
    texts = {
        'ios_lf': "[Game US 1.0.5]\n\n[Money Max]\n580F0000 04824468\n580F1000 00000370\n\n{Master}\n04000000 00000010 00000001\n[Job Points]\n780F0000 00000088\n",
        'outside': "04000000 00000010 00000001\n[a]\n1\n",
        'empty_names': "[]\n1\n{}\n2\n[ \t]\n3\n",
        'bad_open': "[坏\n04000000 00000010 00000001\n",
        'bad_pair': "[a}\n1\n",
        'bad_later': "[a]\n1\n[b\n",
        'title_only': "[只有标题]\n\n",
        'folders': "[Character]\n20000000\n[Inf HP]\n04000000 00000010 00000001\n[Damage end]\n20000001\n{m}\n20000000\n",
        'bom': "﻿[Money]\n04000000 00000010 00000001\n",
        'bom_twice': "﻿﻿[Money]\n1\n",
        'cr_only': "[a]\r1\r[b]\r2\r",
        'unicode_name': "[无限血量 ♥]\n1\n[日本語]\n2\n",
        'brackets_inside': "[a [b] c]\n1\n{x}y}\n2\n",
        'lone': "[\n1\n",
        'single_char': "[\n",
    }
    for i, sp in enumerate(SPACES):
        texts['space%02d' % i] = f"{sp}[ {sp}name{sp} ]{sp}\n{sp}04000000 00000010 00000001{sp}\n"
    rng = random.Random(528)
    parts = ['[a]', '[b c]', '{m}', '[]', '{}', '04000000 00000010 00000001', '20000000', '20000001', '', ' ', '\t', '[x', 'x]', ' [n] ', '　']
    for i in range(120):
        texts['random%03d' % i] = rng.choice(['\n', '\r\n']).join(rng.choice(parts) for _ in range(rng.randint(0, 9)))
    paths = []
    for name, text in sorted(texts.items()):
        p = root / (name + '.txt')
        p.write_bytes(text.encode('utf-8'))
        paths.append(p)
    return paths


HEADS = ['', '[cheatsdb BID=0123456789ABCDEF]', '[x BID=fedcba9876543210ffff]', 'bid=0123456789abcdef', 'bid=fedcba9876543210',
         'BID= FEDCBA9876543210', 'BID =FEDCBA9876543210', 'BID=FEDCBA987654321', 'x BID=zz BID=FEDCBA9876543210',
         'B\u0131D=FEDCBA9876543210', 'B\u0130D=FEDCBA9876543210', '\uff22ID=FEDCBA9876543210', 'BID=\uff10123456789ABCDEF', 'Bid=0123456789ABCDEF\r']
BODIES = {'entries': '[x]\n04000000 00000010 00000001\n', 'none': '[只有标题]\n', 'bad': '[x\n1\n'}
NAMES = ['0123456789ABCDEF.txt', '0123456789abcdef.txt', 'FEDCBA9876543210.txt', '0123456789ABCDEF.cheatsdb.txt', '0123456789ABCDEG.txt', 'my cheats.txt']
BUILDS = {'lower': '0123456789abcdef0011223344556677', 'upper16': '0123456789ABCDEF', 'other': 'fedcba9876543210aa', 'empty': '', 'short': '0123'}


def version_corpus(root):
    """文件（首行 × 正文 × 文件名）× 本局构建号：每行「编号<TAB>文件<TAB>本局构建号」，编号 = h<首行>/<正文>/<文件名>@<构建号>。"""
    lines = []
    for hi, head in enumerate(HEADS):
        for body, text in BODIES.items():
            d = root / ('h%02d' % hi) / body
            d.mkdir(parents=True)
            for name in NAMES:
                (d / name).write_bytes(((head + '\n' if head else '') + text).encode('utf-8'))
                for bk, bid in BUILDS.items():
                    lines.append('h%02d/%s/%s@%s\t%s\t%s' % (hi, body, name, bk, d / name, bid))
    return lines


class CheatsReferenceTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = Path(tempfile.mkdtemp(prefix='s2a-cheats-ref-'))
        corpus = cls.tmp / 'parse'
        corpus.mkdir()
        cls.parse_list = cls.tmp / 'parse.list'
        cls.parse_list.write_text('\n'.join(str(p) for p in parse_corpus(corpus)) + '\n', encoding='utf-8')
        version = cls.tmp / 'version'
        version.mkdir()
        cls.version_lines = version_corpus(version)
        cls.version_list = cls.tmp / 'version.list'
        cls.version_list.write_text('\n'.join(cls.version_lines) + '\n', encoding='utf-8')
        cls.csharp_parse = cls.csharp('parse', cls.parse_list)
        cls.csharp_version = dict(l.split('\t') for l in cls.csharp('version', cls.version_list))

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    @classmethod
    def csharp(cls, mode, path):
        """服务层原文编成的小程序（第一次调用时编）跑一遍。"""
        if not hasattr(cls, 'dll'):
            dotnet = os.environ.get('DOTNET') or shutil.which('dotnet')
            if not dotnet:
                raise AssertionError('dotnet not found: the reference is the services Cheats.cs itself')
            src = CHEATS_CS.read_text(encoding='utf-8')
            proj = cls.tmp / 'cs'
            proj.mkdir()
            parts = (block(src, 'public struct Entry'), block(src, 'public static List<Entry> Parse('),
                     block(src, 'public static bool BuildMatches('), block(src, 'public static bool HeaderMatches('))
            (proj / 'Program.cs').write_text(CS_PROGRAM % parts, encoding='utf-8')
            (proj / 'Probe.csproj').write_text(CSPROJ, encoding='utf-8')
            (proj / 'nuget.config').write_text('<configuration><packageSources><clear /></packageSources></configuration>\n', encoding='utf-8')
            cls.env = dict(os.environ, DOTNET_CLI_TELEMETRY_OPTOUT='1', DOTNET_NOLOGO='1', DOTNET_CLI_WORKLOAD_UPDATE_NOTIFY_DISABLE='1')
            subprocess.run([dotnet, 'build', str(proj / 'Probe.csproj'), '--configfile', str(proj / 'nuget.config'), '--disable-build-servers',
                            '-p:NuGetAudit=false', '--artifacts-path', str(proj / 'art'), '--verbosity', 'quiet'], check=True, env=cls.env)
            cls.dotnet, cls.dll = dotnet, proj / 'art/bin/Probe/debug/Probe.dll'
        run = subprocess.run([cls.dotnet, str(cls.dll), mode, str(path)], check=True, capture_output=True, env=cls.env)
        return run.stdout.decode('utf-8').splitlines()

    def java(self, source, *args):
        with tempfile.TemporaryDirectory() as t:
            tmp = Path(t)
            pkg = tmp / 'src/com/hrids/android'
            pkg.mkdir(parents=True)
            (pkg / 'Cheats.java').write_text(source, encoding='utf-8')
            shutil.copy(JAVA / 'Json.java', pkg / 'Json.java')
            shutil.copy(JAVA / 'Streams.java', pkg / 'Streams.java')
            (tmp / 'src/android/os').mkdir(parents=True)
            shutil.copy(ANDROID / 'tests/stubs/android/os/Build.java', tmp / 'src/android/os/Build.java')
            (pkg / 'CheatsProbe.java').write_text(JAVA_PROBE, encoding='utf-8')
            subprocess.run(['javac', '-encoding', 'UTF-8', '-d', str(tmp / 'out')] + [str(p) for p in (tmp / 'src').rglob('*.java')], check=True)
            run = subprocess.run(['java', '-Dfile.encoding=UTF-8', '-Dstdout.encoding=UTF-8', '-cp', str(tmp / 'out'), 'com.hrids.android.CheatsProbe'] + [str(a) for a in args],
                                 capture_output=True)
            if run.returncode != 0:
                return ['<probe exited %d>' % run.returncode]
            return run.stdout.decode('utf-8').splitlines()

    @staticmethod
    def diff(java, ref, label):
        """按「== 名字」分块逐块比，回对不上的块（块名: Java … / 参照 …）。"""
        def blocks(lines):
            out, cur = {}, None
            for l in lines:
                if l.startswith('== '):
                    cur = l[3:]
                    out[cur] = []
                elif cur is not None:
                    out[cur].append(l)
            return out
        j, r = blocks(java), blocks(ref)
        if not j:
            return ['%s probe: %s' % (label, java[:1])]
        return ['%s: Java %s, %s %s' % (k, j.get(k), label, r.get(k)) for k in sorted(set(j) | set(r)) if j.get(k) != r.get(k)]

    def parse_mismatches(self, source):
        return self.diff(self.java(source, 'parse', self.parse_list), self.csharp_parse, 'Cheats.Parse')

    def version_mismatches(self, source):
        """逐个比：Java 的「玩家导入时对不对得上」= 服务层的 match；公开库来源时 Java 不列的恰好是服务层判不符的。"""
        java = self.java(source, 'version', self.version_list)
        if len(java) != len(self.version_lines):
            return ['version probe: %s' % java[:1]]
        bad = []
        for line in java:
            key, player, library = line.split('\t')
            want = self.csharp_version[key]
            if player != want or (want != 'bad' and (library == 'absent') != (want == '0')):
                bad.append('%s: Java %s library %s, Cheats.cs %s' % (key, player, library, want))
        return bad

    def test_parse_matches_services(self):
        self.assertEqual(self.parse_mismatches(JAVA.joinpath('Cheats.java').read_text(encoding='utf-8')), [])
        print('Cheats.parse = Cheats.cs Parse: %d files' % sum(1 for l in self.csharp_parse if l.startswith('== ')))

    def test_version_matches_services(self):
        self.assertEqual(self.version_mismatches(JAVA.joinpath('Cheats.java').read_text(encoding='utf-8')), [])
        values = list(self.csharp_version.values())
        print('Cheats version = Cheats.cs BuildMatches && HeaderMatches: %d files x builds (match %d, mismatch %d, bad %d); library mismatches not listed'
              % (len(values), values.count('1'), values.count('0'), values.count('bad')))

    def test_negative_controls(self):
        source = JAVA.joinpath('Cheats.java').read_text(encoding='utf-8')
        print('【负对照开始】', flush=True)   # 变异按设计对不上的输出不进门禁红步摘要（tools/test_wired_lint.py 负对照标记）
        self.addCleanup(lambda: print('【负对照结束】', flush=True))
        for check, old, new, want in [
            # 主名比 16 位长也比（服务层只比正好 16 位的）：带库简名的文件被判成不符
            (self.version_mismatches, '        if (stem.length() != 16) return true;\n', '        if (stem.length() < 16) return true;\n',
             lambda m: '/0123456789ABCDEF.cheatsdb.txt@other: Java 0' in m and m.endswith('Cheats.cs 1')),
            # 比构建号分大小写：小写的本局构建号把大写文件名判成不符
            (self.version_mismatches, '        return asciiUpper(a) == asciiUpper(b);', '        return a == b;',
             lambda m: '/entries/0123456789ABCDEF.txt@lower: Java 0' in m and m.endswith('Cheats.cs 1')),
            # BID= 分大小写：首行 bid= 小写写着别的版本，服务层判不符
            (self.version_mismatches, "sameIgnoringCase(head.charAt(i), 'B') && sameIgnoringCase(head.charAt(i + 1), 'I') && sameIgnoringCase(head.charAt(i + 2), 'D')",
             "head.charAt(i) == 'B' && head.charAt(i + 1) == 'I' && head.charAt(i + 2) == 'D'",
             lambda m: m.startswith('h%02d/entries/my cheats.txt@lower: Java 1' % HEADS.index('bid=fedcba9876543210')) and m.endswith('Cheats.cs 0')),
            # 用 Unicode 大写折（Java toUpperCase 把 ı 折成 I，.NET OrdinalIgnoreCase 不折）：首行 BıD= 被当成 BID=
            (self.version_mismatches, '        return asciiUpper(a) == asciiUpper(b);', '        return a == b || Character.toUpperCase(a) == Character.toUpperCase(b);',
             lambda m: m.startswith('h%02d/entries/0123456789ABCDEF.txt@lower: Java 0' % HEADS.index('B\u0131D=FEDCBA9876543210')) and m.endswith('Cheats.cs 1')),
            # 本局构建号不知道当对得上（服务层判不符）
            (self.version_mismatches, 'return buildId != null && !buildId.isEmpty() && startsWithIgnoringCase(buildId, stem);',
             'return buildId == null || buildId.isEmpty() || startsWithIgnoringCase(buildId, stem);',
             lambda m: '/entries/0123456789ABCDEF.txt@empty: Java 1' in m and m.endswith('Cheats.cs 0')),
            # 没有条目也看首行（服务层不看）
            (self.version_mismatches, '(parsed.isEmpty() || headerMatches(text, buildId))', 'headerMatches(text, buildId)',
             lambda m: m.startswith('h%02d/none/my cheats.txt@lower: Java 0' % HEADS.index('[x BID=fedcba9876543210ffff]')) and m.endswith('Cheats.cs 1')),
            # 等号后的空白跳过（服务层：等号后不许空白）
            (self.version_mismatches, '        String bid = head.substring(i + 4, j);', '        String bid = head.substring(i + 4).trim().replaceAll("[^0-9A-Fa-f].*$", "");',
             lambda m: m.startswith('h%02d/entries/my cheats.txt@lower: Java 0' % HEADS.index('BID= FEDCBA9876543210')) and m.endswith('Cheats.cs 1')),
            # 公开库来源、版本不符也列（Mac #2489 前的面板）
            (self.version_mismatches, '        if (!ok && "library".equals(from)) return null;\n', '',
             lambda m: 'library present' in m and m.endswith('Cheats.cs 0')),
            # 切行用 Java strip（不认不换行空格；SPACES[0] 是不换行空格）
            (self.parse_mismatches, '            String l = trim(raw);', '            String l = raw.strip();',
             lambda m: m.startswith("space00.txt: Java ['未命名")),
            # 没有指令的段也算
            (self.parse_mismatches, '        if (lines <= 0) return;\n', '',
             lambda m: m.startswith('title_only.txt: Java [') and 'Cheats.Parse []' in m),
            # 不去 BOM（服务层 File.ReadAllText 去）：第一段名字丢了
            (self.parse_mismatches, '        return t.startsWith("\\uFEFF") ? t.substring(1) : t;', '        return t;',
             lambda m: m.startswith("bom.txt: Java ['未命名") and "'Money" in m),
        ]:
            with self.subTest(mutant=new or old.strip()):
                self.assertEqual(source.count(old), 1, old)
                bad = check(source.replace(old, new))
                hit = [b for b in bad if want(b)]
                self.assertTrue(hit, '%s: not red at the intended item; mismatches: %s' % (new or old.strip(), bad[:3]))
                print('  %s → %s' % ((new or old).strip()[:60], hit[0][:180]), flush=True)


if __name__ == '__main__':
    unittest.main()
