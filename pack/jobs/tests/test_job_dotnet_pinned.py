#!/usr/bin/env python3
"""Mac 作业固定用应用自带的 dotnet（#441 D-NDRE）：发版运行时（Runtime/versions.json runtimeSchema 3 / 4）下 env() 设 DOTNET = Runtime/dotnet/dotnet。
   不设时 translator/dmsh_chain.py 等按「DOTNET → ~/.dotnet/dotnet → PATH」找，玩家自己在 ~/.dotnet 装了别的版本就抢在自带运行时前面，
   .NET 10 的翻译器跑不起来、指纹读成空，出库前核工具失败（报成「翻译器不是从仓库源码编的」）。期望手写。"""
import json
import sys
import unittest
import unittest.mock as um

import test_jobs


class DotnetPinned(unittest.TestCase):
    setUp, tearDown = test_jobs.JobsTests.setUp, test_jobs.JobsTests.tearDown

    def test_release_runtime_pins_dotnet(self):
        res = self.root / "res"; (res / "Runtime").mkdir(parents=True)
        (res / "Runtime/versions.json").write_text(json.dumps({"runtimeSchema": 4}))
        self.c.r.update(resources=str(res))
        engine = self.root / "engine"; engine.mkdir()   # 源码树（没有 engine.json）：不涉内置宿主
        with um.patch.object(self.c, "engine", engine):
            env = self.c.env()
        self.assertEqual(env["DOTNET"], str(res / "Runtime/dotnet/dotnet"))
        self.assertEqual(env["DOTNET_ROOT"], str(res / "Runtime/dotnet"))


    def test_source_tree_keeps_prebuilt_tools(self):
        """没有 versions.json 的运行环境（Linux 发版走这条）也要把 S2A_PREBUILT_TOOLS 交下去。12-07 01008F6008C5E000：env() 把继承来的
        S2A_* 全摘掉又没补回来 → light 阶段找不到随包改写器、去现场编 → 缺 Capstone/LZ4 → 资源准备失败（rc=75）。"""
        engine = self.root / "engine"; (engine / "Binaries/Prepare").mkdir(parents=True)
        # 平台钉成 Linux：补回只在 Linux 做（core.Context.env），这条不随跑单测的机器（Mac 门禁 / CI）变
        with um.patch.object(self.c, "engine", engine), um.patch.object(sys, "platform", "linux"):
            env = self.c.env()
        self.assertEqual(env["S2A_PREBUILT_TOOLS"], str(engine / "Binaries/Prepare"))

    def test_source_tree_without_prebuilt_tools_stays_unset(self):
        """目录不在就不设这条：给了变量却缺件，dsh_batch / dsh_vklib / stages 会判「App 装坏了」直接报红、不现编——
        Mac / Windows 源码树本来就没有 Binaries/Prepare，必须保持不设（审查 12-07 的回归点）。"""
        engine = self.root / "engine"; engine.mkdir()
        with um.patch.object(self.c, "engine", engine):
            env = self.c.env()
        self.assertNotIn("S2A_PREBUILT_TOOLS", env)


if __name__ == "__main__":
    unittest.main()
