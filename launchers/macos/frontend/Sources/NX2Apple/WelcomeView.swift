// S2Arm（不是上游文件）：游戏库还是空的时候的欢迎页，同时就是环境检查（11-08 维护者：不做卡片引导，玩家照着做就行）。
// 准备这台 Mac → 添加游戏 → 放入密钥（只有 NSP / XCI 要）；首次导入后可一键出包，已有游戏时随时回库。
// 当前步骤提供唯一主操作；已有游戏时可从底部次按钮回库。下载进度和操作就在对应工具的说明下方。
// 工具来自 preflight 作业（model.checks），只列要玩家动手的；文案在共享规格 launcher.items（welcome.*）。
// 回到 App 自动重查；还没装 Xcode 时每 5 秒看一眼，装好了 Metal / iOS 组件那两行自动亮起，玩家不用点「重新检查」。
import AppKit
import SwiftUI
import UniformTypeIdentifiers
import NXCore
import NXModel
import NXLauncher
import RaynexAppleAdapter

struct WelcomeView: View {
    @ObservedObject var model: RaynexLauncherModel
    @EnvironmentObject var loc: Localizer

    private enum Step: Int { case mac, games, keys }

    private struct Tool: Identifiable {
        enum State { case ok, needs(ToolCheck), waiting }
        let id: String, symbol: String, name: String, what: String, meta: String, state: State
        var isOK: Bool { if case .ok = state { return true }; return false }
    }

    private static let appleTools: Set<String> = ["xcode", "metal", "ios_platform", "apple_team"]   // 检查项稳定 id（剃刀 M11）

    private var language: String { loc.lang.sharedCode }
    private func w(_ id: String) -> String { BackendText.launcherText("welcome." + id, language: language) }

    /// 长介绍句里的设备名窄窗时不拆到两行（同 Windows WelcomePage.KeepTogether，两端同一张词表）：词里的空格换成不断行空格，
    ///   相邻两个非 ASCII 字之间插 U+2060（WORD JOINER，零宽、不画）——中日文本来逐字可断，「安卓手机」会断成「安卓 / 手机」
    static let deviceTerms = ["iPhone / iPad", "安卓手机", "安卓手機", "Android スマホ", "Android phones", "Android phone",
                              "téléphones Android", "téléphone Android", "teléfonos Android", "teléfono Android"]
    static func keepTogether(_ text: String) -> String {
        deviceTerms.reduce(text) { out, term in
            var glued = ""
            for c in term {
                if c == " " { glued.append("\u{00A0}"); continue }
                if let last = glued.last, last != "\u{00A0}", !last.isASCII, !c.isASCII { glued.append("\u{2060}") }
                glued.append(c)
            }
            return out.replacingOccurrences(of: term, with: glued)
        }
    }
    private func check(_ id: String) -> ToolCheck? { model.checks.first { $0.id == id } }

    private var macReady: Bool { model.welcomeEnvironmentReady }   // 只差 Xcode / Metal 也往下走：它们只在出 iPhone / Mac 包时用（下面那两行写明）
    private var keysReady: Bool { model.keysReady == true && !model.keysRejected }
    private var chosenGame: GameSummary? { model.welcomeGame }
    private var gamesChosen: Bool { !model.pendingImport.isEmpty || chosenGame != nil }
    private var keysSettled: Bool { keysReady || chosenGame != nil }
    private var current: Step { !macReady ? .mac : !gamesChosen ? .games : .keys }
    private func isDone(_ s: Step) -> Bool {
        switch s { case .mac: return macReady; case .games: return gamesChosen; case .keys: return keysSettled }
    }
    private var xcodeNotInstalled: Bool { check("xcode")?.action == "appStoreXcode" && check("xcode")?.ok == false }

    /// Xcode 还没走完首次设置时，后端把「打开 Xcode」挂在 Metal 这一项上；对玩家这是 Xcode 的事。
    private var tools: [Tool] {
        let xcode = check("xcode"), metal = check("metal"), ios = check("ios_platform")
        let firstLaunch = metal?.action == "openXcode"
        let hasXcode = xcode?.ok == true || firstLaunch
        let xcodeState: Tool.State = firstLaunch ? .needs(metal!) : (xcode.map { $0.ok ? .ok : .needs($0) } ?? .waiting)
        let metalState: Tool.State = !hasXcode || firstLaunch ? .waiting : (metal.map { $0.ok ? .ok : .needs($0) } ?? .waiting)
        // 用自己的开发者证书时作业层不出 apple_team（推到 iPhone 不用 Apple ID）：查过了却没有这一项 = 不用做
        let appleState: Tool.State = !hasXcode || firstLaunch ? .waiting : (check("apple_team").map { $0.ok ? .ok : .needs($0) } ?? (model.checks.isEmpty ? .waiting : .ok))
        let iosState: Tool.State = !hasXcode || firstLaunch ? .waiting : (ios.map { $0.ok ? .ok : .needs($0) } ?? .waiting)
        return [
            Tool(id: "xcode", symbol: "hammer", name: w("tool.xcode.name"), what: w(firstLaunch ? "tool.xcode.open" : "tool.xcode.what"),
                 meta: firstLaunch ? "" : w("tool.xcode.meta"), state: xcodeState),
            Tool(id: "metal", symbol: "square.stack.3d.up", name: w("tool.metal.name"), what: w("tool.metal.what"), meta: w("tool.metal.meta"), state: metalState),
            Tool(id: "ios", symbol: "iphone", name: w("tool.ios.name"), what: w("tool.ios.what"), meta: w("tool.ios.meta"), state: iosState),
            Tool(id: "apple", symbol: "person.crop.circle", name: w("tool.apple.name"), what: w("tool.apple.what"), meta: "", state: appleState),
        ]
    }

    /// 苹果工具以外还没过的项（系统版本、游戏库放在云盘等）：不常见，照后端原话列出，不藏。
    private var otherFailing: [ToolCheck] {
        model.checks.filter { !$0.ok && !Self.appleTools.contains($0.id) && ($0.required(for: "prepare") || $0.required(for: "ipa")) }
    }

    /// 当前步骤里唯一配主按钮的那一项：第一个要动手的、且不是「只有 iPhone 才要」的。
    private var primaryToolID: String? {
        guard current == .mac else { return nil }
        return tools.first { t in if case .needs = t.state, t.id != "ios", t.id != "apple" { return true }; return false }?.id
    }

    var body: some View {
        GeometryReader { geometry in
            if geometry.size.width >= 1000 {
                HStack(spacing: 0) {
                    ScrollView {
                        intro(rightAligned: true)
                            .frame(maxWidth: .infinity, minHeight: geometry.size.height, alignment: .trailing)
                    }
                    ScrollView {
                        checklist
                            .padding(.vertical, 44).padding(.trailing, 48)
                            .frame(maxWidth: .infinity, minHeight: geometry.size.height, alignment: .leading)
                    }
                    .frame(width: min(560, geometry.size.width * 0.46))
                }
            } else {
                ScrollView {
                    VStack(alignment: .leading, spacing: 0) {
                        intro()
                        checklist.padding(.horizontal, 48).padding(.bottom, 44)
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                }
            }
        }
        .animation(.spring(response: 0.5, dampingFraction: 0.75), value: model.welcomeGame?.id)
        .background(alignment: .bottomLeading) {
            RadialGradient(colors: [LauncherPalette.cream.opacity(0.10), .clear], center: .bottomLeading, startRadius: 0, endRadius: 620)
                .allowsHitTesting(false)
        }
        .animation(.easeOut(duration: 0.28), value: current)
        .animation(.spring(response: 0.42, dampingFraction: 0.68), value: keysReady)
        .task(id: xcodeNotInstalled) {
            guard xcodeNotInstalled else { return }
            while !Task.isCancelled {
                try? await Task.sleep(nanoseconds: 5_000_000_000)
                let found = await Task.detached { XcodeLocator.detect() != nil }.value
                if found && !Task.isCancelled { model.checkEnvironment(); return }
            }
        }
        .onReceive(NotificationCenter.default.publisher(for: NSApplication.didBecomeActiveNotification)) { _ in
            if !model.busy { model.checkEnvironment() }
        }
    }

    /// 「还没有游戏库」是新玩家的常态（放密钥时自动建），不算错误。
    private var visibleLibraryError: String? {
        model.libraryError == LibraryProvider.noLibraryMessage ? nil : model.libraryError
    }

    private var checklist: some View {
        VStack(alignment: .leading, spacing: 0) {
            step(.mac, title: macReady ? w("step.mac.done") : w("step.mac.title"), last: false) { macContent }
            step(.games, title: gamesChosen ? w("step.games.done") : w("step.games.title"), last: false) { gamesContent }
            step(.keys, title: keysReady ? w("step.keys.done") : chosenGame != nil ? w("step.keys.notNeeded") : w("step.keys.title"), last: true) { keysContent }
            if let error = model.actionError(for: nil) ?? model.environmentError ?? visibleLibraryError {
                Text(loc.backend(error)).font(.manrope(12.5)).foregroundStyle(LauncherPalette.danger)
                    .fixedSize(horizontal: false, vertical: true).padding(.leading, 46).padding(.top, 14)
            }
            if macReady, model.welcomeGame != nil {
                Button(w("oneclick")) { model.oneClickExport() }
                    .controllerButtonStyle(LauncherPrimaryButtonStyle()).controllerID("welcome.oneclick")
                    .keyboardShortcut(.defaultAction).controllerShortcut(.rightTrigger).disabled(model.busy)
                    .padding(.leading, 46).padding(.top, 24)
                    .transition(.move(edge: .bottom).combined(with: .opacity))
            }
            Button(loc.t("library.enter")) { model.goToLibrary() }
                .controllerButtonStyle(LauncherSecondaryButtonStyle()).controllerID("welcome.library")
                .disabled(model.games.isEmpty)
                .padding(.leading, 46).padding(.top, macReady && model.welcomeGame != nil ? 12 : 24)
        }
    }

    // ---- 左：这是什么 ----

    private func intro(rightAligned: Bool = false) -> some View {
        VStack(alignment: rightAligned ? .trailing : .leading, spacing: 0) {
            journey.padding(.bottom, 34)
            Text(w("title")).font(.manrope(44, .heavy)).tracking(-1.4)
                .fixedSize(horizontal: false, vertical: true)
            Text(Self.keepTogether(w("lead"))).font(.manrope(16)).foregroundStyle(.secondary)
                .fixedSize(horizontal: false, vertical: true).padding(.top, 18)
            Text(w("soon") + " · " + loc.t("library.localNote"))
                .font(.manrope(13, .semibold)).foregroundStyle(LauncherPalette.cream.opacity(0.75))
                .fixedSize(horizontal: false, vertical: true).padding(.top, 24)
        }
        .multilineTextAlignment(rightAligned ? .trailing : .leading)
        .frame(maxWidth: .infinity, alignment: rightAligned ? .trailing : .leading)
        .padding(48)
    }

    /// 一眼看懂这个 App 干什么：手柄 → iPhone、Mac。
    private var journey: some View {
        HStack(spacing: 18) {
            Image(systemName: "gamecontroller").font(.system(size: 40, weight: .thin))
            Capsule().fill(LauncherPalette.cream.opacity(0.35)).frame(width: 56, height: 1)
            Image(systemName: "iphone").font(.system(size: 40, weight: .thin))
            Image(systemName: "laptopcomputer").font(.system(size: 40, weight: .thin))
        }
        .foregroundStyle(LauncherPalette.cream)
        .accessibilityHidden(true)
    }

    // ---- 右：三步 ----

    private func step<Content: View>(_ s: Step, title: String, last: Bool, @ViewBuilder content: () -> Content) -> some View {
        let done = isDone(s)
        let active = s == current
        return HStack(alignment: .top, spacing: 16) {
            VStack(spacing: 6) {
                ZStack {
                    Circle().fill(done ? LauncherPalette.ready : .clear)
                    Circle().strokeBorder(done ? .clear : (active ? LauncherPalette.cream : Color.white.opacity(0.18)), lineWidth: 1.5)
                    if done {
                        Image(systemName: "checkmark").font(.system(size: 13, weight: .bold)).foregroundStyle(.black)
                            .transition(.scale(scale: 0.3).combined(with: .opacity))
                    } else {
                        Text("\(s.rawValue + 1)").font(.manrope(14, .bold)).foregroundStyle(active ? LauncherPalette.cream : Color.secondary)
                    }
                }
                .frame(width: 30, height: 30)
                if !last { Rectangle().fill(Color.white.opacity(0.10)).frame(width: 1).frame(maxHeight: .infinity) }
            }
            VStack(alignment: .leading, spacing: 10) {
                HStack(spacing: 10) {
                    Text(title).font(.manrope(22, .bold)).tracking(-0.4)
                        .foregroundStyle(active || done ? Color.primary : Color.secondary)
                    if s == .mac && model.checking { ProgressView().controlSize(.small) }
                }
                .frame(minHeight: 30)
                content()
            }
            .padding(.bottom, last ? 0 : 30)
            .frame(maxWidth: .infinity, alignment: .leading)
        }
        .fixedSize(horizontal: false, vertical: true)
    }

    @ViewBuilder private var macContent: some View {
        if model.checks.isEmpty {
            Text(w("step.mac.checking")).font(.manrope(14)).foregroundStyle(.secondary)
        } else if macReady && tools.allSatisfy(\.isOK) {
            Text(w("step.mac.doneDetail")).font(.manrope(14)).foregroundStyle(.secondary)
        } else {
            if !macReady { Text(w("step.mac.what")).font(.manrope(14)).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true) }
            VStack(spacing: 0) {
                ForEach(tools.filter { !$0.isOK || !macReady }) { tool in
                    toolRow(tool)
                    Divider().opacity(0.25)
                }
                ForEach(otherFailing) { other in
                    otherRow(other)
                    Divider().opacity(0.25)
                }
            }
            .padding(.top, 2)
        }
    }

    @ViewBuilder private func toolRow(_ tool: Tool) -> some View {
        HStack(alignment: .top, spacing: 20) {
            Image(systemName: tool.symbol).font(.system(size: 18, weight: .light)).foregroundStyle(LauncherPalette.cream)
                .frame(width: 24)
            VStack(alignment: .leading, spacing: 3) {
                Text(tool.name).font(.manrope(14.5, .bold))
                if !tool.isOK {
                    Text(tool.what).font(.manrope(13)).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
                    if RaynexLauncherModel.appleBuildTools.contains(tool.id) {   // 不挡第 1 步：写明什么时候才要
                        Text(w("tool.appleBuildOnly")).font(.manrope(12.5)).foregroundStyle(LauncherPalette.building).fixedSize(horizontal: false, vertical: true)
                            .accessibilityIdentifier("welcome.tool.appleBuildOnly." + tool.id)
                    }
                    if !tool.meta.isEmpty {
                        Text(tool.meta).font(.manrope(12)).foregroundStyle(Color.white.opacity(0.58))
                            .fixedSize(horizontal: false, vertical: true)
                    }
                    if let job = downloading(tool) { InlineProgress(session: job).padding(.top, 8) }
                    if let failed = failure(of: tool) {
                        Text(loc.backend(failed)).font(.manrope(12.5)).foregroundStyle(LauncherPalette.danger).fixedSize(horizontal: false, vertical: true).padding(.top, 4)
                    }
                    toolAction(tool).padding(.top, 10)
                }
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            if tool.isOK {
                Image(systemName: "checkmark").font(.system(size: 12, weight: .bold)).foregroundStyle(LauncherPalette.ready)
            }
        }
        .padding(.vertical, 12)
    }

    @ViewBuilder private func toolAction(_ tool: Tool) -> some View {
        switch tool.state {
        case .ok: EmptyView()
        case .waiting: Text(w("tool.waiting")).font(.manrope(12)).foregroundStyle(Color.white.opacity(0.58))
        case .needs(let c):
            if downloading(tool) != nil {
                Button(w("tool.cancel")) { model.stop() }.controllerButtonStyle(LauncherSecondaryButtonStyle())
                    .disabled(model.session?.phase == .stopping)
            } else if tool.id == "apple" {
                VStack(alignment: .leading, spacing: 8) {
                    // 0.6.0 Mac 推到 iPhone 的 Apple ID 在 S2Arm 里登录（作业层 apple_team 只给 appleLogin）：直接开登录面板，不讲 Xcode 步骤
                    Button(BackendText.launcherText("install.login.open", language: language)) { model.openAppleLogin(host: "main") }
                        .controllerButtonStyle(LauncherSecondaryButtonStyle()).controllerID("welcome.appleLogin")
                    Button(loc.t("s2arm.env.recheck")) { model.checkEnvironment() }.controllerButtonStyle(LauncherSecondaryButtonStyle()).disabled(model.checking)
                }
            } else if model.repairQueue.contains(c) {
                Text(w("tool.queued")).font(.manrope(12.5, .semibold)).foregroundStyle(.secondary)
            } else {
                repairButton(c, primary: tool.id == primaryToolID)
            }
        }
    }

    private func downloading(_ tool: Tool) -> JobSession? {
        guard case .needs(let c) = tool.state, let s = model.session, s.kind.rawValue == c.action else { return nil }
        return s
    }

    private func failure(of tool: Tool) -> String? {
        guard case .needs(let c) = tool.state, let f = model.inlineFailure, f.kind.rawValue == c.action else { return nil }
        return f.message
    }

    @ViewBuilder private func otherRow(_ c: ToolCheck) -> some View {
        HStack(alignment: .top, spacing: 12) {
            Image(systemName: "exclamationmark.circle").font(.system(size: 18, weight: .light)).foregroundStyle(LauncherPalette.danger).frame(width: 24)
            VStack(alignment: .leading, spacing: 3) {
                Text(loc.backend(c.name)).font(.manrope(14.5, .bold))
                Text(loc.backend(c.message)).font(.manrope(13)).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
            }
            Spacer(minLength: 12)
            repairButton(c, primary: false)
        }
        .padding(.vertical, 12)
    }

    @ViewBuilder private func repairButton(_ c: ToolCheck, primary: Bool) -> some View {
        if let action = c.action, case let key = "s2arm.env.action." + action, loc.t(key) != key {
            // 已有一个下载在跑时，另一个下载可以点（排队）；别的作业在跑时不能点
            let queueable = { if case .job = model.provider.environment.repairStep(for: action) { return true }; return false }() && model.session.map { model.isInline($0) && ![.keys, .importGames].contains($0.kind) } == true
            actionButton(loc.t(key), primary: primary, enabled: !model.checking && (!model.busy || queueable)) {
                // 换游戏库要选目录，选目录面板在环境检查页
                if model.provider.environment.repairStep(for: action) == .chooseLibrary { model.showEnvironment = true } else { model.repair(c) }
            }
        }
    }

    @ViewBuilder private var gamesContent: some View {
        if let game = chosenGame {
            Text(game.name + (game.display.isEmpty ? "" : " · " + game.display)).font(.manrope(14)).foregroundStyle(.secondary).lineLimit(1)
        } else if gamesChosen {
            let urls = model.pendingImport
            Text(urls[0].lastPathComponent + (urls.count > 1 ? " +\(urls.count - 1)" : ""))
                .font(.manrope(14)).foregroundStyle(.secondary).lineLimit(1).truncationMode(.middle)
        } else {
            if current == .games {
                Text(w("step.games.what")).font(.manrope(14)).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
            }
            // Xcode 下载很久：不是当前步骤也能先把游戏选了
            actionButton(w("step.games.action"), primary: current == .games, enabled: !model.busy) { model.showAddGames = true }
                .padding(.top, 2)
        }
    }

    @ViewBuilder private var keysContent: some View {
        if !keysSettled {
            if current == .keys {
                Text(w("step.keys.what")).font(.manrope(14)).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
                actionButton(w("step.keys.action"), primary: true, enabled: !model.busy) { model.showKeys = true }
                    .padding(.top, 2)
            } else {
                Text(w("step.keys.skip")).font(.manrope(13.5)).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
            }
        }
    }

    private func actionButton(_ title: String, primary: Bool, enabled: Bool, action: @escaping () -> Void) -> some View {
        Group {
            if primary {
                Button(title, action: action).controllerButtonStyle(LauncherPrimaryButtonStyle()).controllerShortcut(.rightTrigger, focused: true)
            } else {
                Button(action: action) { Text(title).font(.manrope(13, .semibold)).fixedSize() }
                    .controllerButtonStyle(LauncherSecondaryButtonStyle())
            }
        }
        .disabled(!enabled).opacity(enabled ? 1 : 0.5)
    }
}
