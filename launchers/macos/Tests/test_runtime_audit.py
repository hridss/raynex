import pathlib, shutil, subprocess, sys, tempfile, unittest
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import runtime_audit


class MinimumMacosTests(unittest.TestCase):
    def test_only_macos_slices_count(self):
        text = "x:\nLoad command 8\n      cmd LC_BUILD_VERSION\n platform IOS\n    minos 18.0\n"
        self.assertEqual(runtime_audit.minimum_macos(text), [])
        self.assertEqual(runtime_audit.minimum_macos(" platform MACOS\n    minos 26.0\n      sdk 26.4\n"), ["26.0"])

    def test_modern_and_legacy_macos_load_commands(self):
        text = """universal (architecture x86_64):
Load command 8
      cmd LC_VERSION_MIN_MACOSX
  cmdsize 16
  version 10.13
      sdk 26.5
universal (architecture arm64):
Load command 9
      cmd LC_BUILD_VERSION
  cmdsize 32
 platform MACOS
    minos 26.0
      sdk 26.5
   ntools 1
     tool LD
  version 1267.0
"""
        self.assertEqual(runtime_audit.minimum_macos(text), ["10.13", "26.0"])
        self.assertEqual(runtime_audit.minimum_macos(text.replace("LC_VERSION_MIN_MACOSX", "LC_VERSION_MIN_IPHONEOS")), ["26.0"])

    def test_version_order_is_numeric(self):
        self.assertGreater(runtime_audit.version_tuple("15.10"), runtime_audit.version_tuple("15.6"))

    @unittest.skipUnless(sys.platform == "darwin" and shutil.which("clang"), "needs Xcode")
    def test_real_binaries(self):
        with tempfile.TemporaryDirectory() as tmp:
            app = pathlib.Path(tmp) / "A.app"; app.mkdir()
            source = pathlib.Path(tmp) / "a.c"; source.write_text("int main(void){return 0;}\n")
            def compile_for(minimum, name):
                subprocess.run(["clang", f"-mmacosx-version-min={minimum}", str(source), "-o", str(app / name)], check=True)
            compile_for("15.0", "ok")
            self.assertEqual(runtime_audit.verify_minimum_macos(app, "15.0"), 1)
            compile_for("26.0", "new")
            with self.assertRaises(RuntimeError) as caught:
                runtime_audit.verify_minimum_macos(app, "15.0")
            self.assertIn("new (macOS 26.0)", str(caught.exception))

            legacy = pathlib.Path(tmp) / "legacy"
            subprocess.run(["vtool", "-set-version-min", "macos", "26.0", "26.0", "-replace",
                            "-output", str(legacy), str(app / "new")], check=True)
            legacy.replace(app / "new")
            with self.assertRaisesRegex(RuntimeError, r"new \(macOS 26\.0\)"):
                runtime_audit.verify_minimum_macos(app, "15.0")

if __name__ == "__main__":
    unittest.main()
