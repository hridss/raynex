#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
"""通用 App 的未签名 APK（engine_template.check_universal / apk_assemble.unsigned_copy / apk_sign.sign_file）：
不要 SDK，合成 APK（手写的最小二进制清单、STORED 原生库、DEFLATED dex、META-INF 签名文件、真 v2 签名块）。
判据按发版要求手写：包名 com.hrids.android、没有 assets/game/、没有签名块与签名文件、原生库 16 KB 对齐 / 其余不压缩条目 4 字节对齐、
发版的 sign_file 能直接签；每条带负对照（不去签名、留签名文件、带游戏、别的包名、不重写对齐，同一判据要红）。"""
import os
from pathlib import Path
import struct
import sys
import tempfile
import unittest
import zipfile

ANDROID = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ANDROID / 'tools'))
sys.path.insert(0, str(ANDROID.parent))
import apk_assemble  # noqa: E402
import apk_sign  # noqa: E402
import engine_template  # noqa: E402
from pack.targets.android import package as pkg  # noqa: E402

ANDROID_NS = 'http://schemas.android.com/apk/res/android'
NO_INDEX = 0xffffffff


def manifest(package):
    """最小二进制清单：<manifest package=… android:versionCode=1>（字符串池 UTF-8）"""
    strings = ['package', 'versionCode', ANDROID_NS, 'manifest', package]
    data, offsets = bytearray(), []
    for s in strings:
        b = s.encode('utf-8')
        offsets.append(len(data))
        data += bytes([len(s), len(b)]) + b + b'\0'
    data += b'\0' * (-len(data) % 4)
    start = 28 + 4 * len(strings)
    pool = struct.pack('<HHIIIIII', 0x0001, 28, start + len(data), len(strings), 0, 1 << 8, start, 0) \
        + struct.pack(f'<{len(strings)}I', *offsets) + bytes(data)
    attrs = struct.pack('<IIIHBBI', NO_INDEX, 0, 4, 8, 0, 0x03, 4) + struct.pack('<IIIHBBI', 2, 1, NO_INDEX, 8, 0, 0x10, 1)
    ext = struct.pack('<IIHHHHHH', NO_INDEX, 3, 20, 20, 2, 0, 0, 0)
    element = struct.pack('<HHIII', 0x0102, 16, 16 + len(ext) + len(attrs), 1, NO_INDEX) + ext + attrs
    body = pool + element
    return struct.pack('<HHI', 0x0003, 8, 8 + len(body)) + body


def write_apk(path, package='com.hrids.android', extra=()):
    with zipfile.ZipFile(path, 'w') as z:
        z.writestr(zipfile.ZipInfo('AndroidManifest.xml'), manifest(package), zipfile.ZIP_DEFLATED)
        z.writestr(zipfile.ZipInfo('classes.dex'), b'dex\n035\0' + b'\1' * 3000, zipfile.ZIP_DEFLATED)
        z.writestr(zipfile.ZipInfo('resources.arsc'), b'\2\0\x0c\0' + b'\0' * 101)   # STORED，要 4 字节对齐
        z.writestr(zipfile.ZipInfo('lib/arm64-v8a/libraynex_android.so'), b'\x7fELF' + b'\0' * 5001)   # STORED，要 16 KB 对齐
        for name, data in extra:
            z.writestr(zipfile.ZipInfo(name), data)


def payload_offset(data, info):
    name_len, extra_len = struct.unpack_from('<HH', data, info.header_offset + 26)
    return info.header_offset + 30 + name_len + extra_len


class UniversalApkTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.key = apk_sign.gen_key(1024)   # 测试用小钥（发版钥另由发版机保管）
        cls.cert = apk_sign.make_cert(cls.key)

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        # 同 Gradle 正式构建产物：已签名（构建机本地钥），META-INF 下可有 JAR 签名文件
        self.built = self.tmp / 'app-release.apk'
        write_apk(self.built, extra=[('META-INF/CERT.SF', b'sf'), ('META-INF/CERT.RSA', b'rsa'), ('META-INF/MANIFEST.MF', b'mf')])
        apk_sign.sign_file(self.built, self.key, self.cert)

    def test_unsigned_copy_meets_release_requirements_and_signs(self):
        out = apk_assemble.unsigned_copy(self.built, self.tmp / engine_template.APK_NAME)
        engine_template.check_universal(out)
        data = out.read_bytes()
        eocd = data.rfind(b'PK\x05\x06')
        cd_off = struct.unpack_from('<I', data, eocd + 16)[0]
        self.assertNotEqual(data[cd_off - 16:cd_off], b'APK Sig Block 42')
        with zipfile.ZipFile(out) as z:
            infos = {i.filename: i for i in z.infolist()}
            self.assertEqual(sorted(infos), ['AndroidManifest.xml', 'classes.dex', 'lib/arm64-v8a/libraynex_android.so', 'resources.arsc'])
            self.assertIsNone(z.testzip())
            with zipfile.ZipFile(self.built) as src:
                for name in infos:
                    self.assertEqual(z.read(name), src.read(name), name)
        self.assertEqual(payload_offset(data, infos['lib/arm64-v8a/libraynex_android.so']) % 16384, 0)
        self.assertEqual(payload_offset(data, infos['resources.arsc']) % 4, 0)
        apk_sign.sign_file(out, self.key, self.cert)   # 发版钥签名：只在中央目录前插签名块，原样接受
        with zipfile.ZipFile(out) as z:
            self.assertIsNone(z.testzip())

    def test_negative_controls(self):
        print('【负对照开始】', flush=True)   # 按设计红的反证输出不进门禁红步摘要（tools/test_wired_lint.py 负对照标记）
        self.addCleanup(print, '【负对照结束】', flush=True)
        # 不去签名：Gradle 正式构建原样交出去 → 签名块 / 签名文件判红，sign_file 也拒签
        with self.assertRaisesRegex(ValueError, '签名'):
            engine_template.check_universal(self.built)
        with self.assertRaisesRegex(ValueError, '签过名'):
            apk_sign.sign_file(self.built, self.key, self.cert)
        # 只少了签名块、还留着 META-INF 签名文件
        kept = self.tmp / 'kept.apk'
        write_apk(kept, extra=[('META-INF/CERT.SF', b'sf')])
        with self.assertRaisesRegex(ValueError, '签名文件'):
            engine_template.check_universal(kept)
        # 带了游戏 / 用了每款包名
        game = self.tmp / 'game.apk'
        write_apk(game, extra=[('assets/game/modules/main.patched.bin', b'm')])
        with self.assertRaisesRegex(ValueError, 'assets/game'):
            engine_template.check_universal(game)
        per_game = self.tmp / 'per-game.apk'
        write_apk(per_game, package='com.hrids.game.t0100000000abcdef')
        with self.assertRaisesRegex(ValueError, '包名'):
            engine_template.check_universal(per_game)
        # 不重写对齐：zipfile 直写的包，原生库落点不在 16 KB 上（判据真在量对齐）
        plain = self.tmp / 'plain.apk'
        write_apk(plain)
        data = plain.read_bytes()
        with zipfile.ZipFile(plain) as z:
            self.assertNotEqual(payload_offset(data, z.getinfo('lib/arm64-v8a/libraynex_android.so')) % 16384, 0)

    def test_universal_build_gives_gradle_no_game_dir(self):
        """通用 App 不带游戏：构建环境不给 S2ARM_ANDROID_GAME_DIR，build.gradle 没游戏目录时包名就是 com.hrids.android"""
        env = pkg.build_environment({'PATH': os.defpath, 'HOME': str(self.tmp), 'ANDROID_HOME': '/sdk'})
        self.assertNotIn('S2ARM_ANDROID_GAME_DIR', env)
        gradle = (ANDROID / 'app/build.gradle').read_text(encoding='utf-8')
        self.assertIn("applicationId gameDir ? \"com.hrids.game.t${game.titleId.toLowerCase()}\" : 'com.hrids.android'", gradle)
        source = (ANDROID / 'tools/engine_template.py').read_text(encoding='utf-8')
        self.assertNotIn('android-game', source)
        self.assertIn("':app:assembleRelease'", source)


if __name__ == '__main__':
    unittest.main()
