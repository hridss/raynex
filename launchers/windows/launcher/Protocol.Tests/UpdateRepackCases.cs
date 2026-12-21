// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
using System.Text.Json;
using S2Arm.Launcher.Protocol;

// #1961「更新这款」要整款重出时只建议、不自动排：作业 updateGame 的 update_incomplete 诊断带 facts.action，
// 前端在按钮下写 update.repackNote +「重新出包」按钮；玩家点了才排进「只出 iPhone、出完不装设备」的整款重出。
// 期望值手写自作业层（pack/jobs/install.py refresh_local）与 Mac 前端同一口径（RaynexLauncherModel+UpdateHints.swift），不照 C# 实现反推。
public static class UpdateRepackCases
{
    private static JsonElement J(string json) => JsonDocument.Parse(json).RootElement.Clone();

    public static void Run(Action<bool, string> check)
    {
        // ---- 诊断里的下一步：repack / relinkSource / 没有 / 形状不对 ----
        var repack = J("""[{"severity":"warning","code":"update_incomplete","summary":"要整款重新出包","facts":{"action":"repack"}}]""");
        check(UpdateRepack.Requested(repack) && !UpdateRepack.NeedsSource(repack), "diagnostics: facts.action = repack → whole rebuild, source is here");
        var relink = J("""[{"severity":"warning","code":"update_incomplete","summary":"原件也不在","facts":{"action":"relinkSource"}}]""");
        check(!UpdateRepack.Requested(relink) && UpdateRepack.NeedsSource(relink), "diagnostics: facts.action = relinkSource → ask for the original, no rebuild yet");
        var plain = J("""[{"severity":"warning","code":"update_incomplete","summary":"没装工具"}]""");
        check(!UpdateRepack.Requested(plain) && !UpdateRepack.NeedsSource(plain), "diagnostics: a warning without action asks for nothing");
        var other = J("""[{"code":"update_incomplete","facts":{"action":"somethingElse"}}]""");
        check(!UpdateRepack.Requested(other) && !UpdateRepack.NeedsSource(other), "diagnostics: an unknown action is ignored");
        // 别的诊断码带同名 facts 不算：只认 update_incomplete
        var wrongCode = J("""[{"code":"devcert","facts":{"action":"repack"}}]""");
        check(!UpdateRepack.Requested(wrongCode), "diagnostics: only update_incomplete may request a rebuild");
        check(!UpdateRepack.Requested(J("{}")) && !UpdateRepack.Requested(J("[]")) && !UpdateRepack.Requested(J("""[{"code":"update_incomplete","facts":"repack"}]""")),
            "diagnostics: non-array or non-object facts → no rebuild");
        check(!UpdateRepack.Requested(J("""[{"code":"update_incomplete","facts":{"action":true}}]""")), "diagnostics: non-textual action → no rebuild");

        // ---- 为什么要重出（facts.why）与带 action 那条黄字原句：建议句按原因出，画了建议句就不再重复列那条黄字 ----
        var hostAbi = J("""[{"severity":"warning","code":"update_incomplete","summary":"没装工具"},{"severity":"warning","code":"update_incomplete","summary":"这款要整款重新出包才能更新完","facts":{"action":"repack","why":"hostAbi"}}]""");
        check(UpdateRepack.Why(hostAbi) == "hostAbi" && UpdateRepack.ActionLine(hostAbi) == "这款要整款重新出包才能更新完",
            "diagnostics: why and the player line come from the diagnostic that carries the action, not from another warning");
        var shaderRelink = J("""[{"code":"update_incomplete","summary":"原件也不在","facts":{"action":"relinkSource","why":"shaderSource"}}]""");
        check(UpdateRepack.Why(shaderRelink) == "shaderSource" && UpdateRepack.ActionLine(shaderRelink) == "原件也不在", "diagnostics: relinkSource carries why too (the suggestion after the original is found)");
        check(UpdateRepack.Why(repack) is null && UpdateRepack.Why(plain) is null && UpdateRepack.ActionLine(plain) is null, "diagnostics: no why / no action → null");
        check(UpdateRepack.NoteKey("hostAbi", []) == "update.repackNote.hostAbi", "note text: why = hostAbi → runtime contract changed");
        check(UpdateRepack.NoteKey("shaderSource", ["hostAbi"]) == "update.repackNote.shaderSource", "note text: the job's why wins over the reasons");
        check(UpdateRepack.NoteKey(null, ["shader", "hostAbi"]) == "update.repackNote.hostAbi", "note text: no why, hostAbi in the reasons → runtime contract changed");
        check(UpdateRepack.NoteKey(null, ["shader"]) == "update.repackNote", "note text: reason unknown → the generic sentence (no made-up reason)");

        // ---- 按钮下的建议 +「重新出包」：原因含 hostAbi，或上一次更新回了 repack，或刚找回原件；原件还没找回时不写 ----
        check(!UpdateRepack.NoteNeeded(["shader"], false, false, false), "note: only a shader chain left → no whole-rebuild suggestion");
        check(UpdateRepack.NoteNeeded(["hostAbi", "shader"], false, false, false), "note: hostAbi in the reasons → suggestion + rebuild button");
        check(!UpdateRepack.NoteNeeded([], false, false, false), "note: no reason, no last repack, no relink → nothing");
        check(UpdateRepack.NoteNeeded([], true, false, false), "note: last update returned repack → suggestion stays even after the reasons clear");
        check(UpdateRepack.NoteNeeded([], false, true, false), "note: original just found again → suggestion + rebuild button");
        check(!UpdateRepack.NoteNeeded(["hostAbi"], false, false, true), "note: original still missing → no rebuild yet, the warning asks for the original first");

        // ---- 排进批量出包的那一份：只有这款、只出 iPhone、出完不装设备 ----
        var plan = UpdateRepack.Plan("0100A00000000000");
        check(plan.GameIds.Count == 1 && plan.GameIds[0] == "0100A00000000000", "plan: only this game goes into the batch");
        check(plan.Platforms.Count == 1 && plan.Platforms.TryGetValue("0100A00000000000", out var platforms) &&
              platforms is ["iphone"], "plan: iPhone only");
        check(!plan.InstallAfterDevice, "plan: a whole rebuild is packed, not installed on a device");

        // ---- 接线：updateGame 结果 / 找回原件成功都只记下、不排；只有「重新出包」按钮调整款重出；建议挂在游戏库大卡上 ----
        string Source(string file) => File.ReadAllText(Path.Combine(AppContext.BaseDirectory, "AppSource", file));
        var flow = Source("ExportFlow.cs");
        check(flow.Contains("UpdateRepack.Plan("), "wiring: the whole rebuild uses the shared plan (one game, iPhone only, no install)");
        string Body(string name, string file = "ExportFlow.cs")
        {
            var src = Source(file);
            var start = src.IndexOf(name, StringComparison.Ordinal);
            if (start < 0) return "";
            var end = src.IndexOf("\n    }", start, StringComparison.Ordinal);
            return end < 0 ? src[start..] : src[start..end];
        }
        var acceptUpdate = Body("void AcceptUpdateReport(");
        check(acceptUpdate.Contains("gameRepack[game.Id] = UpdateRepack.Requested(") && !acceptUpdate.Contains("RepackWholeGameAsync("),
            "wiring: updateGame result with action = repack only records it, never queues the whole rebuild by itself");
        check(Body("Task UpdateGameAsync(").Contains("AcceptUpdateReport(game, job.Report)") && !Body("Task UpdateGameAsync(").Contains("RepackWholeGameAsync("),
            "wiring: the update job result reaches the repack flag, the update job never queues a rebuild");
        var acceptRelink = Body("void AcceptRelinkReport(");
        check(acceptRelink.Contains("report.Succeeded") && !acceptRelink.Contains("RepackWholeGameAsync("),
            "wiring: a found original does not queue the whole rebuild by itself");
        var relinkFlow = Body("Task RelinkSourceAsync(");
        check(relinkFlow.Contains("AcceptRelinkReport(game, job.Report)") && !relinkFlow.Contains("RepackWholeGameAsync("), "wiring: re-adding the original never queues a rebuild");
        var repackMethod = Body("Task RepackWholeGameAsync(");
        check(repackMethod.Contains("UpdateRepack.Plan(") && repackMethod.Contains("OpenBatch(") &&
              repackMethod.Contains("batchControlPlatforms") && repackMethod.Contains("StartBatchAsync(plan.InstallAfterDevice)"),
            "wiring: the rebuild reuses OpenBatch → iPhone-only control platforms → StartBatchAsync (no install after)");
        var note = Body("Control? UpdateRepackNote(");
        check(note.Contains("RepackNoteNeeded(game)") && note.Contains("T(UpdateRepack.NoteKey(") && Body("bool RepackNoteNeeded(").Contains("UpdateRepack.NoteNeeded(")
              && Body("bool RepackNoteNeeded(").Contains("relink == \"done\""),
            "wiring: the suggestion is driven by NoteNeeded (incl. a found original) and its text follows the real reason (NoteKey)");
        check(Body("ExportChoice.Update UpdateStateOf(").Contains("RepackNoteNeeded(game) ? ExportChoice.Update.Suggested"),
            "wiring: a pending whole rebuild never shows the grey「无需更新」button");
        check(Body("Control? UpdateOutcomeLines(").Contains("gameActionLine") && acceptUpdate.Contains("UpdateRepack.ActionLine(") && acceptUpdate.Contains("UpdateRepack.Why("),
            "wiring: the warning that carries the action is not listed again under the suggestion");
        check(note.Contains("InlineButton(\"update.repackButton\", () => _ = RepackWholeGameAsync(game)"),
            "wiring: the「重新出包」button under the suggestion queues this game's whole rebuild");
        // 整个前端只有这一处调整款重出：玩家点按钮才排（期望手写：1 处，在按钮回调里）
        var calls = flow.Split("RepackWholeGameAsync(game)").Length - 1;
        check(calls == 1, $"wiring: RepackWholeGameAsync(game) is called only from the button ({calls} call sites)");
        var library = Source("LibraryPage.cs");
        check(library.Contains("UpdateRepackNote(hero)"), "wiring: the game page draws the whole-rebuild note under the button");
    }
}
