# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
import os
import sys
import tempfile
import unittest
from contextlib import chdir
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from launchers.linux import bundle_runtime_linux as bundle  # noqa: E402


class ZstdLicenseTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.runtime = self.root / "Runtime"
        (self.runtime / "python").mkdir(parents=True)
        (self.runtime / "python/LICENSE.txt").write_text("Python license fixture\n", encoding="utf-8")

    def make_zstd(self, exe, version=bundle.LAYOUT_ZSTD):
        exe.parent.mkdir(parents=True, exist_ok=True)
        exe.write_text(f"#!/bin/sh\necho 'Zstandard CLI v{version}'\n", encoding="utf-8")
        exe.chmod(0o755)

    def assert_license_bundled(self, exe, license_file):
        self.make_zstd(exe)
        expected = b"Zstandard license fixture\n"
        license_file.write_bytes(expected)
        bundle.zstd(self.runtime, exe, {})
        bundle.licenses(self.runtime)
        self.assertEqual((self.runtime / "zstd/LICENSE").read_bytes(), expected)
        self.assertEqual((self.runtime / "licenses/Zstandard-LICENSE.txt").read_bytes(), expected)

    def test_source_root_license(self):
        source = self.root / "source"
        self.assert_license_bundled(source / "programs/zstd", source / "LICENSE")

    def test_same_directory_license(self):
        binary_dir = self.root / "bin"
        self.assert_license_bundled(binary_dir / "zstd", binary_dir / "LICENSE")

    def test_missing_license(self):
        exe = self.root / "source/programs/zstd"
        self.make_zstd(exe)
        with self.assertRaisesRegex(SystemExit, r"缺许可原文.*zstd.*LICENSE"):
            bundle.zstd(self.runtime, exe, {})
            bundle.licenses(self.runtime)

    def setup_zstd_paths(self):
        local = self.root / "zstd"
        path_zstd = self.root / "bin/zstd"
        for exe, version in ((local, "0.0.1"), (path_zstd, bundle.LAYOUT_ZSTD)):
            self.make_zstd(exe, version)
            (exe.parent / "LICENSE").write_text("Zstandard license fixture\n", encoding="utf-8")
        self.enterContext(chdir(self.root))
        self.enterContext(patch.dict(os.environ, {"PATH": str(path_zstd.parent)}))
        return path_zstd

    def test_explicit_relative_zstd_rejects_wrong_version(self):
        self.setup_zstd_paths()
        for i, given in enumerate(("zstd", "./zstd")):
            with self.subTest(given=given):
                runtime = self.root / f"Runtime-{i}"
                runtime.mkdir()
                with self.assertRaisesRegex(SystemExit, r"Zstandard CLI v0\.0\.1"):
                    bundle.zstd(runtime, given, {})
                self.assertFalse((runtime / "zstd").exists())

    def test_no_explicit_zstd_uses_path(self):
        path_zstd = self.setup_zstd_paths()
        bundle.zstd(self.runtime, None, {})
        self.assertEqual((self.runtime / "zstd/zstd").read_bytes(), path_zstd.read_bytes())


class PythonSymlinkTest(unittest.TestCase):
    """拷进 Runtime/python 的软链不许指回出包机：整份搬到别的目录 / 机器后仍要读得到"""

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        self.host = self.tmp / "host"
        (self.host / "share").mkdir(parents=True)
        (self.host / "libhost.so").write_bytes(b"host lib\n")
        (self.host / "share/data.txt").write_bytes(b"host data\n")
        self.src = self.tmp / "py"
        (self.src / "bin").mkdir(parents=True)
        (self.src / "lib").mkdir()
        py = self.src / "bin/python3.12"
        py.write_text('#!/bin/sh\nr=$(cd "$(dirname "$0")/.." && pwd)\n'
                      'printf "prefix %s\\nbad []\\nver 3.12.0\\nsupported True\\n" "$r"\n', encoding="utf-8")
        py.chmod(0o755)
        (self.src / "bin/python3").symlink_to("python3.12")
        (self.src / "lib/libpython3.12.so.1.0").write_bytes(b"libpython\n")
        (self.src / "lib/libpython3.12.so").symlink_to(self.src / "lib/libpython3.12.so.1.0")
        (self.src / "lib/libhost.so").symlink_to(self.host / "libhost.so")
        (self.src / "lib/hostshare").symlink_to(self.host / "share")

    def bundle(self):
        rt = self.tmp / "out/Runtime"
        rt.mkdir(parents=True)
        bundle.python(rt, self.src.resolve(), {})
        return rt / "python"

    def test_links_survive_move(self):
        self.bundle()
        moved = self.tmp / "moved"
        (self.tmp / "out").rename(moved)
        for p in (self.src, self.host):
            for f in sorted(p.rglob("*"), reverse=True):
                f.unlink() if f.is_symlink() or f.is_file() else f.rmdir()
        py = moved / "Runtime/python"
        self.assertEqual((py / "lib/libhost.so").read_bytes(), b"host lib\n")
        self.assertEqual((py / "lib/hostshare/data.txt").read_bytes(), b"host data\n")
        self.assertEqual((py / "lib/libpython3.12.so").read_bytes(), b"libpython\n")
        self.assertTrue((py / "bin/python3").is_file())

    def test_external_links_dereferenced(self):
        py = self.bundle()
        self.assertFalse((py / "lib/libhost.so").is_symlink())
        self.assertFalse((py / "lib/hostshare").is_symlink())
        self.assertTrue((py / "lib/hostshare").is_dir())

    def test_internal_links_kept_relative(self):
        py = self.bundle()
        self.assertEqual(os.readlink(py / "bin/python3"), "python3.12")
        self.assertEqual(os.readlink(py / "lib/libpython3.12.so"), "libpython3.12.so.1.0")

    def test_dangling_external_link(self):
        (self.src / "lib/gone.so").symlink_to(self.host / "gone.so")
        with self.assertRaisesRegex(SystemExit, r"根外.*gone\.so"):
            self.bundle()


if __name__ == "__main__":
    unittest.main()
