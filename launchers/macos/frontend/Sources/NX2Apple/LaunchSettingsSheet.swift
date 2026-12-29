// S2Arm（不是上游文件）：一款游戏的启动设置（「开始游戏」旁的齿轮、「更多」菜单里同一入口；11-09 维护者）。
//   设置项只从共享定义表 launchers/shared/game_settings.v1.json 读（iOS 游戏内菜单同一份），这里不另写文案和缺省；
//   读写走作业层 community / communitySave（存这款游戏文件夹的 launch.json），改完下次开始游戏生效，不用重新准备。
//   可用与否按这款的能力清单，不可用时显示原因。「手柄设置」打开现有的手柄设置页。
import SwiftUI
import AppKit
import UniformTypeIdentifiers
import NXCore
import NXModel
import NXLauncher
import RaynexAppleAdapter

/// 一项的状态（作业层 community 结果的 mac 字段）：值是 Bool（开关）或 String（选项）。
struct LaunchOption {
    let available: Bool
    let value: Any?
    let reason: String
    /// 这款没有对应的社区补丁（11-13 起只用补丁，60 帧 / 满屏没补丁就是原生游戏）：这一行不出
    let hidden: Bool
    /// 游戏语言（11-14）：这款 control.nacp 支持的选项值（含「跟随系统」）；没有 = 不知道，列定义表全部
    let choices: [String]?
    /// 游戏语言：选的 / 系统语言这款不支持时，作业层写明起局实际用哪种（中英两份，不弹窗）
    let note: [String: String]
    /// 列着但这款用不了的选项值（画质提升：没走直连时的锐利放大）：置灰，原因在 reason
    let blocked: [String]
    /// 值来自逐款测过的缺省（launchers/shared/game_defaults.v1.tsv，11-27）：玩家没选过，这款按实测推荐值跑，说明行前标「本款推荐」
    let recommended: Bool

    init(_ raw: Any?) {
        let row = raw as? [String: Any] ?? [:]
        available = row["available"] as? Bool ?? false
        hidden = row["hidden"] as? Bool ?? false
        value = row["value"]
        reason = row["reason"] as? String ?? ""
        choices = row["choices"] as? [String]
        note = row["note"] as? [String: String] ?? [:]
        blocked = row["blocked"] as? [String] ?? []
        recommended = row["recommended"] as? Bool ?? false
    }
}

/// 按款联机插件描述符（pack/jobs/coop_plugin.py 输出，docs/旷野之息联机/16）：通用页面只渲染描述符。
struct LaunchPlugin: Identifiable, Equatable {
    let pluginID: String
    let nameKey: String
    let available: Bool
    let reason: String
    let actions: [String]
    let configVersion: Int
    let apply: String
    let buildRequired: String
    let buildActual: String
    let buildMatch: Bool
    var remembered: Bool
    var peer: String
    var name: String
    var armed: Bool
    var armedMode: String
    var role: String
    var configured: Bool
    var disabledText = ""
    var remote = false
    var buildUnknown = false
    var entranceID = ""      // 入口补丁（VFR→跳板）的 id / 名字 / 是否已开：存成字符串与布尔，LaunchPlugin 才能 Equatable
    var entranceName = ""
    var entranceOn = false
    var hasCode: Bool
    var legacyAvailable: Bool
    var legacyHandled: Bool
    var legacyPeerMasked: String
    var legacyNameMasked: String
    var enabled = false                 // 玩家已存下的联机配置是否启用（关着 = 下次启动走单机）
    var duel = false                    // 独立决斗会话（RXD1 47001 端口，与合作通道分开；双方都要开）
    var rules: [String: Int] = [:]      // 房规（房主生效；键与 s2a_coop_config.c 一致）

    var id: String { pluginID }

    init?(_ raw: [String: Any]) {
        guard let pid = raw["pluginID"] as? String, !pid.isEmpty else { return nil }
        pluginID = pid
        nameKey = raw["nameKey"] as? String ?? "settings.coop"
        available = raw["available"] as? Bool ?? false
        reason = raw["reason"] as? String ?? ""
        disabledText = raw["disabledText"] as? String ?? ""   // 作业层给的「为什么现在不能用」，界面照原句显示
        remote = raw["remote"] as? Bool ?? false                // 这台 Mac 上真能联机（宿主有 SW129 129 版）
        buildUnknown = raw["buildUnknown"] as? Bool ?? false
        let ent = raw["entrance"] as? [String: Any] ?? [:]   // 入口补丁（VFR→跳板）：作业层按这款的补丁选择报 id / name / enabled
        entranceID = ent["id"] as? String ?? ""
        entranceName = ent["name"] as? String ?? ""
        entranceOn = ent["enabled"] as? Bool ?? false
        actions = raw["actions"] as? [String] ?? []
        configVersion = raw["configVersion"] as? Int ?? 1
        apply = raw["apply"] as? String ?? "restart"
        let build = raw["build"] as? [String: Any] ?? [:]
        buildRequired = build["required"] as? String ?? ""
        buildActual = build["actual"] as? String ?? ""
        buildMatch = build["match"] as? Bool ?? false
        let cfg = raw["config"] as? [String: Any] ?? [:]
        remembered = cfg["remembered"] as? Bool ?? false
        peer = cfg["peer"] as? String ?? ""
        name = cfg["name"] as? String ?? ""
        armed = cfg["armed"] as? Bool ?? false
        armedMode = cfg["armedMode"] as? String ?? ""
        role = cfg["role"] as? String ?? ""
        configured = cfg["configured"] as? Bool ?? false
        hasCode = cfg["hasCode"] as? Bool ?? false
        let legacy = cfg["legacy"] as? [String: Any] ?? [:]
        legacyAvailable = legacy["available"] as? Bool ?? false
        legacyHandled = legacy["handled"] as? Bool ?? false
        legacyPeerMasked = legacy["peerMasked"] as? String ?? ""
        legacyNameMasked = legacy["nameMasked"] as? String ?? ""
        enabled = cfg["enabled"] as? Bool ?? false
        duel = cfg["duel"] as? Bool ?? false
        rules = (cfg["rules"] as? [String: Any] ?? [:]).reduce(into: [:]) { out, item in
            if let v = item.value as? Int { out[item.key] = v }
        }
    }

    static func list(_ raw: Any?) -> [LaunchPlugin] {
        guard let rows = raw as? [[String: Any]] else { return [] }
        return rows.compactMap(LaunchPlugin.init)
    }
}

/// 画面补丁一项（community 结果的 graphics；玩家包一般没有）。
struct LaunchPatch: Identifiable {
    let id: String
    let label: String
    let enabled: Bool
    /// 上一局的实际结果（pack/jobs/community.py patch_result：没生效的原因 / 量到的效果；没有为空）
    var result = ""
}

/// 金手指一条（community 结果的 cheats.items；pack/jobs/cheats.py listing）：来源 library / player，版本不对时 ok 为假并带原因。
struct LaunchCheat: Identifiable {
    let id: String
    let name: String
    let enabled: Bool
    let ok: Bool
    let reason: String
    let fromLibrary: Bool
    let repo: String
    let author: String
    let license: String
    let status: String
    let fixed: Bool   // 写死地址（pack/jobs/cheats.py fixed_address）：标「地址写死，可能不生效」
    let shared: Bool  // 玩家分享、未验证（补丁库「玩家分享」上游，pack/jobs/cheats.py PLAYER_REPO）：打开前提示一句可能坏存档，不拦

    init?(_ raw: [String: Any]) {
        guard let key = raw["key"] as? String else { return nil }
        id = key; name = raw["name"] as? String ?? key; enabled = raw["enabled"] as? Bool ?? false; ok = raw["ok"] as? Bool ?? false
        reason = raw["reason"] as? String ?? ""; fromLibrary = raw["from"] as? String == "library"; repo = raw["repo"] as? String ?? ""
        author = raw["author"] as? String ?? ""; license = raw["license"] as? String ?? ""; status = raw["status"] as? String ?? ""
        fixed = raw["fixed"] as? Bool ?? false; shared = raw["shared"] as? Bool ?? false
    }
}

/// 资源替换类 mod 一份（community 结果的 mods；pack/jobs/mods.py listing）：游戏文件夹 mods/<名字>/romfs，起局按名字升序叠上
struct LaunchMod: Identifiable, Equatable {
    let id: String   // = 名字
    let enabled: Bool   // 关掉 = 作业层改名为 mods/.off-<名字>，起局不叠
    let files: Int
    let bytes: Int64
    init?(_ raw: [String: Any]) {
        guard let name = raw["name"] as? String else { return nil }
        id = name; enabled = raw["enabled"] as? Bool ?? true; files = raw["files"] as? Int ?? 0; bytes = (raw["bytes"] as? NSNumber)?.int64Value ?? 0
    }
}

/// 导入 / 删除 mod（作业层 communitySave modsImport / modsRemove）后的这款 mod 列表与导入说明（modsImported.notes）
struct LaunchMods: Equatable {
    var items: [LaunchMod] = []
    var imported: [String] = []
    var notes: [String] = []
}

extension RaynexLauncherModel {
    /// 读（change 为空）或改这款的启动设置；change 的键是定义表 id，值 Bool / String，NSNull = 回缺省。
    func launchSettings(_ gameID: String, change: [String: Any]? = nil, patches: [String: Bool]? = nil) async throws -> ([String: LaunchOption], [LaunchPatch]) {
        let all = try await launchSettingsAll(gameID, change: change, patches: patches)
        return (all.0, all.1)
    }

    /// 同上，另带金手指：cheats 改开关（键「文件名/条目名」），cheatsImport 导入 txt（作业层 communitySave，pack/jobs/cheats.py）
    func launchSettingsAll(_ gameID: String, change: [String: Any]? = nil, patches: [String: Bool]? = nil,
                           cheats: [String: Bool]? = nil, cheatsImport: [String]? = nil) async throws -> ([String: LaunchOption], [LaunchPatch], [LaunchCheat], String) {
        let all = try await launchSettingsFull(gameID, change: change, patches: patches, cheats: cheats, cheatsImport: cheatsImport)
        return (all.0, all.1, all.2, all.3)
    }

    /// 同上，另带 S 级每类状态（作业层 sgradeState：widescreen / fps / gfx，作业层；没出这个字段 = 空，界面不画状态句）
    func launchSettingsFull(_ gameID: String, change: [String: Any]? = nil, patches: [String: Bool]? = nil, cheats: [String: Bool]? = nil,
                            cheatsImport: [String]? = nil, cheatsShare: Bool? = nil,
                            modsImport: [String]? = nil, modsRemove: [String]? = nil, modsEnable: [String: Bool]? = nil,
                            coop: [String: Any]? = nil, entrance: ((Any) -> Void)? = nil) async throws -> ([String: LaunchOption], [LaunchPatch], [LaunchCheat], String, [String: SGradeCategoryState], LaunchMods, [LaunchPlugin]) {
        var extra: [String: Any] = [:]
        if let change { extra["settings"] = change }
        if let patches { extra["graphics"] = patches }
        if let cheats { extra["cheats"] = cheats }
        if let cheatsImport { extra["cheatsImport"] = cheatsImport }
        if let cheatsShare { extra["cheatsShare"] = cheatsShare }
        if let modsImport { extra["modsImport"] = modsImport }
        if let modsRemove { extra["modsRemove"] = modsRemove }
        if let modsEnable { extra["modsEnable"] = modsEnable }
        if let coop { extra["coop"] = coop }
        let result = try await saveJob(extra.isEmpty ? "community" : "communitySave", gameID: gameID, extra: extra)
        let mac = (result["mac"] as? [String: Any] ?? [:]).mapValues(LaunchOption.init)
        let gfx = (result["graphics"] as? [[String: Any]] ?? []).compactMap { g -> LaunchPatch? in
            guard let id = g["id"] as? String else { return nil }
            return LaunchPatch(id: id, label: g["label"] as? String ?? id, enabled: g["enabled"] as? Bool ?? false, result: g["result"] as? String ?? "")
        }
        let ch = result["cheats"] as? [String: Any] ?? [:]
        let sg = (result["sgradeState"] as? [String: Any] ?? [:]).compactMapValues { ($0 as? [String: Any]).map(SGradeCategoryState.init) }
        let done = result["modsImported"] as? [String: Any] ?? [:]
        let mods = LaunchMods(items: (result["mods"] as? [[String: Any]] ?? []).compactMap(LaunchMod.init),
                              imported: done["imported"] as? [String] ?? [], notes: done["notes"] as? [String] ?? [])
        entrance?(result["entrance"] as Any)   // 入口补丁（VFR→跳板）状态：界面单独一行，不用等点开联机配置
        return (mac, gfx, (ch["items"] as? [[String: Any]] ?? []).compactMap(LaunchCheat.init), ch["reason"] as? String ?? "", sg, mods,
                LaunchPlugin.list(result["plugins"]))
    }

    /// 一键重开（作业 sgradeReenable）：key = fullscreen / fps / 补丁编号 / 金手指键；清掉自动关记录、开关设回开
    func sgradeReenable(_ gameID: String, key: String) async throws {
        _ = try await saveJob("sgradeReenable", gameID: gameID, extra: ["key": key])
    }
}

/// 观察由宿主或启动器原子替换的两份小表，继续由现有作业解读状态和版本。
struct LaunchCheatFiles: Equatable {
    let enabled: Data?
    let status: Data?

    init(in directory: URL?) {
        enabled = directory.flatMap { try? Data(contentsOf: $0.appendingPathComponent("enabled.txt")) }
        status = directory.flatMap { try? Data(contentsOf: $0.appendingPathComponent("status.txt")) }
    }
}

struct LaunchSettingsSheet: View {
    @EnvironmentObject private var loc: Localizer
    @Environment(\.padControls) private var padControls
    @Environment(\.dismiss) private var dismiss
    @ObservedObject var model: RaynexLauncherModel
    let gameID: String
    /// 「手柄设置」：关掉本页、打开同一款游戏的手柄设置页
    var openInput: () -> Void = {}
    @State private var items: [GameSettingItem] = []
    @State private var options: [String: LaunchOption] = [:]
    @State private var patches: [LaunchPatch] = []
    @State private var cheats: [LaunchCheat] = []
    @State private var cheatsReason = ""
    @State private var mods = LaunchMods()
    /// S 级每类状态（作业层 sgradeState）；满屏 / 60 帧两行按它写状态句、没补丁时也照样出一行灰字说为什么（定稿表）
    @State private var sgrade: [String: SGradeCategoryState] = [:]
    @State private var failure: String?
    /// 正在存的改动先照玩家选的画（键 opt.<id> / patch.<id> / cheat.<id> / mod.<id>），整队存完再按作业层回的状态画。
    /// 以前一改就整页置灰等作业层回话（11-23 维护者：切一个开关全部输入都不能点）；现在只排队、不锁别的控件。
    @State private var shown: [String: Any] = [:]
    @State private var inflight = 0
    @State private var queue: Task<Void, Never>?
    @State private var loaded = false
    @State private var settingsWrites = 0
    /// 待确认的玩家分享金手指 id（改走 SwiftUI .alert 挂在当前 sheet 上，避免在 Toggle 回调里同步 NSAlert.runModal() 导致 macOS 26/27 Liquid Glass 按钮文字空白）
    @State private var pendingSharedCheat: String?
    /// 按款联机插件（community 结果的 plugins）：没有适用插件时整组消失。
    @State private var plugins: [LaunchPlugin] = []
    @State private var coopArmed = false
    @State private var coopPeer = ""
    @State private var coopCode = ""
    @State private var coopName = ""
    @State private var coopRemember = false
    @State private var coopNote = ""
    @State private var coopTouched = false
    @State private var coopRole = "join"
    @State private var coopDuel = false
    @State private var coopRules: [String: Bool] = [:]   // pvp / story / world / liveworld / lwhits 这几项 0/1 的开关
    @State private var coopRulesExtra: [String: Int] = [:]   // 多档位（复活模式、复活点、敌人生命加成）
    @State private var coopSavedCode = false             // 已存房间码时输入框留空表示沿用，不显示明文
    @State private var coopDismissArmed = false          // 「完成」失败时留在页面上，见 done()
    @State private var entranceHas = false          // 入口补丁在不在包里（community 结果的 entrance 字段）
    @State private var entranceEnabled = false      // 入口补丁开没开（这款的补丁选择）
    @State private var entranceID = ""
    @State private var entranceName = ""
    @State private var entranceTouched = false

    private var lang: String { loc.lang.sharedCode }
    private func t(_ id: String) -> String { BackendText.launcherText(id, language: lang) }
    /// 「联机模式 → 塞尔达专用」这一档合进来的联机配置（只有这款有合作联机插件时才有）
    private var coopPlugin: LaunchPlugin? { plugins.first }

    /// 带兜底的取文案：共享表里还没登的键（「联机模式 → 塞尔达专用」下面这组按款插件文案由适配层自带）显示兜底句，不显示 [键名]。
    ///   英文界面从 Localizable 表按 string-id 取英文（缺了才用兜底），中 / 日 / 繁等有 l10n 文件的语言取 l10n 译文（两边都没有用中文兜底）。
    private func t(_ id: String, fallback: String) -> String {
        let text = BackendText.launcherText(id, language: lang)
        if text != "[\(id)]" { return text }
        if lang == "en", let en = BackendText.launcherString(id) { return en }
        let own = loc.t(id)
        return own == "[\(id)]" ? fallback : own
    }
    private var gameName: String { model.games.first { $0.id == gameID }?.name ?? gameID }
    private var cheatsDirectory: URL? { model.games.first { $0.id == gameID }?.location.file("cheats") }
    /// 这款的文件正被别的作业占着（RaynexLauncherModel.gameFilesHeld）：设置项、金手指、mod 先不让改；别的款在出包时照常能改（#2191）
    private var held: Bool { model.gameFilesHeld(gameID) }
    private var cheatsHeld: Bool { model.gameFilesHeld(gameID, includingPlay: false) }

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            LauncherSheetHeading(t("display.title"), subtitle: gameName, note: t("display.hint"))
                .padding(LauncherTheme.Space.page)
            if let failure {
                Label { Text(loc.backend(failure)).fixedSize(horizontal: false, vertical: true) } icon: { Image(systemName: "exclamationmark.circle.fill") }
                    .font(LauncherTheme.TypeStyle.detail).foregroundStyle(LauncherPalette.danger)
                    .padding(.horizontal, LauncherTheme.Space.page).padding(.bottom, LauncherTheme.Space.large)
            }
            if !loaded && failure == nil {
                ProgressView().controlSize(.small).frame(maxWidth: .infinity, maxHeight: .infinity)
            } else if loaded {
                ScrollViewReader { proxy in
                    ScrollView {
                        VStack(alignment: .leading, spacing: LauncherTheme.Space.section) {
                            // 分组顺序：画面 → S 级优化（社区补丁 + 金手指，金色卡）→ 联机（按款插件，无插件消失）→ 手柄 → 其他（定义表 launchers/shared/game_settings.v1.json 的 group）
                            ForEach(["display", "sgrade", "controls", "other"], id: \.self) { group in
                                let rows = items.filter { groupOf($0) == group && visible($0) }
                                if !rows.isEmpty {
                                    if group == "sgrade" {
                                        SGradeGroupCard(t("display.group.sgrade"), note: t("export.sgrade.hit.note")) { sgradeRows(rows) }
                                    } else {
                                        CardGroup(t("display.group." + group)) { groupRows(rows) }
                                    }
                                }
                            }
                            PreviousSaveRow(model: model, gameID: gameID, t: t)   // 回到上一份存档（有上一份才显示）
                        }
                        .padding(.horizontal, LauncherTheme.Space.page).padding(.bottom, LauncherTheme.Space.section)
                    }
                }
            }
            Spacer(minLength: 0)
            LauncherSheetFooter {
                Spacer()
                Button(t("display.done")) { done() }.controllerButtonStyle(LauncherPrimaryButtonStyle()).keyboardShortcut(.defaultAction).controllerShortcut(.rightTrigger, .back)
                    .controllerID("launch.done")
            }
        }
        .launcherSheet()
        .alert(t("display.cheats.shared.warn.title"),
               isPresented: Binding(get: { pendingSharedCheat != nil }, set: { if !$0 { pendingSharedCheat = nil } })) {
            Button(t("display.cheats.shared.warn.on")) {
                if let id = pendingSharedCheat {
                    pendingSharedCheat = nil
                    if !cheatsHeld { submit(["cheat." + id: true]) { await load(nil, cheats: [id: true]) } }
                }
            }
            Button(t("action.cancel"), role: .cancel) { pendingSharedCheat = nil }
        } message: {
            Text(t("display.cheats.shared.warn.message"))
        }
        .onExitCommand { dismiss() }
        .task(id: cheatsDirectory) { await watchCheats(in: cheatsDirectory) }
    }

    /// 满屏 / 帧率解锁（连同帧率档位）放进 S 级金卡最上面（11-15 维护者定：三项挪到一级、金色 S、页面更简洁），定义表里仍在 display 组
    private static let sgradeTop = ["widescreen", "fps60", "fpsPick"]
    private func groupOf(_ item: GameSettingItem) -> String { Self.sgradeTop.contains(item.id) ? "sgrade" : item.group }

    /// S 级优化组：最上面满屏 / 帧率解锁两行（金字 + 金色 S）、帧率档位；下面金手指（标题带金色 S）与默认收起的社区补丁明细
    @ViewBuilder private func sgradeRows(_ rows: [GameSettingItem]) -> some View {
        let p = rows.first { $0.type == "patches" }, c = rows.first { $0.type == "cheats" }
        let top = Self.sgradeTop.compactMap { id in rows.first { $0.id == id } }
        ForEach(Array(top.enumerated()), id: \.element.id) { i, item in
            if i > 0 { CardDivider() }
            if item.id == "fpsPick" { row(item) } else { topRow(item) }
        }
        if !top.isEmpty && (p != nil || c != nil) { CardDivider() }
        SGradeSettingsRows(
            patchesTitle: t("sgrade.cpatch.detail"), patchesNote: p?.detail(lang) ?? "",
            patches: p == nil ? [] : patches.map { SGradeToggle(id: $0.id, label: $0.label, detail: $0.result.isEmpty ? "" : loc.backend($0.result), on: flag("patch." + $0.id, $0.enabled)) },
            cheatsTitle: c?.text(lang) ?? "", cheatsNote: cheats.isEmpty && !cheatsReason.isEmpty ? loc.backend(cheatsReason) : (c?.detail(lang) ?? ""),
            cheats: c == nil ? [] : cheats.map { SGradeToggle(id: $0.id, label: $0.name, detail: cheatDetail($0), on: flag("cheat." + $0.id, $0.enabled), enabled: $0.ok) },
            importTitle: t("display.cheats.import"), busy: held, cheatTogglesBusy: cheatsHeld,
            onPatch: { id, on in submit(["patch." + id: on]) { await load(nil, patches: [id: on]) } },
            onCheat: { id, on in toggleCheat(id, on) },
            onImport: { importCheats() },
            summary: { on, all in t("display.cheats.summary").replacingOccurrences(of: "{0}", with: String(on)).replacingOccurrences(of: "{1}", with: String(all)) },
            searchPrompt: t("display.cheats.search"), clearSearchTitle: loc.t("home.clearSearch"),
            patchesSummary: { on, all in t("display.cheats.summary").replacingOccurrences(of: "{0}", with: String(on)).replacingOccurrences(of: "{1}", with: String(all)) },
            cheatsIcon: SGradeCardView.sGold)
    }

    /// 金卡最上面的满屏 / 帧率解锁：同一个开关（作业层 widescreen / fps60），副标题写现在用的是什么；自动关给「重新打开」；真用不了置灰
    @ViewBuilder private func topRow(_ item: GameSettingItem) -> some View {
        let option = options[item.id], cat = item.id == "widescreen" ? "widescreen" : "fps"
        let st = sgrade[cat], on = value(item.id) as? Bool ?? false
        let note = SGradeStateText.rowNote(cat: cat, st, hasFpsPatch: st?.source == "patch" || (st?.target ?? 0) > 0, fpsOn: on, t: t,
                                           date: { $0.formatted(Date.FormatStyle(date: .abbreviated, time: .omitted).locale(Locale(identifier: lang))) },
                                           backend: { loc.backend($0) })
        let reenable = stateLine(item.id)?.reenable
        SGradeTopRow(cat == "fps" ? t("sgrade.row.fps") : item.text(lang),
                     note: option?.available == false ? loc.backend(option?.reason ?? "") : note?.text ?? item.detail(lang), dim: note?.disabled == true) {
            if let reenable {
                Button(t("sgrade.state.reenable")) { submit { await self.reenable(reenable) } }.controllerButtonStyle(LauncherSecondaryButtonStyle())
                    .accessibilityIdentifier("launch." + item.id + ".reenable").disabled(held)
            } else {
                Toggle("", isOn: Binding(get: { on }, set: { v in submit(["opt." + item.id: v]) { await load([item.id: v]) } }))
                    .toggleStyle(LauncherSwitchStyle()).labelsHidden().accessibilityLabel(item.text(lang))
                    .accessibilityIdentifier("launch." + item.id)
                    .disabled(option?.available != true || note?.disabled == true || held)
            }
        }
    }

    @ViewBuilder private func groupRows(_ rows: [GameSettingItem]) -> some View {
        ForEach(Array(rows.enumerated()), id: \.element.id) { i, item in
            if i > 0 { CardDivider() }
            row(item)
            // 「联机模式 → 塞尔达专用」选中时：入口补丁（VFR→跳板）单独一行、带开关；联机的地址 / 房间码 / 昵称写在下面（不再另开「联机」分组）
            if item.id == "ldnMode" && (value("ldnMode") as? String) == "zelda" {
                if entranceHas {
                    CardDivider()
                    entranceRow
                }
                if let plugin = coopPlugin {
                    CardDivider()
                    coopInline(plugin)
                }
            }
        }
    }

    /// 补丁一栏只在这款列得出补丁时出现；开关 / 选项要作业层给了状态才画
    private func visible(_ item: GameSettingItem) -> Bool {
        // 「联机模式」选了塞尔达专用：中继由合作联机插件接管，旧的「由本机托管中继」「中继 IPv4 地址」两行跟着藏起来（改回别的档立刻回来）
        if item.id == "ldnHost" || item.id == "ldnAddress" {
            if (value("ldnMode") as? String) == "zelda" { return false }
        }
        // 主玩家四键改在顶栏手柄弹窗设置；共享定义和旧布局值仍供其他平台读取。
        //   玩家以前在这里明确选过 Switch / Xbox 布局（不是缺省「自动」）的照样起作用（community.py → S2A_PAD_FACE），这一行就留着让他看得到、改得回（11-15「玩家自行选择优先」）
        if item.id == "padFace" { return (options[item.id]?.value as? String ?? "auto") != "auto" }
        switch item.type {
        case "patches": return !patches.isEmpty
        case "page", "cheats", "mods": return true
        // 满屏 / 60 帧：没补丁原先整行藏起来；有状态句（没有补丁 / 版本不同 / 没打入…）就照样出一行灰字说为什么（维护者 11-15：不隐藏）
        default: return options[item.id].map { !$0.hidden || stateLine(item.id) != nil } ?? false
        }
    }

    @ViewBuilder private func row(_ item: GameSettingItem) -> some View {
        let title = item.text(lang)
        switch item.type {
        case "page":
            CardRow(title, detail: item.detail(lang)) {
                Button(t("display.open")) { dismiss(); openInput() }.controllerButtonStyle(LauncherSecondaryButtonStyle())
                    .controllerID("launch." + item.id)
            }
        case "patches":
            CardRow(title, detail: item.detail(lang)) { EmptyView() }
            ForEach(patches) { p in
                CardRow("  " + p.label, detail: p.result.isEmpty ? "" : loc.backend(p.result)) {
                    Toggle("", isOn: Binding(get: { flag("patch." + p.id, p.enabled) }, set: { on in submit(["patch." + p.id: on]) { await load(nil, patches: [p.id: on]) } }))
                        .toggleStyle(LauncherSwitchStyle()).labelsHidden().accessibilityLabel(p.label).disabled(held)
                }
            }
        case "cheats":
            CardRow(title, detail: cheats.isEmpty && !cheatsReason.isEmpty ? loc.backend(cheatsReason) : item.detail(lang)) {
                Button(t("display.cheats.import")) { importCheats() }.controllerButtonStyle(LauncherSecondaryButtonStyle())
                    .accessibilityIdentifier("launch.cheats.import").disabled(held)
            }
            ForEach(cheats) { ch in
                CardRow("  " + ch.name, detail: cheatDetail(ch)) {
                    Toggle("", isOn: Binding(get: { flag("cheat." + ch.id, ch.enabled) }, set: { on in toggleCheat(ch.id, on) }))
                        .toggleStyle(LauncherSwitchStyle()).labelsHidden().accessibilityLabel(ch.name)
                        .accessibilityIdentifier("launch.cheat." + ch.id)
                        .disabled(!ch.ok || cheatsHeld)
                }
            }
        case "text":
            let option = options[item.id]
            CardRow(title, detail: item.detail(lang)) {
                TextField("192.168.1.20", text: Binding(get: { option?.value as? String ?? "" }, set: { value in
                    options[item.id] = LaunchOption(["available": true, "value": value])
                }))
                .textFieldStyle(.roundedBorder).frame(width: 150).accessibilityLabel(title)
                .accessibilityIdentifier("launch." + item.id)
                .onSubmit { submit { await load([item.id: options[item.id]?.value as? String ?? ""]) } }
                .disabled(held)
                Button(t("input.save")) {
                    submit { await load([item.id: options[item.id]?.value as? String ?? ""]) }
                }.controllerButtonStyle(LauncherSecondaryButtonStyle()).disabled(held)
            }
        case "mods":
            CardRow(title, detail: modsNote(item)) {
                HStack(spacing: 10) {
                    ModHelpButton(text: t("mods.help"), label: t("mods.help.label"), id: "launch.mods.help")   // mod 格式说明（11-17 维护者：玩家不知道支持什么、去哪找）
                    Button(t("display.mods.import")) { importMods() }.controllerButtonStyle(LauncherSecondaryButtonStyle())
                        .controllerID("launch.mods.import").disabled(held)
                }
            }
            ForEach(mods.items) { m in
                CardRow("  " + m.id, detail: t("display.mods.files").replacingOccurrences(of: "{0}", with: String(m.files))
                            .replacingOccurrences(of: "{1}", with: ByteCountFormatter.string(fromByteCount: m.bytes, countStyle: .file))) {
                    HStack(spacing: 10) {
                        Button(t("display.mods.remove")) { submit { await load(nil, modsRemove: [m.id]) } }.controllerButtonStyle(LauncherSecondaryButtonStyle())
                            .controllerID("launch.mods.remove." + m.id).disabled(held)
                        Toggle("", isOn: Binding(get: { flag("mod." + m.id, m.enabled) }, set: { on in submit(["mod." + m.id: on]) { await load(nil, modsEnable: [m.id: on]) } }))
                            .toggleStyle(LauncherSwitchStyle()).labelsHidden().accessibilityLabel(m.id)
                            .accessibilityIdentifier("launch.mods.toggle." + m.id).disabled(held)
                    }
                }
            }
        case "choice":
            let option = options[item.id]
            // 只在特定游戏出现的选项（zeldaOnly：如「联机模式 → 塞尔达专用」只给《旷野之息》）：别的游戏下拉里不列，这里判断「是不是这款」
            let current = value(item.id) as? String, picked = item.options.first { $0.value == current }
            let said = !(option?.reason ?? "").isEmpty ? loc.backend(option?.reason ?? "") : option?.note[lang] ?? picked?.detail(lang) ?? item.detail(lang)
            CardRow(title, detail: option?.recommended == true ? t("display.recommended") + (said.isEmpty ? "" : " · " + said) : said) {
                LauncherDropdown(options: item.options.filter { o in
                    // 塞尔达专用选项只在这款《旷野之息》里出现（插件描述符在 = 有这款的合作联机插件）；其他游戏不列，已选过的照旧显示
                    if o.value == "zelda" && plugins.isEmpty && o.value != current { return false }
                    return option?.choices.map { $0.contains(o.value) || o.value == current } ?? true
                }.map { ($0.value, $0.label[lang] ?? $0.value) },
                                 selection: current ?? "", label: title,
                                 disabledOptions: Set(option?.blocked ?? [])) { v in submit(["opt." + item.id: v]) { await load([item.id: v]) } }
                .controllerID("launch." + item.id)
                .disabled(option?.available != true || held)
            }
        default:
            let option = options[item.id], state = stateLine(item.id)
            CardRow(title, detail: option?.available == false ? loc.backend(option?.reason ?? "") : item.detail(lang), detail2: state?.text ?? "") {
                if let key = state?.reenable {
                    Button(t("sgrade.state.reenable")) { submit { await reenable(key) } }.controllerButtonStyle(LauncherSecondaryButtonStyle())
                        .accessibilityIdentifier("launch." + item.id + ".reenable").disabled(held)
                } else if option?.hidden != true {   // 包里没有这一类的补丁：只写为什么，不给开关
                    Toggle("", isOn: Binding(get: { value(item.id) as? Bool ?? false }, set: { on in submit(["opt." + item.id: on]) { await load([item.id: on]) } }))
                        .toggleStyle(LauncherSwitchStyle()).labelsHidden().accessibilityLabel(title)
                        .accessibilityIdentifier("launch." + item.id)
                        .disabled(option?.available != true || held)
                }
            }
        }
    }

    /// 满屏 / 60 帧那一行的状态句（SGradeStateText，定稿表）；其余设置项没有
    private func stateLine(_ id: String) -> (text: String, reenable: String?)? {
        let cat = id == "widescreen" ? "widescreen" : id == "fps60" ? "fps" : ""
        guard !cat.isEmpty, let s = sgrade[cat] else { return nil }
        return SGradeStateText.line(cat: cat, catName: t("export.sgrade.cat." + cat), s, t: t,
                                    date: { $0.formatted(Date.FormatStyle(date: .abbreviated, time: .omitted).locale(Locale(identifier: lang))) },
                                    backend: { loc.backend($0) })
    }
    private func reenable(_ key: String) async {
        do { try await model.sgradeReenable(gameID, key: key) } catch { failure = (error as? JobClientError)?.message ?? error.localizedDescription }
        await load(nil)
    }

    /// 选项现在该画的值：正在存的先照玩家选的，否则作业层回的
    private func value(_ id: String) -> Any? { shown["opt." + id] ?? options[id]?.value }
    private func flag(_ key: String, _ stored: Bool) -> Bool { shown[key] as? Bool ?? stored }

    /// 一次改动：画面先照改（shown），作业层按点的顺序一件件存（同一份设置文件，不并发写）；别的控件照常能点。
    /// 整队存完才清掉 shown、全按作业层回的画——中途回来的结果不会把还在排队的开关弹回去；存失败也是在这时退回原值（failure 那行写原因）。
    private func submit(_ show: [String: Any] = [:], _ work: @escaping @MainActor () async -> Void) {
        settingsWrites += 1
        shown.merge(show) { $1 }
        inflight += 1
        let previous = queue
        queue = Task { @MainActor in
            await previous?.value
            await work()
            inflight -= 1
            if inflight == 0 { shown = [:] }
        }
    }

    /// 每条写清来源与作者（维护者 11-12：每条在游戏内和启动器里写清作者和来源库）；版本不对写原因；运行中写 Cheats.cs 的状态
    private func cheatDetail(_ ch: LaunchCheat) -> String {
        if !ch.ok { return loc.backend(ch.reason) }
        var parts = [ch.fromLibrary ? t("display.cheats.library").replacingOccurrences(of: "{0}", with: ch.repo + (ch.license.isEmpty ? "" : "（\(ch.license)）"))
                                    : t("display.cheats.player")]
        if !ch.author.isEmpty { parts.append(t("display.cheats.author").replacingOccurrences(of: "{0}", with: ch.author)) }
        if !ch.status.isEmpty { parts.append(ch.status) }
        if ch.fixed { parts.append(t("display.cheats.fixedAddress")) }
        return parts.joined(separator: " · ")
    }

    /// 打开玩家分享、未验证的条目前提示一句（可能坏存档），不拦：玩家点「仍然打开」照开
    private func toggleCheat(_ id: String, _ on: Bool) {
        guard !cheatsHeld else { return }
        if on, cheats.first(where: { $0.id == id })?.shared == true {
            pendingSharedCheat = id
        } else {
            submit(["cheat." + id: on]) { await load(nil, cheats: [id: on]) }
        }
    }

    /// 刚导入的说明（导入了哪几份、哪些没收及原因，作业层 mods.import_paths notes）优先，否则定义表的说明
    private func modsNote(_ item: GameSettingItem) -> String {
        let said = (mods.imported.isEmpty ? [] : [t("display.mods.imported").replacingOccurrences(of: "{0}", with: mods.imported.joined(separator: loc.t("s2arm.punct.list")))])
            + mods.notes.map { loc.backend($0) }
        return said.isEmpty ? item.detail(lang) : said.joined(separator: "\n")
    }

    /// 选 zip 或文件夹（可多选），交作业层找 romfs、存进这款游戏文件夹的 mods/
    private func importMods() {
        let panel = NSOpenPanel()
        panel.allowsMultipleSelection = true; panel.canChooseDirectories = true; panel.canChooseFiles = true
        panel.allowedContentTypes = [.zip, .folder]
        guard LauncherWindowPresenter.current.runPanel(panel) == .OK, !panel.urls.isEmpty else { return }
        let paths = panel.urls.map(\.path)
        submit { await load(nil, modsImport: paths) }
    }

    /// 缺省勾不勾「分享给其他玩家」（维护者定，改这一行；同 pack/jobs/cheats.py SHARE_DEFAULT、iOS kS2ACheatsShareDefault）。玩家上次的选择记在 App 级
    static let shareDefault = false   // 11-15 维护者「金手指分享缺省不勾」
    private func importCheats() {
        let panel = NSOpenPanel()
        panel.allowsMultipleSelection = true; panel.canChooseDirectories = false
        panel.allowedContentTypes = [.plainText]
        // 玩家分享（11-15）：勾了就把这次导入的金手指原文 + 游戏版本传给我们（diag.s2arm.com/v1/cheats），收进补丁库「玩家分享」，别的玩家出包时带上
        let box = NSButton(checkboxWithTitle: t("display.cheats.share"), target: nil, action: nil)
        box.state = (UserDefaults.standard.object(forKey: "S2ACheatsShare") as? Bool ?? Self.shareDefault) ? .on : .off
        box.toolTip = t("display.cheats.share.note"); box.setAccessibilityIdentifier("launch.cheats.share")
        let note = NSTextField(wrappingLabelWithString: t("display.cheats.share.note")); note.font = .systemFont(ofSize: NSFont.smallSystemFontSize); note.textColor = .secondaryLabelColor
        let stack = NSStackView(views: [box, note]); stack.orientation = .vertical; stack.alignment = .leading; stack.edgeInsets = NSEdgeInsets(top: 8, left: 12, bottom: 8, right: 12)
        stack.widthAnchor.constraint(equalToConstant: 460).isActive = true
        panel.accessoryView = stack; panel.isAccessoryViewDisclosed = true
        guard LauncherWindowPresenter.current.runPanel(panel) == .OK, !panel.urls.isEmpty else { return }
        let paths = panel.urls.map(\.path), share = box.state == .on
        UserDefaults.standard.set(share, forKey: "S2ACheatsShare")
        submit { await load(nil, cheatsImport: paths, cheatsShare: share) }
    }

    // MARK: - 按款联机插件（U1/U2）

    private func syncCoop(_ p: LaunchPlugin, force: Bool = false) {
        coopArmed = p.configured && p.enabled   // 「启用联机配置」= 有常驻配置且没被关掉；关掉后仍保留配置供再次打开
        coopDuel = p.duel
        coopRules = Self.boolRuleKeys.reduce(into: [:]) { out, key in out[key] = (p.rules[key] ?? Self.ruleDefaults[key] ?? 0) == 1 }
        coopRulesExtra = ["revive": p.rules["revive"] ?? 0, "respawn": p.rules["respawn"] ?? 0,
                          "enemy_hp": p.rules["enemy_hp"] ?? 0]
        coopRemember = p.remembered
        // 没填过角色就按有没有对端地址猜：有 = 加入房间，没有 = 创建房间
        let savedRole = p.role == "host" || p.role == "join" ? p.role : (p.peer.isEmpty ? "host" : "join")
        if coopRole != savedRole && !coopTouched { coopRole = savedRole }
        coopSavedCode = p.hasCode
        if force || !coopTouched {
            coopPeer = p.peer
            coopName = p.name
            coopTouched = false
        }
    }

    /// 房规键与 runtime/src/s2a_coop_config.c 的缺省值一致：0/1 的开关走 Toggle，其余三档走 Picker。
    static let boolRuleKeys = ["pvp", "story", "world", "liveworld", "lwhits", "prog", "inv", "rupees", "hostsave"]
    static let ruleDefaults: [String: Int] = ["pvp": 1, "story": 1, "world": 1, "liveworld": 0, "lwhits": 1,
                                              "revive": 0, "respawn": 0, "enemy_hp": 0,
                                              "prog": 0, "inv": 0, "rupees": 0, "hostsave": 0]

    /// 房规行的中文兜底（英文等界面走 Localizable / l10n，缺译文时落到这里）。
    static func ruleLabel(_ key: String) -> String {
        switch key {
        case "pvp": return "玩家之间可以互相伤害"
        case "story": return "共享剧情"
        case "world": return "同步世界（机关、敌人、掉落）"
        case "liveworld": return "菜单里的世界照常运行"
        case "lwhits": return "在菜单里也会被队友打"
        case "prog": return "共享进度"
        case "inv": return "共享背包"
        case "rupees": return "共享卢比"
        case "hostsave": return "存档以房主为准"
        default: return key
        }
    }

    static func ruleDetail(_ key: String) -> String {
        switch key {
        case "world": return "关掉后机关、敌人和掉落不再互相同步"
        case "liveworld", "lwhits": return "只在共享世界中生效"
        case "prog", "inv", "rupees", "hostsave": return "默认关；开后多人共用同一份，请先备份存档"
        default: return ""
        }
    }

    static func reviveDetail(_ mode: Int) -> String {
        switch mode {
        case 1, 3: return "倒计时内等队友来救；救援输入还没接，目前只会通告"
        case 2: return "一人倒下，全队一起结束"
        default: return "和单机一样，倒下即结束"
        }
    }

    /// 交给作业层的房规：开关项折回 0/1，多档位原值。房间码留空且已存过时传空串，作业层按「沿用已存」处理。
    private func coopRulesPayload() -> [String: Int] {
        var out = Self.boolRuleKeys.reduce(into: [:]) { dict, key in dict[key] = (coopRules[key] ?? false) ? 1 : 0 }
        for (key, value) in coopRulesExtra { out[key] = value }
        return out
    }

    /// 塞尔达专用下面的说明：不能用时先说为什么（作业层的原句），再写配置存到哪里
    private func coopDetail(_ p: LaunchPlugin) -> String {
        if !p.disabledText.isEmpty { return loc.backend(p.disabledText) }
        if !p.available { return unavailableDetail(p) }
        if p.buildUnknown { return t("settings.coop.buildUnknown", fallback: "库里没有这款的包版本：按 1.9.0 的联机约定配置，起局时按实际构建校验") }
        if !p.entranceID.isEmpty {   // 入口补丁开着 = 起局时 VFR 会跳到联机代码；没开就明说联机不会开始
            let name = p.entranceName.isEmpty ? "coop.pchtxt" : p.entranceName
            return p.entranceOn ? t("settings.coop.entrance.on", fallback: "联机入口补丁已打开（{0}）").replacingOccurrences(of: "{0}", with: name)
                                : t("settings.coop.entrance.off", fallback: "联机入口补丁没打开（{0}）").replacingOccurrences(of: "{0}", with: name)
        }
        return t("settings.coop.footnote", fallback: "地址、房间码、昵称存在这款游戏文件夹里，之后每次启动都按它联机；点「完成」保存")
    }

    /// 入口补丁（VFR→跳板）一行：开关直接写这款的补丁选择（communitySave 的 patches），开着才能把游戏入口接到联机代码
    private func applyEntrance(_ raw: Any?) {
        let e = raw as? [String: Any] ?? [:]
        entranceHas = !(e["id"] as? String ?? "").isEmpty
        entranceID = e["id"] as? String ?? ""
        entranceName = e["name"] as? String ?? "coop.pchtxt"
        if !entranceTouched { entranceEnabled = e["enabled"] as? Bool ?? false }
        entranceTouched = false
    }

    @ViewBuilder private var entranceRow: some View {
        let on = entranceEnabled
        let name = entranceName
        CardRow(t("settings.coop.entrance", fallback: "联机入口补丁"), detail: on
                ? t("settings.coop.entrance.on", fallback: "已打开（{0}）：起局时把游戏入口接到联机代码").replacingOccurrences(of: "{0}", with: name)
                : t("settings.coop.entrance.off", fallback: "没打开（{0}）：打开后起局才会联机").replacingOccurrences(of: "{0}", with: name)) {
            Toggle("", isOn: Binding(get: { on }, set: { v in
                entranceTouched = true
                entranceEnabled = v
                // 走联机配置自己的保存（coopConfigure 的 entrance）：communitySave 的 graphics 只认已经打进包的补丁，
                // 入口补丁还没进包时会被它判「这款游戏没有这个补丁」。
                submit {
                    do {
                        let result = try await model.saveJob("coopConfigure", gameID: gameID, extra: ["entrance": v])
                        if let e = result["entrance"] { applyEntrance(e) }
                        coopNote = ""
                    } catch {
                        coopNote = (error as? JobClientError)?.message ?? error.localizedDescription
                        entranceEnabled = !v
                    }
                }
            }))
            .toggleStyle(LauncherSwitchStyle()).labelsHidden().accessibilityLabel(t("settings.coop.entrance", fallback: "联机入口补丁"))
            .accessibilityIdentifier("launch.coop.entrance")
            .disabled(held)
        }
    }

    private func unavailableDetail(_ p: LaunchPlugin) -> String {
        if p.reason == "build_mismatch" {
            return t("settings.coop.mismatch", fallback: "需要匹配版本：需要 {0}，当前 {1}").replacingOccurrences(of: "{0}", with: p.buildRequired)
                .replacingOccurrences(of: "{1}", with: p.buildActual)
        }
        return t("settings.coop.unavailable", fallback: "联机插件当前不可用")
    }

    private func legacyDetail(_ p: LaunchPlugin) -> String {
        t("settings.coop.legacy", fallback: "发现旧联机配置：{0} / {1}；只导入地址和昵称，不导入房间码。").replacingOccurrences(of: "{0}", with: p.legacyPeerMasked.isEmpty ? "-" : p.legacyPeerMasked)
            .replacingOccurrences(of: "{1}", with: p.legacyNameMasked.isEmpty ? "-" : p.legacyNameMasked)
    }

    /// 二选一按钮（选中那枚用主按钮样式）：两种样式类型不同，不能用 ?: 选，包一层
    @ViewBuilder private func roleButton(_ role: String, id: String, disabled: Bool, action: @escaping () -> Void) -> some View {
        let title = role == "host" ? t("settings.coop.host", fallback: "创建房间") : t("settings.coop.join", fallback: "加入房间")
        if coopRole == role {
            Button(title, action: action).controllerButtonStyle(LauncherPrimaryButtonStyle(fill: true)).controllerID(id)
                .accessibilityIdentifier(id).disabled(disabled)
        } else {
            Button(title, action: action).controllerButtonStyle(LauncherSecondaryButtonStyle()).controllerID(id)
                .accessibilityIdentifier(id).disabled(disabled)
        }
    }

    /// 切「创建房间 / 加入房间」：立刻记住角色（不打勾也记），已预约的照旧预约
    private func pickRole(_ role: String) {
        guard coopRole != role else { return }
        coopRole = role
        coopTouched = true
        var payload: [String: Any] = ["role": role, "remember": coopRemember,
                                      "peer": coopPeer.trimmingCharacters(in: .whitespacesAndNewlines),
                                      "name": coopName.trimmingCharacters(in: .whitespacesAndNewlines)]
        if role == "host" { payload["peer"] = "" }
        if coopArmed, !coopCode.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty { payload["arm"] = true; payload["code"] = coopCode.trimmingCharacters(in: .whitespacesAndNewlines) }
        submit {
            do {
                let updated = try await model.launchSettingsFull(gameID, coop: payload).6
                plugins = updated
                if let p = updated.first { syncCoop(p, force: true) }
            } catch {
                coopNote = (error as? JobClientError)?.message ?? error.localizedDescription
            }
        }
    }

    private func coopPayload(enabled: Bool? = nil) -> [String: Any] {
        var payload: [String: Any] = ["role": coopRole, "peer": coopPeer.trimmingCharacters(in: .whitespacesAndNewlines),
                                      "code": coopCode, "name": coopName.trimmingCharacters(in: .whitespacesAndNewlines)]
        if coopRole == "host" { payload["peer"] = "" }
        payload["enabled"] = enabled ?? coopArmed
        payload["duel"] = coopDuel
        payload["rules"] = coopRulesPayload()
        return payload
    }

    /// 常驻保存（作业 coopConfigure → coop-mac.json）：不用先打勾，也不消费即删；失败时把作业层原句显示在开关下面
    private func persistCoop(enabled: Bool? = nil, then: (() -> Void)? = nil) {
        let payload = coopPayload(enabled: enabled)
        guard coopPlugin != nil else { return }
        submit {
            do {
                let result = try await model.saveJob("coopConfigure", gameID: gameID, extra: ["coop": payload])
                if let rows = result["plugins"] {
                    plugins = LaunchPlugin.list(rows)
                    if let p = plugins.first { syncCoop(p, force: true) }
                }
                if let e = result["entrance"] { applyEntrance(e) }
                coopNote = ""
                coopCode = ""
                coopDismissArmed = true
            } catch {
                coopNote = (error as? JobClientError)?.message ?? error.localizedDescription
                coopDismissArmed = false
                if let p = plugins.first { coopArmed = p.configured && p.enabled }
            }
            then?()
        }
    }

    /// 点「完成」：塞尔达专用时先把联机配置存好再关页。保存失败时留在页面上（作业层原句在 coopNote 里），
    ///   不能一边报错一边关页——玩家会以为已经存上了。
    private func done() {
        if (value("ldnMode") as? String) == "zelda", coopPlugin != nil {
            coopDismissArmed = false
            persistCoop(then: { if coopDismissArmed { dismiss() } })
        } else {
            dismiss()
        }
    }

    /// 旧联机配置的导入 / 跳过（legacy）：导入把地址、昵称带进常驻配置
    private func saveCoop(arm: Bool, payloadExtra: [String: Any]? = nil) {
        guard let extra = payloadExtra else { return }
        submit {
            do {
                let updated = try await model.launchSettingsFull(gameID, coop: extra).6
                plugins = updated
                if let p = updated.first { syncCoop(p, force: true) }
            } catch {
                coopNote = (error as? JobClientError)?.message ?? error.localizedDescription
            }
        }
    }

    @ViewBuilder private func coopInline(_ plugin: LaunchPlugin) -> some View {
        // 创建房间 / 加入房间：开房由本机当房主（不需要对端地址），加入要填房主地址；角色按款记着，下次打开照旧
        CardRow(t("settings.coop.role", fallback: "房间方式"), detail: coopRole == "host"
                ? t("settings.coop.role.host.detail", fallback: "由本机开房，队友填这台电脑的地址加入")
                : t("settings.coop.role.join.detail", fallback: "加入队友开的房间，填写房主地址")) {
            HStack(spacing: 8) {
                roleButton("host", id: "launch.coop." + plugin.pluginID + ".host", disabled: held || !plugin.available) { pickRole("host") }
                roleButton("join", id: "launch.coop." + plugin.pluginID + ".join", disabled: held || !plugin.available) { pickRole("join") }
            }
        }
        CardDivider()
        CardRow(t("settings.coop.arm", fallback: "启用联机配置"), detail: coopDetail(plugin)) {
            Toggle("", isOn: Binding(get: { coopArmed }, set: { on in
                coopTouched = true
                coopArmed = on
                // 改开关不等「完成」：开 = 立刻按当前填写保存；关 = 保存成关闭（配置还在，下次可再开）
                persistCoop(enabled: on)
            }))
            .toggleStyle(LauncherSwitchStyle()).labelsHidden().accessibilityLabel(t("settings.coop.arm", fallback: "下次启动时加入"))
            .accessibilityIdentifier("launch.coop." + plugin.pluginID + ".arm")
            .disabled(!plugin.available || held)
        }
        if coopRole == "join" {
        CardDivider()
        CardRow(t("settings.coop.peer", fallback: "房主地址"), stacked: true) {
            TextField("192.168.1.20:47000", text: Binding(get: { coopPeer }, set: { coopPeer = $0; coopTouched = true }))
                .textFieldStyle(.roundedBorder).frame(width: 220)
                .accessibilityLabel(t("settings.coop.peer", fallback: "房主地址")).accessibilityIdentifier("launch.coop." + plugin.pluginID + ".peer")
                .onSubmit { saveCoop(arm: coopArmed) }
                .disabled(held || !plugin.available)
        }
        }
        CardDivider()
        CardRow(t("settings.coop.code", fallback: "房间码"), stacked: true) {
            SecureField(coopSavedCode && coopCode.isEmpty ? t("settings.coop.code.kept", fallback: "已保存，留空表示沿用") : t("settings.coop.code", fallback: "房间码"),
                        text: Binding(get: { coopCode }, set: { coopCode = $0; coopTouched = true }))
                .textFieldStyle(.roundedBorder).frame(width: 220)
                .accessibilityLabel(t("settings.coop.code", fallback: "房间码")).accessibilityIdentifier("launch.coop." + plugin.pluginID + ".code")
                .onSubmit {
                    if !coopArmed { coopArmed = true }
                    saveCoop(arm: true)
                }
                .disabled(held || !plugin.available)
        }
        CardDivider()
        // 房规只对开房一方生效（加入房间时以房主声明为准）；这里照玩家选择存下，起局时由启动器写进本局配置。
        CardRow(t("settings.coop.duel", fallback: "独立决斗"), detail: t("settings.coop.duel.detail", fallback: "两边都打开才会开始决斗（走单独的 47001 端口）。实验功能：只记录比分，游戏里还没有决斗界面")) {
            Toggle("", isOn: Binding(get: { coopDuel }, set: { coopDuel = $0; coopTouched = true }))
                .toggleStyle(LauncherSwitchStyle()).labelsHidden()
                .accessibilityLabel(t("settings.coop.duel", fallback: "独立决斗")).accessibilityIdentifier("launch.coop." + plugin.pluginID + ".duel")
                .disabled(held || !plugin.available)
        }
        if coopRole == "host" {
            ForEach(Self.boolRuleKeys, id: \.self) { key in
                CardDivider()
                CardRow(t("settings.coop.rule." + key, fallback: Self.ruleLabel(key)), detail: Self.ruleDetail(key)) {
                    Toggle("", isOn: Binding(get: { coopRules[key] ?? false }, set: { coopRules[key] = $0; coopTouched = true }))
                        .toggleStyle(LauncherSwitchStyle()).labelsHidden()
                        .accessibilityLabel(t("settings.coop.rule." + key, fallback: Self.ruleLabel(key)))
                        .accessibilityIdentifier("launch.coop." + plugin.pluginID + ".rule." + key)
                        .disabled(held || !plugin.available)
                }
            }
            CardDivider()
            CardRow(t("settings.coop.rule.revive", fallback: "倒地处理"), detail: Self.reviveDetail(coopRulesExtra["revive"] ?? 0)) {
                Picker("", selection: Binding(get: { coopRulesExtra["revive"] ?? 0 }, set: { coopRulesExtra["revive"] = $0; coopTouched = true })) {
                    Text(t("settings.coop.rule.revive.0", fallback: "正常 Game Over")).tag(0)
                    Text(t("settings.coop.rule.revive.1", fallback: "限时等队友救")).tag(1)
                    Text(t("settings.coop.rule.revive.2", fallback: "一起倒下")).tag(2)
                    Text(t("settings.coop.rule.revive.3", fallback: "限时救援，失败一起倒下")).tag(3)
                }.labelsHidden().accessibilityIdentifier("launch.coop." + plugin.pluginID + ".rule.revive").disabled(held || !plugin.available)
            }
            CardDivider()
            CardRow(t("settings.coop.rule.enemy_hp", fallback: "敌人生命加成"), detail: t("settings.coop.rule.enemy_hp.detail", fallback: "每多一位玩家，敌人生命的加成百分比；0 = 不加")) {
                Stepper("\(coopRulesExtra["enemy_hp"] ?? 0)%", value: Binding(get: { coopRulesExtra["enemy_hp"] ?? 0 }, set: { coopRulesExtra["enemy_hp"] = max(0, min(400, $0)); coopTouched = true }), in: 0...400, step: 50)
                    .frame(width: 120).accessibilityIdentifier("launch.coop." + plugin.pluginID + ".rule.enemy_hp").disabled(held || !plugin.available)
            }
        }
        CardDivider()
        CardRow(t("settings.coop.name", fallback: "昵称"), stacked: true) {
            HStack(spacing: 12) {
                TextField(t("settings.coop.name", fallback: "昵称"), text: Binding(get: { coopName }, set: { coopName = $0; coopTouched = true }))
                    .textFieldStyle(.roundedBorder).frame(width: 220)
                    .accessibilityLabel(t("settings.coop.name", fallback: "昵称")).accessibilityIdentifier("launch.coop." + plugin.pluginID + ".name")
                    .onSubmit { saveCoop(arm: coopArmed) }
                    .disabled(held || !plugin.available)
                Toggle(t("settings.coop.remember", fallback: "记住地址和昵称"), isOn: Binding(get: { coopRemember }, set: { coopRemember = $0; coopTouched = true }))
                    .toggleStyle(LauncherSwitchStyle())
                    .accessibilityIdentifier("launch.coop." + plugin.pluginID + ".remember")
                    .disabled(held || !plugin.available)
            }
        }
        if plugin.legacyAvailable {
            CardDivider()
            CardRow(t("settings.coop.legacy", fallback: "发现旧联机配置：{0} / {1}；只导入地址和昵称，不导入房间码。"), detail: legacyDetail(plugin), stacked: true) {
                HStack(spacing: 10) {
                    Button(t("settings.coop.import", fallback: "导入")) { saveCoop(arm: false, payloadExtra: ["migrate": "import"]) }
                        .controllerButtonStyle(LauncherSecondaryButtonStyle()).controllerID("launch.coop." + plugin.pluginID + ".import")
                    Button(t("settings.coop.skip", fallback: "跳过")) { saveCoop(arm: false, payloadExtra: ["migrate": "skip"]) }
                        .controllerButtonStyle(LauncherSecondaryButtonStyle()).controllerID("launch.coop." + plugin.pluginID + ".skip")
                }
            }
        }
        if !coopNote.isEmpty {
            CardDivider()
            CardRow("", detail: coopNote) { EmptyView() }
        }
    }

    private func watchCheats(in directory: URL?) async {
        var seen = LaunchCheatFiles(in: directory)
        if !loaded { await load(nil) }
        guard let directory else { return }
        while !Task.isCancelled {
            do { try await Task.sleep(for: .milliseconds(500)) } catch { return }
            guard loaded, inflight == 0, !cheatsHeld else { continue }
            let current = LaunchCheatFiles(in: directory)
            guard current != seen else { continue }
            let writes = settingsWrites
            // 只刷新金手指栏；较早发出的读回不能覆盖玩家已提交的较新修改。
            guard let result = try? await model.launchSettingsAll(gameID),
                  !Task.isCancelled, settingsWrites == writes else { continue }
            cheats = result.2
            cheatsReason = result.3
            seen = current
        }
    }

    private func load(_ change: [String: Any]?, patches change2: [String: Bool]? = nil, cheats change3: [String: Bool]? = nil, cheatsImport: [String]? = nil, cheatsShare: Bool? = nil,
                      modsImport: [String]? = nil, modsRemove: [String]? = nil, modsEnable: [String: Bool]? = nil) async {
        do {
            if items.isEmpty { items = try GameSettingsSpec.macItems() }
            (options, patches, cheats, cheatsReason, sgrade, mods, plugins) = try await model.launchSettingsFull(gameID, change: change, patches: change2, cheats: change3, cheatsImport: cheatsImport, cheatsShare: cheatsShare,
                                                                                                       modsImport: modsImport, modsRemove: modsRemove, modsEnable: modsEnable,
                                                                                                       entrance: { index in applyEntrance(index) })
            if let p = plugins.first { syncCoop(p) }   // 每次重读都把「配置里有没有、角色」对齐（开关状态也要跟着配置走）
            failure = nil; loaded = true
        } catch {
            failure = (error as? JobClientError)?.message ?? error.localizedDescription
        }
    }
}

/// 开局时的崩溃通知（11-13 维护者改定：不问）：上次开着 X、Y 时游戏退出了，作业层已当场关掉（pack/jobs/cheats.py note_crash），这里只告诉玩家关了哪几条、可去启动设置重开
struct CrashPrompt: Identifiable {
    let id = UUID()
    let game: GameSummary
    let uiLanguage: String?
    let names: [String]
    static let fpsName = "\u{1}fps"   // 帧率补丁那条的占位名，显示时换成界面语言的「帧率」（export.sgrade.cat.fps）
    static let fullscreenName = "\u{1}fs"   // 满屏开关那条的占位名，显示时换成「满屏」（export.sgrade.cat.widescreen）
}

struct CrashPromptHost: View {
    @ObservedObject var model: RaynexLauncherModel
    @EnvironmentObject var loc: Localizer
    private func t(_ id: String) -> String { BackendText.launcherText(id, language: loc.lang.sharedCode) }
    var body: some View {
        let p = model.crashPrompt
        Color.clear.frame(width: 0, height: 0)
            .alert(t("crash.cheats.title"),
                   isPresented: Binding(get: { model.crashPrompt != nil }, set: { if !$0, model.crashPrompt?.id == p?.id { model.crashPrompt = nil } })) {
                Button(t("crash.cheats.ok"), role: .cancel) { model.crashPrompt = nil }
            } message: {
                Text(t("crash.cheats.body").replacingOccurrences(of: "{0}", with: (p?.names ?? []).map { $0 == CrashPrompt.fpsName ? t("export.sgrade.cat.fps") : $0 == CrashPrompt.fullscreenName ? t("export.sgrade.cat.widescreen") : $0 }.joined(separator: loc.t("s2arm.punct.list"))))
            }
    }
}
