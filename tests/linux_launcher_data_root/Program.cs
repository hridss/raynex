// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
// Linux 启动器（launchers/linux/launcher）的 --data-root：等号 / 空格两种写法等价，缺值报错、不悄悄落回标准目录。
using S2Arm.Launcher.Protocol;

int bad = 0;
void Check(bool ok, string what) { Console.WriteLine($"{(ok ? "【绿】" : "【红】")}{what}"); if (!ok) bad++; }

string root = Path.GetFullPath(Path.Combine(Path.GetTempPath(), "s2arm-dr-test"));
Check(LibraryPaths.PrivateRootFromArgs(["S2Arm", "--control", "--data-root=" + root]) == root, "等号写法 --data-root=<目录> 取到该目录");
Check(LibraryPaths.PrivateRootFromArgs(["S2Arm", "--data-root", root, "--control"]) == root, "空格写法 --data-root <目录> 取到该目录");
Check(LibraryPaths.PrivateRootFromArgs(["S2Arm", "--control"]) is null, "不给 --data-root 返回 null（用标准目录）");
foreach (string[] missing in new[] { new[] { "S2Arm", "--data-root" }, new[] { "S2Arm", "--data-root", "--control" }, new[] { "S2Arm", "--data-root=" } })
{
    bool threw = false;
    try { LibraryPaths.PrivateRootFromArgs(missing); } catch (ArgumentException) { threw = true; }
    Check(threw, $"缺目录报错：{string.Join(' ', missing.Skip(1))}");
}
return bad == 0 ? 0 : 1;
