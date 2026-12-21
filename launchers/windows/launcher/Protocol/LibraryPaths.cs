// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
using System.Text.Json;

namespace S2Arm.Launcher.Protocol;

/// <summary>
/// 游戏库结构 P3：玩家指定的库是入口，私有目录（%LOCALAPPDATA%\Raynex\WindowsLauncher）只留设置、密钥和控制口文件。
/// 启动器算「库放哪」「日志 / 任务记录在哪」都只调这里（作业层同一规则：pack/jobs/core.py logs_root、layout.py relocate_default）。
/// </summary>
public static class LibraryPaths
{
    /// <summary>设置：玩家选的库路径（一行文字）。</summary>
    public static string PreferenceFile(string privateRoot) => Path.Combine(privateRoot, "library-location.txt");

    /// <summary>缺省私有目录：%LOCALAPPDATA%\Raynex\WindowsLauncher。和作业层同一取法（layout.standard_private 读 LOCALAPPDATA 环境变量）。</summary>
    public static string StandardPrivateRoot =>
        OperatingSystem.IsLinux()   // Linux：XDG（同作业层 layout.standard_private 的 Linux 分支）；其余（含门禁在 Mac 上跑测试）照 Windows 取法
            ? Path.Combine(KnownFolder("XDG_DATA_HOME", Environment.SpecialFolder.LocalApplicationData), "Raynex")
            : Path.Combine(KnownFolder("LOCALAPPDATA", Environment.SpecialFolder.LocalApplicationData), "Raynex", "WindowsLauncher");

    /// <summary>改名前的私有目录 S2Arm：启动时 MigrateStandardPrivateRoot 把它改名到 Raynex；改名没成就继续用旧的（数据不丢）。</summary>
    public static string LegacyStandardPrivateRoot =>
        OperatingSystem.IsLinux()
            ? Path.Combine(KnownFolder("XDG_DATA_HOME", Environment.SpecialFolder.LocalApplicationData), "S2Arm")
            : Path.Combine(KnownFolder("LOCALAPPDATA", Environment.SpecialFolder.LocalApplicationData), "S2Arm", "WindowsLauncher");

    /// <summary>启动时把旧私有目录 S2Arm 改名到 Raynex（同卷一条改名，设置 / 密钥不用重设）；新目录已在 / 改名失败就返回旧的。</summary>
    public static string MigrateStandardPrivateRoot()
    {
        var old = LegacyStandardPrivateRoot; var now = StandardPrivateRoot;
        try { if (!Directory.Exists(now) && Directory.Exists(old)) Directory.Move(old, now); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
        return !Directory.Exists(now) && Directory.Exists(old) ? old : now;
    }

    /// <summary>启动参数里的数据目录：认 `--data-root=<目录>` 和 `--data-root <目录>` 两种写法（同 Mac 两个前端 Store.dataRoot / App.swift、raynexctl）；
    /// 没给返回 null（用缺省目录）。给了开关没给目录直接抛错（崩溃日志里有原话），不悄悄落回缺省目录——12-08 Linux 端到端按空格写法起，
    /// 启动器只认等号写法，静默用了标准目录。</summary>
    public static string? PrivateRootFromArgs(IReadOnlyList<string> args)
    {
        const string flag = "--data-root", prefix = flag + "=";
        for (int i = 0; i < args.Count; i++)
        {
            string? value = args[i] == flag ? (i + 1 < args.Count ? args[i + 1] : "")
                : args[i].StartsWith(prefix, StringComparison.Ordinal) ? args[i][prefix.Length..] : null;
            if (value is null) continue;
            if (value.Length == 0 || value.StartsWith('-'))
                throw new ArgumentException("--data-root 后面要跟数据目录（--data-root <目录> 或 --data-root=<目录>）");
            return Path.GetFullPath(value);
        }
        return null;
    }

    /// <summary>先读环境变量，没有再问系统。作业层（Python）的 Path.home() 读 USERPROFILE、私有目录读 LOCALAPPDATA，
    /// 前端只问系统（GetFolderPath 不看这两个变量）时，两边在改过环境变量的进程里会算出不同的目录：新缺省库搬到一处、前端去另一处找。</summary>
    internal static string KnownFolder(string variable, Environment.SpecialFolder folder) =>
        Environment.GetEnvironmentVariable(variable) is { Length: > 0 } value ? value : Environment.GetFolderPath(folder);

    /// <summary>新装的缺省库：%USERPROFILE%\Raynex（资源管理器里看得见）；自定义数据目录（--data-root=、测试）时仍是数据目录下的 DefaultLibrary。</summary>
    public static string DefaultLibrary(string privateRoot) =>
        IsStandardPrivateRoot(privateRoot)
            ? Path.Combine(KnownFolder(OperatingSystem.IsLinux() ? "HOME" : "USERPROFILE", Environment.SpecialFolder.UserProfile), "Raynex")
            : Path.Combine(privateRoot, "DefaultLibrary");

    /// <summary>该用的缺省库：改名前的 ~/S2Arm 还有库、~/Raynex 还没有时先用旧的（作业层 layout.relocate_default 会把它改名到 ~/Raynex）。</summary>
    public static string ResolvedDefaultLibrary(string privateRoot)
    {
        var def = DefaultLibrary(privateRoot);
        if (!IsStandardPrivateRoot(privateRoot)) return def;
        var legacy = Path.Combine(KnownFolder(OperatingSystem.IsLinux() ? "HOME" : "USERPROFILE", Environment.SpecialFolder.UserProfile), "S2Arm");
        return !Directory.Exists(def) && Directory.Exists(legacy) ? legacy : def;
    }

    /// <summary>设置里记的库路径按作业层的搬库标记（library-relocate.json，旧默认库同盘改名到新缺省位置时写）换成现在的位置：
    /// 记的是旧路径、新位置有库标识、旧位置没有，就用新位置；其余原样。</summary>
    public static string Library(string privateRoot, string saved)
    {
        if (string.IsNullOrEmpty(saved)) return saved;
        try
        {
            using var note = JsonDocument.Parse(File.ReadAllText(Path.Combine(privateRoot, "library-relocate.json")));
            var root = note.RootElement;
            if (root.ValueKind == JsonValueKind.Object &&
                root.TryGetProperty("from", out var from) && from.ValueKind == JsonValueKind.String &&
                root.TryGetProperty("to", out var to) && to.ValueKind == JsonValueKind.String &&
                SamePath(from.GetString()!, saved) && Built(to.GetString()!) && !Built(saved))
                return to.GetString()!;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or JsonException or ArgumentException or NotSupportedException) { }
        return saved;
    }

    /// <summary>私有目录下的旧缺省库（0.1.x 没选过位置的玩家的库就在这里；作业层 layout.relocate_default 认这个路径才搬）。</summary>
    public static string LegacyDefaultLibrary(string privateRoot) => Path.Combine(privateRoot, "DefaultLibrary");

    /// <summary>设置文件里的库路径（已按搬库标记换过）；没有设置就是缺省库。</summary>
    public static string SavedLibrary(string privateRoot) => SavedLibrary(privateRoot, ResolvedDefaultLibrary(privateRoot));

    /// <summary>同上，缺省库由调用方给（单测用：标准私有目录的缺省库在用户主目录，测不到）。
    /// 没有设置文件时先认旧缺省库：0.1.x 老玩家从没选过位置、也就没有 library-location.txt，库还在私有目录下的 DefaultLibrary。
    /// 把这个旧路径交给作业层，relocate_default 才会搬：新位置空着就同盘改名过去，被别的东西占着就原地照用，库里的游戏、存档都在；
    /// 已经搬过的按搬库标记落到新位置。旧库不在也没搬过（新装）才用新缺省库。</summary>
    public static string SavedLibrary(string privateRoot, string defaultLibrary)
    {
        try
        {
            var saved = File.ReadAllText(PreferenceFile(privateRoot)).Trim();
            if (saved.Length > 0) return Library(privateRoot, saved);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
        var legacy = Library(privateRoot, LegacyDefaultLibrary(privateRoot));
        return Built(legacy) ? legacy : defaultLibrary;
    }

    /// <summary>任务日志 + 任务记录（logs\jobs\）：固定 私有目录\logs，同作业层 core.logs_root（剃刀 H6 / W18：原先「库建好放库里、否则私有目录」，
    /// 后端和三个前端各算一遍）。旧位置 库\logs 里的由作业层建任务时迁回。</summary>
    public static string LogsRoot(string privateRoot) => Path.Combine(privateRoot, "logs");

    public static string JobsDir(string privateRoot) => Path.Combine(LogsRoot(privateRoot), "jobs");

    private static bool Built(string library) => File.Exists(Path.Combine(library, ".s2arm-library.json"));

    private static bool IsStandardPrivateRoot(string path) =>
        SamePath(path, StandardPrivateRoot) || SamePath(path, LegacyStandardPrivateRoot);

    private static bool SamePath(string a, string b)
    {
        try
        {
            return string.Equals(Path.GetFullPath(a).TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar),
                                 Path.GetFullPath(b).TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar),
                                 OperatingSystem.IsWindows() ? StringComparison.OrdinalIgnoreCase : StringComparison.Ordinal);
        }
        catch (Exception error) when (error is ArgumentException or NotSupportedException or PathTooLongException) { return false; }
    }
}
