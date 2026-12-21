// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
using System.Text.Json;

namespace S2Arm.Launcher.Protocol;

/// <summary>
/// 「更新这款」要整款重出时建议重出（#1961，同 Mac RaynexLauncherModel+UpdateHints.swift 的口径）：
/// 作业 updateGame 结束时，update_incomplete 诊断的 facts.action 说清下一步——
/// repack = 要从原件整款重出、原件在；relinkSource = 原件也不在，先「重新添加原件…」（找回后同样建议整款重出）。
/// facts.why 说为什么要重出（hostAbi = 运行环境的约定变了；shaderSource = 重编着色器库的原料不在）。
/// 前端照着做：按钮下写按原因的建议句（NoteKey）+「重新出包」按钮，不自动排（整款重出要几小时）；带 action 的那条黄字不再重复列；
/// 玩家点了才把这款排进「只出 iPhone、出完不装设备」的批量出包。
/// </summary>
public static class UpdateRepack
{
    /// <summary>要整款重出、原件在（诊断 update_incomplete 的 facts.action = "repack"）</summary>
    public static bool Requested(JsonElement diagnostics) => ActionOf(diagnostics) == "repack";

    /// <summary>原件不在、先找回（诊断 update_incomplete 的 facts.action = "relinkSource"）</summary>
    public static bool NeedsSource(JsonElement diagnostics) => ActionOf(diagnostics) == "relinkSource";

    /// <summary>为什么要整款重出（带 action 那条诊断的 facts.why：hostAbi / shaderSource）；没有 = null</summary>
    public static string? Why(JsonElement diagnostics) =>
        ActionDiagnostic(diagnostics) is { } d && d.GetProperty("facts").TryGetProperty("why", out var why) && why.ValueKind == JsonValueKind.String ? why.GetString() : null;

    /// <summary>带 action 的那条黄字原句（诊断 summary）：画了按原因的建议句时不再重复列它；没有 = null</summary>
    public static string? ActionLine(JsonElement diagnostics) =>
        ActionDiagnostic(diagnostics) is { } d && d.TryGetProperty("summary", out var s) && s.ValueKind == JsonValueKind.String && s.GetString() is { Length: > 0 } line ? line : null;

    private static string? ActionOf(JsonElement diagnostics) => ActionDiagnostic(diagnostics)?.GetProperty("facts").GetProperty("action").GetString();

    private static JsonElement? ActionDiagnostic(JsonElement diagnostics)
    {
        if (diagnostics.ValueKind != JsonValueKind.Array) return null;
        foreach (var d in diagnostics.EnumerateArray())
            if (d.ValueKind == JsonValueKind.Object && d.TryGetProperty("code", out var code) && code.GetString() == "update_incomplete" &&
                d.TryGetProperty("facts", out var facts) && facts.ValueKind == JsonValueKind.Object &&
                facts.TryGetProperty("action", out var action) && action.ValueKind == JsonValueKind.String)
                return d;
        return null;
    }

    /// <summary>按钮下写不写建议句 +「重新出包」按钮：原因里有 hostAbi（宿主约定号变了，换库 / 刷程序都消不掉），
    /// 或上一次 updateGame 回了 action = repack（那时原因可能已清空，同样要写；按钮也不出「无需更新」），
    /// 或刚「重新添加原件…」找回了原件（relinked）。原件还没找回（relinkPending：黄字带「重新添加原件…」）时不写：下一步是先找回原件</summary>
    public static bool NoteNeeded(IEnumerable<string> reasons, bool lastRepack, bool relinked, bool relinkPending) =>
        !relinkPending && (lastRepack || relinked || reasons.Contains("hostAbi", StringComparer.Ordinal));

    /// <summary>建议句按真实原因出（共享文案键）：作业说的 why 优先，没有就看原因里有没有 hostAbi；都不知道给不带原因的通用句（不编原因）</summary>
    public static string NoteKey(string? why, IEnumerable<string> reasons) =>
        (why ?? (reasons.Contains("hostAbi", StringComparer.Ordinal) ? "hostAbi" : null)) switch
        {
            "hostAbi" => "update.repackNote.hostAbi",
            "shaderSource" => "update.repackNote.shaderSource",
            _ => "update.repackNote",
        };

    /// <summary>整款重出排进批量出包的那一份：清单只有这款、只出 iPhone 一份、出完不装设备（同 Mac：玩家点的是「更新电脑上这份」，不连手机）</summary>
    public static WholeRepackPlan Plan(string gameId) =>
        new([gameId], new Dictionary<string, string[]>(StringComparer.OrdinalIgnoreCase) { [gameId] = ["iphone"] }, InstallAfterDevice: false);
}

/// <summary>整款重出要排进批量出包的一份：GameIds 放进清单；Platforms 按款给平台；InstallAfterDevice = 出完要不要接着装到设备。</summary>
public sealed record WholeRepackPlan(IReadOnlyList<string> GameIds, IReadOnlyDictionary<string, string[]> Platforms, bool InstallAfterDevice);
