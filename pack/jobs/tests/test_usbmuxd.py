"""随包 usbmuxd 的选路与提示（pack/jobs/usbmuxd.py）：不碰真设备，只测纯逻辑。"""
import os
import socket
import sys
import tempfile
import types
import unittest
import unittest.mock as um
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import usbmuxd


class UsbmuxdTest(unittest.TestCase):
    def test_bundled_only_when_binary_exists(self):
        with tempfile.TemporaryDirectory() as t:
            self.assertIsNone(usbmuxd.bundled(None))
            self.assertIsNone(usbmuxd.bundled(t))
            d = Path(t) / "ThirdParty/usbmuxd"
            (d / "bin").mkdir(parents=True)
            (d / "bin/usbmuxd").write_bytes(b"")
            self.assertEqual(usbmuxd.bundled(t), d)

    def test_ensure_is_noop_off_linux(self):
        c = types.SimpleNamespace(r={}, private="/nonexistent", logs="/nonexistent")
        with um.patch.object(sys, "platform", "win32"):
            self.assertIsNone(usbmuxd.ensure(c))   # Windows 有自己的设备服务，不能去连 /var/run/usbmuxd

    def test_alive_checks_unix_socket(self):
        with tempfile.TemporaryDirectory() as t:
            path = str(Path(t) / "s.sock")
            srv = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            srv.bind(path)
            srv.listen(1)
            try:
                self.assertTrue(usbmuxd._alive(path))
            finally:
                srv.close()
            self.assertFalse(usbmuxd._alive(path))

    def test_manual_command_quotes_rule_path(self):
        with tempfile.TemporaryDirectory() as t:
            d = Path(t) / "ThirdParty/usbmuxd"
            (d / "bin").mkdir(parents=True)
            (d / "bin/usbmuxd").write_bytes(b"")
            (d / usbmuxd.RULE_NAME).write_text("")
            c = types.SimpleNamespace(r={"resources": t}, private=t, logs=t)
            cmd = usbmuxd.manual_command(c)
            stable = Path(t) / "usbmuxd" / usbmuxd.RULE_NAME   # 用户目录的稳定副本（root 读得到），不是随包目录（AppImage 的 FUSE 挂载 root 进不去）
            self.assertIn(f"'{stable}'", cmd)
            self.assertNotIn(str(d / usbmuxd.RULE_NAME), cmd)
            self.assertTrue(stable.is_file())
            self.assertIn("/etc/udev/rules.d/" + usbmuxd.RULE_NAME, cmd)
            self.assertTrue(cmd.startswith("sudo install"))

    def test_stable_copy_without_rule_file(self):
        with tempfile.TemporaryDirectory() as t:
            d = Path(t) / "ThirdParty/usbmuxd"
            (d / "bin").mkdir(parents=True)
            (d / "bin/usbmuxd").write_bytes(b"x")
            c = types.SimpleNamespace(r={"resources": t}, private=t, logs=t)
            dst = usbmuxd._stable(c, d)   # 随包件没带规则文件：照样落稳定副本，不抛 FileNotFoundError
            self.assertTrue((dst / "bin/usbmuxd").is_file())
            self.assertFalse((dst / usbmuxd.RULE_NAME).exists())
            self.assertIsNone(usbmuxd.manual_command(c))

    def test_rule_install_without_pkexec_is_false(self):
        with tempfile.TemporaryDirectory() as t:
            d = Path(t) / "ThirdParty/usbmuxd"
            (d / "bin").mkdir(parents=True)
            (d / "bin/usbmuxd").write_bytes(b"")
            (d / usbmuxd.RULE_NAME).write_text("")
            c = types.SimpleNamespace(r={"resources": t}, private=t, logs=t)
            with um.patch.object(usbmuxd.shutil, "which", return_value=None):
                self.assertFalse(usbmuxd.rule_install(c))


if __name__ == "__main__":
    unittest.main()
