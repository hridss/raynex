# SPDX-License-Identifier: Apache-2.0
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
XCRUN = ROOT / "tools/darling-metal/xcrun"


def _system_root() -> str:
    """客体里看宿主根目录的前缀，直接读脚本里的 SYSTEM_ROOT（同一份定义，不在用例里另写一遍）"""
    import importlib.machinery, importlib.util
    loader = importlib.machinery.SourceFileLoader("darling_xcrun", str(XCRUN))
    module = importlib.util.module_from_spec(importlib.util.spec_from_loader(loader.name, loader))
    loader.exec_module(module)
    return module.SYSTEM_ROOT


class DarlingShim(unittest.TestCase):
    def test_reports_sdk_version(self):
        result = subprocess.run([str(XCRUN), "-sdk", "iphoneos", "--show-sdk-version"], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0)
        self.assertRegex(result.stdout.strip(), r"^\d+\.\d+$")

    def test_maps_absolute_paths_through_system_root(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / "bin").mkdir()
            (root / "bin/metal").write_text("", encoding="utf-8")
            launcher = root / "bin/darling-run"
            launcher.write_text("#!/usr/bin/env python3\nimport json,sys\nprint(json.dumps(sys.argv[1:]))\n", encoding="utf-8")
            launcher.chmod(0o755)
            (root / "libexec/darling").mkdir(parents=True)
            env = dict(os.environ, S2A_METAL_TOOLCHAIN=str(root), S2A_DARLING_INSTALL=str(root), S2A_DARLING_ROOT=str(root / "libexec/darling"), S2A_DARLING_HOME=str(root / "guest-home"))
            env.pop("S2A_DARLING_PROOT", None)
            result = subprocess.run([str(XCRUN), "-sdk", "iphoneos", "metal", "-c", str(root / "x.metal"), "-o", str(root / "x.air")],
                                    capture_output=True, text=True, env=env)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn(_system_root() + str(root / "x.metal"), result.stdout)
            self.assertIn(_system_root() + str(root / "x.air"), result.stdout)
            self.assertIn(str(root / "bin/metal"), result.stdout)
            self.assertIn("--root", result.stdout)


if __name__ == "__main__":
    unittest.main()
