# SPDX-License-Identifier: Apache-2.0
import os
from pathlib import Path
import stat
import subprocess
import sys
import tempfile
import unittest
import unittest.mock

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "pack"))
from metal import toolchain


class ToolchainLayout(unittest.TestCase):
    def test_normalizes_an_existing_toolchain(self):
        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary) / "Metal.xctoolchain/usr/metal/32023"
            (source / "bin").mkdir(parents=True)
            (source / "lib/clang/32023/include").mkdir(parents=True)
            (source / "lib/clang/32023/lib/darwin").mkdir(parents=True)
            (source / "bin/metal").write_bytes(b"metal")
            (source / "bin/air-lld").write_bytes(b"air")
            (source / "lib/clang/32023/include/metal_stdlib").write_text("", encoding="utf-8")
            (source / "lib/clang/32023/lib/darwin/libmetal_rt_osx.a").write_bytes(b"rt")
            (source / "lib/clang/32023/lib/darwin/libmetal_rt_ios.a").write_bytes(b"rt-ios")
            destination = Path(temporary) / "out"
            root = toolchain.install_from_directory(Path(temporary) / "Metal.xctoolchain", destination)
            self.assertTrue((root / "bin/metal").is_file())
            self.assertTrue((root / "bin/metallib").is_symlink())
            self.assertTrue((root / "lib/clang/32023/include/metal_stdlib").is_file())
            # iOS 目标要 libmetal_rt_ios.a：_extract_minimal 必须整份 clang 资源，不能只挑 osx
            self.assertTrue((root / "lib/clang/32023/lib/darwin/libmetal_rt_ios.a").is_file())

    def test_install_has_no_licence_gate(self):
        """不弹许可、不拦截：install() 直接往下走，第一道停在真缺的解密工具 ipsw 上（期望手写：PATH 与 S2A_IPSW 都没有 ipsw）"""
        with tempfile.TemporaryDirectory() as temporary:
            env = {k: v for k, v in os.environ.items() if k != "S2A_IPSW"}
            env["PATH"] = temporary
            with unittest.mock.patch.dict(os.environ, env, clear=True):
                with self.assertRaises(toolchain.ToolchainError) as caught:
                    toolchain.install(Path(temporary) / "out")
            self.assertIn("ipsw", str(caught.exception))


def _jwt(payload: dict) -> str:
    """照 Pallas 回包形状拼一个 JWT：头.载荷.签名（签名不校验，取钥只读载荷）"""
    import base64, json
    enc = lambda d: base64.urlsafe_b64encode(json.dumps(d).encode()).decode().rstrip("=")
    return enc({"alg": "ES256"}) + "." + enc(payload) + ".c2ln"


class CatalogKey(unittest.TestCase):
    """目录条目样本取自 gdmf.apple.com/v2/assets 真实回包的字段结构；钥值是假值"""
    FAKE_KEY = "ZmFrZS1rZXktZm9yLXVuaXQtdGVzdHMtb25seS0xMjM="
    NAME = "637B0E26-E00A-488B-BA3B-CB50A8ECFD74.aar"
    # 84f1cec3… 的 base64，即 toolchain.SHA256 手算转码
    SHA_B64 = "hPHOw5hIeClHdzSeeU97/wQH5QGnKL1gDchgX6Nqv28="

    def entry(self, build="17B54", name=NAME, key=FAKE_KEY, sha=SHA_B64):
        return {"Build": build, "AssetType": "com.apple.MobileAsset.MetalToolchain",
                "__RelativePath": f"com_apple_MobileAsset_MetalToolchain/{name}",
                "_Measurement-SHA256": sha, "ArchiveDecryptionKey": key,
                "__BaseURL": "https://updates.cdn-apple.com/2025/mobileassets/022-20354/x/"}

    def test_picks_the_pinned_entry(self):
        other = self.entry(build="27B47", name="0FA81854-B432-47C5-9913-0A496FDCAC4B.aar",
                           key="b3RoZXI=", sha="AAAA")
        reply = _jwt({"Assets": [other, self.entry()], "AssetAudience": "x"})
        self.assertEqual(toolchain.key_from_catalog(reply), self.FAKE_KEY)

    def test_rejects_entry_whose_sha_differs(self):
        reply = _jwt({"Assets": [self.entry(sha="AAAA")]})
        with self.assertRaises(toolchain.ToolchainError) as caught:
            toolchain.key_from_catalog(reply)
        self.assertIn("SHA-256", str(caught.exception))

    def test_reports_catalog_error_status(self):
        reply = _jwt({"Status": "404 Not Found", "Message": "Nominated asset not found"})
        with self.assertRaises(toolchain.ToolchainError) as caught:
            toolchain.key_from_catalog(reply)
        self.assertIn("404 Not Found", str(caught.exception))

    def test_pinned_apple_root_is_the_published_one(self):
        """目录站点 TLS 链挂在 Apple Root CA 下，Linux 的公共证书包里没有它；内嵌那张的指纹须等于公开指纹
        （期望值取自 macOS 系统根证书库与 gdmf.apple.com 实际下发的根，两处一致）"""
        import hashlib, ssl
        der = ssl.PEM_cert_to_DER_cert(toolchain.APPLE_ROOT_CA)
        self.assertEqual(hashlib.sha256(der).hexdigest(),
                         "b0b1730ecbc7ff4505142c49f1295e6eda6bcaed7e2c68c5be91b5a11001f024")


if __name__ == "__main__":
    unittest.main()
