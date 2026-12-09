// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
using System.Diagnostics;

namespace S2Arm.Launcher;

/// <summary>在系统的文件管理器里显示一个文件夹 / 文件。Windows 用 explorer.exe；Linux 用 xdg-open（选中文件时打开所在目录）。</summary>
internal static class LauncherReveal
{
    public static void Show(string path, bool select = false)
    {
        if (OperatingSystem.IsWindows())
        {
            using var process = Process.Start(new ProcessStartInfo("explorer.exe", select ? "/select,\"" + path + "\"" : "\"" + path + "\"") { UseShellExecute = false });
            return;
        }
        var target = select ? (Path.GetDirectoryName(path) ?? path) : path;
        using var linux = Process.Start(new ProcessStartInfo("xdg-open") { ArgumentList = { target }, UseShellExecute = false });
    }
}
