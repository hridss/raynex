#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
"""游戏语言（GameLanguages.java，按款选）逐个对参照，参照都不是被测的 Java：
- 起局交给宿主的两样：18 种语言逐个跑真 GameLanguages.launch，环境变量里的枚举名必须等于标签经服务层 SystemLocale.Map
  （services/S2A.Services/SystemLocale.cs 原文编成的 C# 小程序）映射出的那种；跟随系统两样都不设（维护方 #528 第 1、2 条）；
- fromTag（算「跟随系统」时宿主用哪种）与 SystemLocale.Map 在一批标签上逐个对（大小写、_ / -、结尾空段、地区变体）；
- control.nacp 支持位：GameLanguages.supported 与 pack/jobs/community.py nacp_languages（原文取出来跑）在一批构造的文件上逐个对。
负对照：标签写错一种、环境变量写成标签、跟随系统也设、fromTag 漏一条地区规则、split 丢结尾空段、不认合成件，
各自必须红在想证的那一处（列出对不上的那一项），别处崩了不算。
"""
from pathlib import Path
import ast
import os
import random
import shutil
import subprocess
import tempfile
import unittest

ANDROID = Path(__file__).resolve().parents[1]
REPO = ANDROID.parent
JAVA = ANDROID / 'app/src/main/java/com/hrids/android/GameLanguages.java'
LOCALE = REPO / 'services/S2A.Services/SystemLocale.cs'
ENUMS = REPO / 'compat/tree/src/Ryujinx.HLE/HOS/SystemState'
COMMUNITY = REPO / 'pack/jobs/community.py'

JAVA_PROBE = r'''package com.hrids.android;
import java.nio.file.*; import java.util.*;
public final class GameLanguageProbe {
    public static void main(String[] a) throws Exception {
        StringBuilder out = new StringBuilder();
        if (a[0].equals("launch")) {
            for (String v : GameLanguages.VALUES) {
                Map<String, String> env = new TreeMap<>();
                String tag = GameLanguages.launch(v, env::put);
                out.append(v).append('\t').append(env.isEmpty() ? "-" : env.toString()).append('\t').append(tag == null ? "-" : tag).append('\n');
            }
        } else if (a[0].equals("tags")) {
            for (String t : Files.readAllLines(Path.of(a[1]))) {   // 逐个接住：一个标签崩了只记在那一行，别的照比
                String m;
                try { m = GameLanguages.fromTag(t); if (m == null) m = "-"; } catch (RuntimeException e) { m = "<crash " + e.getClass().getSimpleName() + ">"; }
                out.append(m).append('\n');
            }
        } else {
            for (Path p : Files.newDirectoryStream(Path.of(a[1]), "*.nacp")) {
                out.append(p.getFileName()).append('\t').append(String.join(",", GameLanguages.supported(Files.readAllBytes(p)))).append('\n');
            }
        }
        System.out.print(out);
    }
}
'''

CS_PROBE = r'''using S2A.Services;
using System;
using System.IO;
internal static class Program
{
    private static void Main(string[] args)
    {
        foreach (string tag in File.ReadAllLines(args[0])) Console.WriteLine(SystemLocale.Map(tag)?.ToString() ?? "-");
    }
}
'''

CSPROJ = '''<Project Sdk="Microsoft.NET.Sdk">
  <PropertyGroup>
    <OutputType>Exe</OutputType>
    <TargetFramework>net10.0</TargetFramework>
    <InvariantGlobalization>true</InvariantGlobalization>
    <EnableDefaultCompileItems>false</EnableDefaultCompileItems>
  </PropertyGroup>
  <ItemGroup>
    <Compile Include="Program.cs" />
    <Compile Include="{locale}" />
    <Compile Include="{enums}/SystemLanguage.cs" />
    <Compile Include="{enums}/TitleLanguage.cs" />
  </ItemGroup>
</Project>
'''


def tag_corpus():
    langs = ['zh', 'ja', 'ko', 'en', 'fr', 'es', 'pt', 'de', 'it', 'nl', 'ru', 'pl', 'th', 'xx', 'yue', 'ZH', 'En']
    subs = ['', 'Hans', 'Hant', 'CN', 'TW', 'HK', 'MO', 'SG', 'GB', 'AU', 'NZ', 'IE', 'IN', 'ZA', 'US', 'CA', 'ES', 'MX', '419', 'BR', 'PT',
            'Hans-HK', 'Hant-CN', 'Latn-GB', 'u-ca-chinese', 'es', 'br', 'hant']
    out = []
    for lang in langs:
        for sub in subs:
            for sep in ('-', '_'):
                out.append(lang + (sep + sub.replace('-', sep) if sub else ''))
    out += ['', '-', 'es-', 'es--', '-es', 'zh--hk', 'zh-', 'en-', 'pt-', 'fr-ca-', 'ES', 'es-ES-x', 'zh-yue-HK', 'en-gb-oed']
    return out


def nacp_corpus(root):
    rng = random.Random(528)
    flags = [0, 1, 0x3ffff, 0xffffffff, 0xfffc0000] + [1 << b for b in range(32)] + [rng.getrandbits(32) for _ in range(40)]
    files = {}   # 文件名 → (长度, 标志, 合成件)
    for length in (0, 0x302F, 0x3030, 0x3060, 0x3061, 0x4000):
        for flag in flags:
            for synth in (False, True):
                b = bytearray(length)
                for i in range(4):
                    if 0x302C + i < length:
                        b[0x302C + i] = flag >> (8 * i) & 0xff
                if synth and length > 0x3060:
                    b[0x3060] = ord('?')
                name = '%04d.nacp' % len(files)
                (root / name).write_bytes(bytes(b))
                files[name] = (length, flag, synth)
    return files


def community_nacp_languages():
    """community.py 的 NACP_LANGUAGES / nacp_languages 原文（模块本身要出包环境，只取这两段跑）"""
    tree = ast.parse(COMMUNITY.read_text(encoding='utf-8'))
    keep = [node for node in tree.body if (isinstance(node, ast.Assign) and any(getattr(t, 'id', '') == 'NACP_LANGUAGES' for t in node.targets))
            or (isinstance(node, ast.FunctionDef) and node.name == 'nacp_languages')]
    assert len(keep) == 2, 'community.py: NACP_LANGUAGES and nacp_languages expected'
    scope = {}
    exec(compile(ast.Module(body=keep, type_ignores=[]), str(COMMUNITY), 'exec'), scope)
    return scope['nacp_languages']


class GameLanguageReferenceTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = Path(tempfile.mkdtemp(prefix='s2a-game-language-'))
        cls.tags = cls.tmp / 'tags.txt'
        cls.tags.write_text('\n'.join(tag_corpus()) + '\n', encoding='utf-8')
        cls.nacp = cls.tmp / 'nacp'
        cls.nacp.mkdir()
        cls.nacp_files = nacp_corpus(cls.nacp)
        cls.nacp_count = len(cls.nacp_files)
        cls.csharp = staticmethod(cls.map_csharp())

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    @classmethod
    def map_csharp(cls):
        """服务层 SystemLocale.Map 原文编成的小程序对整批标签的读数（加上 18 种语言的标签，另跑一次）"""
        dotnet = os.environ.get('DOTNET') or shutil.which('dotnet')
        if not dotnet:
            raise AssertionError('dotnet not found: the reference is the services SystemLocale.Map itself')
        proj = cls.tmp / 'cs'
        proj.mkdir()
        (proj / 'Program.cs').write_text(CS_PROBE, encoding='utf-8')
        (proj / 'Probe.csproj').write_text(CSPROJ.format(locale=LOCALE, enums=ENUMS), encoding='utf-8')
        (proj / 'nuget.config').write_text('<configuration><packageSources><clear /></packageSources></configuration>\n', encoding='utf-8')
        env = dict(os.environ, DOTNET_CLI_TELEMETRY_OPTOUT='1', DOTNET_NOLOGO='1', DOTNET_CLI_WORKLOAD_UPDATE_NOTIFY_DISABLE='1')
        subprocess.run([dotnet, 'build', str(proj / 'Probe.csproj'), '--configfile', str(proj / 'nuget.config'), '--disable-build-servers',
                        '-p:NuGetAudit=false', '--artifacts-path', str(proj / 'art'), '--verbosity', 'quiet'], check=True, env=env)
        dll = proj / 'art/bin/Probe/debug/Probe.dll'
        cls.dotnet, cls.dll, cls.env = dotnet, dll, env
        return lambda path: subprocess.run([dotnet, str(dll), str(path)], check=True, capture_output=True, text=True, env=env).stdout.splitlines()

    def java(self, source, *args):
        with tempfile.TemporaryDirectory() as t:
            tmp = Path(t)
            pkg = tmp / 'src/com/hrids/android'
            pkg.mkdir(parents=True)
            (pkg / 'GameLanguages.java').write_text(source, encoding='utf-8')
            (pkg / 'GameLanguageProbe.java').write_text(JAVA_PROBE, encoding='utf-8')
            subprocess.run(['javac', '-encoding', 'UTF-8', '-d', str(tmp / 'out'), str(pkg / 'GameLanguages.java'), str(pkg / 'GameLanguageProbe.java')], check=True)
            run = subprocess.run(['java', '-cp', str(tmp / 'out'), 'com.hrids.android.GameLanguageProbe'] + [str(a) for a in args],
                                 capture_output=True, text=True)
            if run.returncode != 0:   # 崩了也算对不上（比对时整张表不等）
                return ['<probe exited %d: %s>' % (run.returncode, run.stderr.strip().splitlines()[-1] if run.stderr.strip() else '')]
            return run.stdout.splitlines()

    # ---- 三张表的比对（负对照复用同一套） ----
    def launch_mismatches(self, source):
        rows = [line.split('\t') for line in self.java(source, 'launch')]
        if len(rows) != 19 or any(len(r) != 3 for r in rows):
            return ['launch probe: %s' % rows[:2]]
        bad = []
        if rows[0] != ['system', '-', '-']:
            bad.append('follow system must set neither: %s' % rows[0])
        chosen = rows[1:]
        tags = self.tmp / 'chosen-tags.txt'
        tags.write_text(''.join(r[2] + '\n' for r in chosen), encoding='utf-8')
        mapped = self.csharp(tags)
        for (value, env, tag), host in zip(chosen, mapped):
            if env != '{S2A_SYSTEM_LANGUAGE=%s}' % value:
                bad.append('%s: environment %s' % (value, env))
            if env != '{S2A_SYSTEM_LANGUAGE=%s}' % host:
                bad.append('%s: environment %s but SystemLocale.Map(%s) = %s' % (value, env, tag, host))
        if len(chosen) != 18 or len(mapped) != 18:
            bad.append('18 languages expected: %d / %d' % (len(chosen), len(mapped)))
        return bad

    def tag_mismatches(self, source):
        tags = self.tags.read_text(encoding='utf-8').split('\n')[:-1]
        java, host = self.java(source, 'tags', self.tags), self.csharp(self.tags)
        self.assertEqual(len(host), len(tags))
        if len(java) != len(tags):
            return ['tags probe: %s' % java[:1]]
        return ['%r: Java %s, SystemLocale.Map %s' % (t, j, h) for t, j, h in zip(tags, java, host) if j != h]

    def nacp_mismatches(self, source):
        ref = community_nacp_languages()
        bad = []
        lines = self.java(source, 'nacp', self.nacp)
        if len(lines) != self.nacp_count:
            return ['nacp probe: %s' % lines[:1]]
        for line in lines:
            name, got = line.split('\t')
            want = ','.join(ref((self.nacp / name).read_bytes()))
            if got != want:
                bad.append('%s: Java %s, community.py %s' % (name, got, want))
        return bad

    def test_launch_matches_system_locale_map(self):
        self.assertEqual(self.launch_mismatches(JAVA.read_text(encoding='utf-8')), [])
        print('GameLanguages.launch: 18 languages, S2A_SYSTEM_LANGUAGE = SystemLocale.Map(tag); follow system sets neither')

    def test_from_tag_matches_system_locale_map(self):
        n = len(tag_corpus())
        self.assertEqual(self.tag_mismatches(JAVA.read_text(encoding='utf-8')), [])
        print('GameLanguages.fromTag = SystemLocale.Map: %d tags' % n)

    def test_supported_matches_community(self):
        self.assertEqual(self.nacp_mismatches(JAVA.read_text(encoding='utf-8')), [])
        print('GameLanguages.supported = community.py nacp_languages: %d control files' % self.nacp_count)

    def test_negative_controls(self):
        source = JAVA.read_text(encoding='utf-8')
        synth = next(name for name, (length, flag, synthesized) in self.nacp_files.items() if length == 0x4000 and flag == 0xffffffff and synthesized)
        synth_all = '%s: Java %s, community.py ' % (synth, ','.join(community_nacp_languages()(b'\0' * 0x302C + b'\xff\xff\xff\xff' + b'\0' * 0x30)))
        print('【负对照开始】', flush=True)   # 变异按设计对不上的输出不进门禁红步摘要（tools/test_wired_lint.py 负对照标记）
        self.addCleanup(lambda: print('【负对照结束】', flush=True))
        for check, old, new, want in [
            # 拉美西语的标签写成 es-ES（映射成西班牙西语）
            (self.launch_mismatches, '"es-419"', '"es-ES"', 'LatinAmericanSpanish: environment {S2A_SYSTEM_LANGUAGE=LatinAmericanSpanish} but SystemLocale.Map(es-ES) = Spanish'),
            # 环境变量写成标签
            (self.launch_mismatches, 'environment.set(ENV, value);', 'environment.set(ENV, tag);', 'SimplifiedChinese: environment {S2A_SYSTEM_LANGUAGE=zh-Hans}'),
            # 跟随系统也设
            (self.launch_mismatches, 'if (tag == null) return null;', 'if (tag == null) { environment.set(ENV, "AmericanEnglish"); return null; }',
             "follow system must set neither: ['system', '{S2A_SYSTEM_LANGUAGE=AmericanEnglish}', '-']"),
            # 漏香港
            (self.tag_mismatches, 'rest.contains("tw") || rest.contains("hk") || rest.contains("mo")', 'rest.contains("tw") || rest.contains("mo")',
             "'zh-HK': Java SimplifiedChinese, SystemLocale.Map TraditionalChinese"),
            # 丢结尾空段：es- 会被当成 es（同 C# Split 的是带 -1 的 split）
            (self.tag_mismatches, '.split("-", -1);', '.split("-");', "'es-': Java Spanish, SystemLocale.Map LatinAmericanSpanish"),
            # 不认合成件：0x3060 是「?」、支持位全开的那份（0x4000 字节、标志 0xffffffff）
            (self.nacp_mismatches, "(nacp.length > 0x3060 && nacp[0x3060] == '?')", 'false', synth_all),
        ]:
            with self.subTest(mutant=new):
                self.assertEqual(source.count(old), 1, old)
                bad = check(source.replace(old, new))
                self.assertIn(want, bad, new)
                print('  %s → %s' % (new, want), flush=True)


if __name__ == '__main__':
    unittest.main()
