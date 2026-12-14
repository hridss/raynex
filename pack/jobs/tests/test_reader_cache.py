# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
"""prepareEngine 的读取工具：同一份源码已编过且完整就不重编（真机测试链原先每局部署白编一遍，约 90 秒）。
期望手写：缓存位上有产物、ready.json 的 sha256 对得上 → 不起编译、不进「编译」阶段；产物被改过（sha256 对不上）→ 照旧编"""
from unittest.mock import patch

from jobcase import JobCase
from core import atomic, digest
import toolchain


class ReaderCacheTests(JobCase):
    def run_prepare(self):
        calls, stages = [], []
        def fake_run(args, log, **kw):
            calls.append(args)
            (self.c.private / "tools" / toolchain.reader_key(self.c) / "nx_unpack").write_bytes(b"rebuilt")
        with patch.object(self.c, "run", side_effect=fake_run), patch.object(self.c, "begin", side_effect=lambda *a, **k: stages.append(a[0])), \
             patch("embedded.artifact", return_value=None):
            out = toolchain.prepare(self.c)
        return out, calls, stages

    def test_ready_reader_is_reused_and_a_changed_one_is_rebuilt(self):
        folder = self.c.private / "tools" / toolchain.reader_key(self.c)
        folder.mkdir(parents=True, exist_ok=True)
        exe = folder / "nx_unpack"; exe.write_bytes(b"built once")
        atomic(folder / "ready.json", dict(schema=1, sha256=digest(exe)))
        out, calls, stages = self.run_prepare()
        self.assertEqual(out["reader"], str(exe))
        self.assertEqual((calls, stages), ([], []))
        exe.write_bytes(b"tampered")   # 产物和登记的 sha256 对不上：不信缓存，照旧编
        out, calls, stages = self.run_prepare()
        self.assertEqual(len(calls), 1); self.assertEqual(stages, ["编译 Raynex 内容读取工具"])
        self.assertEqual(exe.read_bytes(), b"rebuilt")
