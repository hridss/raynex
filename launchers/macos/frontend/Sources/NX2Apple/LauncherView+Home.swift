// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
import AppKit
import SwiftUI
import NXCore
import NXLauncher
import S2ArmAppleAdapter
import NXModel

extension LauncherView {
    var homeGames: [GameSummary] { home.games(model.games) }
    /// 选中首位「S2Arm」卡（iPhone 总控台，开关开着才有）时没有选中游戏
    var homeSelected: GameSummary? { consoleEnabled && model.consoleSelected ? nil : homeGames.first { $0.id == model.selectedID } ?? homeGames.first }

    func homeLibrary(size: CGSize) -> some View {
        VStack(alignment: .leading, spacing: 0) {
            staleBanner
            homeControls(size: size).padding(.horizontal, LauncherTheme.Metrics.libraryInset).padding(.top, size.height < 740 ? 12 : 22).padding(.bottom, 18)
            if homeGames.isEmpty {
                homeEmptyPreview
            } else {
                homeCoverStrip(size: size)
                if consoleEnabled && model.consoleSelected {
                    consolePanel(size: size).padding(.horizontal, LauncherTheme.Metrics.libraryInset).padding(.top, size.height < 740 ? 8 : 12)
                } else if let game = homeSelected {
                    homePreview(game, size: size).padding(.horizontal, LauncherTheme.Metrics.libraryInset).padding(.top, size.height < 740 ? 6 : 10)
                }
                Spacer(minLength: 12)
            }
            homeFooter
        }
        .onAppear { reconcileHomeSelection() }
        .onChange(of: home.group) { _ in reconcileHomeSelection() }
        .onChange(of: home.search) { _ in reconcileHomeSelection() }
        .onChange(of: homeGames.map(\.id)) { _ in reconcileHomeSelection() }
    }

    private var homeEmptyPreview: some View {
        VStack(spacing: 18) {
            Image(systemName: home.group.symbol)
                .font(.system(size: 38, weight: .light)).foregroundStyle(.secondary)
            Text(loc.t(home.search.isEmpty ? "home.empty." + home.group.rawValue : "home.noResults"))
                .font(.manrope(20, .semibold)).multilineTextAlignment(.center)
            Button { home.group = .all; home.search = "" } label: { Image(systemName: "square.grid.2x2") }
                .controllerButtonStyle(ConsoleIconButtonStyle(size: 48))
                .launcherTooltip(loc.t("home.showAll"), placement: .above).accessibilityLabel(loc.t("home.showAll")).controllerID("home.showAll")
        }.frame(maxWidth: .infinity, maxHeight: .infinity).padding(24)
    }

    /// 游玩时间：玩家在意的数——时长（数字 + 单位）大号加粗，后面跟「已游玩」与上次游玩日期；规则同 iPhone 游戏库（GamePlaytime）
    private func playtimeBadge(_ playtime: GamePlaytime) -> some View {
        let p = playtime.parts(now: Date(), calendar: .current, locale: Locale(identifier: uiLanguage), text: txt)
        let template = txt(p.template)
        let split = template.components(separatedBy: "{0}")
        let prefix = (split.first ?? "").trimmingCharacters(in: .whitespaces)
        let suffix = split.dropFirst().joined(separator: "{0}").trimmingCharacters(in: .whitespaces)
        let unit = suffix.isEmpty ? prefix : suffix
        let duration = p.number + (unit.isEmpty ? "" : " " + unit)
        let played = loc.t("home.playtime.played")
        let last = loc.t("home.playtime.last").replacingOccurrences(of: "{0}", with: p.when)
        return HStack(alignment: .firstTextBaseline, spacing: 8) {
            Text(duration).font(.manrope(22, .heavy)).monospacedDigit().foregroundStyle(LauncherPalette.cream)
            Text(played).font(.manrope(12.5, .medium)).foregroundStyle(.white.opacity(0.65))
            Text(last).font(.manrope(11.5, .medium)).foregroundStyle(.white.opacity(0.48)).lineLimit(1)
                .padding(.leading, 4)
        }
        .fixedSize()
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(duration + " " + played + " " + last)
        .accessibilityIdentifier("hero.playtime")
    }

    private func homePreview(_ game: GameSummary, size: CGSize) -> some View {
        let compact = size.height < 740
        let wide = size.width >= 1080
        return VStack(alignment: .leading, spacing: compact ? 8 : 12) {
            if wide {
                // Switch HOME：标题 / 状态 / 游玩时间在左，操作区在右并与左侧最后一排文字底部对齐
                HStack(alignment: .bottom, spacing: 28) {
                    homeHeroInfo(game, size: size, compact: compact)
                        .frame(maxWidth: .infinity, alignment: .leading)
                    homeHeroActions(game, compact: compact)
                }
            } else {
                homeHeroInfo(game, size: size, compact: compact)
                homeHeroActions(game, compact: compact).padding(.top, compact ? 4 : 8)
            }
            deviceSigningStatus(game)
            HeroUpdateLines(model: model, game: game)
        }
        .frame(maxWidth: wide ? .infinity : min(920, size.width * 0.78), alignment: .leading)
        .accessibilityElement(children: .contain).accessibilityIdentifier("home.preview")
    }

    @ViewBuilder private func homeHeroInfo(_ game: GameSummary, size: CGSize, compact: Bool) -> some View {
        VStack(alignment: .leading, spacing: compact ? 6 : 10) {
            Text(game.name).font(.manrope(compact ? 32 : min(40, size.width * 0.035), .heavy)).tracking(-1.2)
                .lineLimit(1).minimumScaleFactor(0.62)
                .shadow(color: .black.opacity(0.3), radius: 12, y: 2)
            VStack(alignment: .leading, spacing: 8) {
                homeHeroBadges(game)
            }
            if let playtime = game.playtime { playtimeBadge(playtime).padding(.top, compact ? 0 : 4) }
            if game.playable, game.hostUpdate == "incompatible" {
                // 新版改了宿主读产物的约定、换不了宿主：旧版本照常能玩，重新出一次 Mac 版才能用上新版修复（host_update.py；主线游戏库同一句）
                HStack(spacing: 10) {
                    Text(txt("library.hostUpdate.incompatible")).font(.manrope(12.5)).foregroundStyle(.white.opacity(0.75)).fixedSize(horizontal: false, vertical: true)
                    Button(txt("library.hostUpdate.prepare")) { model.exportFor = game.id }
                        .controllerButtonStyle(.link).disabled(model.mainBusy).controllerID("hero.hostUpdate")
                }
            }
            if let error = model.actionError(for: game.id) {
                Text(loc.backend(error)).font(.manrope(12)).foregroundStyle(LauncherPalette.danger).lineLimit(2)
            }
        }
    }

    /// 首页游戏名下方的状态徽章行（Switch HOME 式胶囊）：编号、版本、S 级优化、可用状态、占用空间
    @ViewBuilder private func homeHeroBadges(_ game: GameSummary) -> some View {
        let (text, color) = statusLine(game)
        let statusText = game.playable ? loc.t("home.group.ready") : text
        let statusColor = game.playable ? LauncherPalette.ready : color
        LauncherFlowRow(spacing: 10, rowSpacing: 6) {
            Text(game.id).font(.manrope(11, .regular)).monospaced().tracking(0.9).foregroundStyle(.white.opacity(0.48))
                .shadow(color: .black.opacity(0.35), radius: 4, y: 1).fixedSize()
            if game.sgrade {
                heroPill(color: SGradeCardView.gold, border: SGradeCardView.gold.opacity(0.45)) {
                    HStack(spacing: 5) {
                        Image(systemName: "star.fill").font(.system(size: 9, weight: .bold))
                        Text(BackendText.launcherText("display.group.sgrade", language: loc.lang.sharedCode))
                    }
                }
            }
            heroPill(color: statusColor, border: statusColor.opacity(0.42)) { Text(statusText).lineLimit(1) }
            if !model.updateReasons(game).isEmpty {
                heroPill(color: LauncherPalette.building, border: LauncherPalette.building.opacity(0.45)) {
                    Text(loc.t("home.badge.newVersion")).lineLimit(1)
                }
            }
            if let size = homeHeroSize(game) {
                heroPill(color: .white.opacity(0.65)) { Text(size).monospacedDigit() }
            }
        }
        if game.integritySkipped {
            Label(loc.backend(LauncherView.integritySkippedNote), systemImage: "exclamationmark.triangle.fill")
                .font(.manrope(12, .medium)).foregroundStyle(.yellow).fixedSize(horizontal: false, vertical: true)
        }
        if game.sgradeIncomplete && !model.sgradeUpgrading(game.id) {
            Button { model.sgradeUpgradeOpen = true } label: {
                Label(txt("sgrade.upgrade.incomplete"), systemImage: "exclamationmark.arrow.circlepath")
                    .font(.manrope(12, .medium)).foregroundStyle(SGradeCardView.gold).fixedSize(horizontal: false, vertical: true)
            }
            .controllerButtonStyle(.plain).controllerID("sgrade.incomplete." + game.id)
        }
    }

    private func heroPill<Content: View>(color: Color, border: Color? = nil, @ViewBuilder _ content: () -> Content) -> some View {
        content()
            .font(.manrope(11, .bold))
            .foregroundStyle(color)
            .lineLimit(1)
            .padding(.horizontal, 9)
            .frame(height: 23)
            .background(Capsule(style: .circular).fill(LauncherPalette.surface))
            .overlay(Capsule(style: .circular).strokeBorder(border ?? LauncherTheme.Colors.border))
            .fixedSize()
    }

    /// 已统计过占用空间时，显示这款在 Mac 上占的总大小（不含原件）
    private func homeHeroSize(_ game: GameSummary) -> String? {
        guard game.sizes.measured else { return nil }
        let total = GameSizesList.rows(game.sizes).filter { $0.id != "sources" }.reduce(Int64(0)) { $0 + $1.bytes }
        return total > 0 ? FreeSpaceView.size(total) : nil
    }

    private func homeHeroActions(_ game: GameSummary, compact: Bool) -> some View {
        VStack(alignment: .trailing, spacing: 10) {
            Button { homePrimary(game) } label: {
                HStack(spacing: 10) {
                    ZStack {
                        Circle().fill(LauncherPalette.background).frame(width: 24, height: 24)
                        if model.cloudSyncing || homeReturnSlot(game) != nil {
                            Image(systemName: homePrimarySymbol(game)).font(.system(size: 12, weight: .bold))
                                .foregroundStyle(LauncherPalette.cream)
                        } else {
                            Text("A").font(.manrope(12, .bold)).foregroundStyle(LauncherPalette.cream)
                        }
                    }
                    Text(homePrimaryTitle(game))
                }
            }
                .controllerButtonStyle(ConsolePlayButtonStyle()).layoutPriority(2)   // 0.7.3：窄窗先保主按钮整句，「更新这款」（1）其次，放不下的收成图标
                .disabled(model.cloudSyncing || model.sgradeUpgrading(game.id))
                .overlay(alignment: .bottom) { if model.sgradeUpgrading(game.id) { SGradeUpgradeBar(progress: model.sgradeProgress(game.id)).padding(.horizontal, 14).padding(.bottom, 5) } }
                .keyboardShortcut(.return, modifiers: [])
                .launcherTooltip(homePrimaryTitle(game), placement: .above).accessibilityLabel(homePrimaryTitle(game))
                .controllerID(Self.homePrimaryID(game)).controllerShortcut(.rightTrigger)
            // 安卓那一格（0.7.3）：原型要求放到「启动」下面；没出过 → 次按钮「出安卓包」，出过 → 同一位置换安卓「更新这款 / 无需更新」三态 + 原因
            if model.androidEntry(game) != .hidden {
                HeroAndroidButton(model: model, game: game)
                HeroAndroidUpdateLines(model: model, game: game)
            }
            // 0.6.4 维护者：iPhone 这一侧只有「更新」「导出」两件事。更新只在电脑上做（没做过 iPhone 版不出这颗）；导出 = 导出确认页（签名 → 出法 → 设备多选）
            HStack(spacing: 10) {
                HeroUpdateButton(model: model, game: game)
                if Self.homePrimaryID(game) != "hero.exportSheet" {   // 主按钮已经是「导出…」/「续签」的款不重复出
                    Button { model.openExportSheet(game.id) } label: {
                        fitLabel(txt("exportsheet.open"), "square.and.arrow.up")
                    }
                    .controllerButtonStyle(ConsolePillButtonStyle()).controllerID("hero.exportSheet")   // 只开确认页：别的作业在跑也能点，开始后排队
                    .launcherTooltip(txt("exportsheet.open.help"), placement: .above).accessibilityLabel(txt("exportsheet.open"))
                }
                // 只留两个人人认得的圆钮（…、♡）；「查看出包结果」「启动设置」收进「…」菜单
                Button { moreFor = game.id } label: { Image(systemName: "ellipsis") }
                    .controllerButtonStyle(ConsoleIconButtonStyle(size: 42)).controllerID("hero.more")
                    .launcherTooltip(loc.t("home.details"), placement: .above).accessibilityLabel(loc.t("home.details"))
                    .popover(isPresented: Binding(get: { moreFor == game.id }, set: { if !$0 { moreFor = nil } }), arrowEdge: .bottom) { moreMenu(game) }
                let favorited = home.favorites.contains(game.id)
                Button { home.toggleFavorite(game.id) } label: {
                    Image(systemName: favorited ? "heart.fill" : "heart")
                        .scaleEffect(favorited ? 1.04 : 1)
                }
                .controllerButtonStyle(ConsoleIconButtonStyle(size: 42, accent: favorited ? LauncherPalette.favorite : nil))
                .controllerID("hero.favorite")
                .animation(.spring(response: 0.26, dampingFraction: 0.72), value: favorited)
                .launcherTooltip(loc.t(favorited ? "home.unfavorite" : "home.favorite"), placement: .above)
                .accessibilityLabel(loc.t(favorited ? "home.unfavorite" : "home.favorite"))
                .accessibilityAddTraits(favorited ? .isSelected : [])
            }
        }
        .padding(.top, compact ? 0 : 4)
    }

    /// 游戏卡次按钮的标签：整句放得下就带字，放不下（窄窗、法语这类长译文）只留图标，不截成半句（W1 同一原则：放不下就收成图标）；说明在 .help 里
    private func fitLabel(_ title: String, _ symbol: String) -> some View {
        ViewThatFits(in: .horizontal) {
            Label(title, systemImage: symbol).lineLimit(1).fixedSize()
            Image(systemName: symbol)
        }
    }

    private func homeControls(size: CGSize) -> some View {
        HStack(spacing: 10) {
            Spacer(minLength: 16)
            HomeSearchControl(isExpanded: $showHomeSearch, text: $home.search,
                              width: size.width < 1000 ? min(LauncherControl.width, max(140, size.width - 660))
                                  : size.width < 1200 ? LauncherControl.width : LauncherTheme.Metrics.navigationWidth) { finished in
                navigation.focus("home.search.field")
                navigation.editText(value: home.search, label: loc.t("home.search"), onClose: finished) { home.search = $0 }
            }
            Button { model.sgradeUpgradeOpen = true } label: {
                Image(nsImage: SGradeCardView.sGold).resizable().interpolation(.high).aspectRatio(contentMode: .fit).frame(width: 18, height: 18)
            }.controllerButtonStyle(ConsoleIconButtonStyle()).disabled(model.games.isEmpty)   // 有局 / 装机在跑也能打开：升级在作业层排队、玩游戏时降到 1 路，按款锁兜底（11-18 维护者「不阻断玩家干别的」）
                .controllerID("library.sgradeUpgrade")
                .launcherTooltip(txt("sgrade.upgrade.button"), placement: .below).accessibilityLabel(txt("sgrade.upgrade.button"))
            Button { model.showAddGames = true } label: {
                Image(systemName: "plus")
            }
            .controllerButtonStyle(ConsoleIconButtonStyle())
            .disabled(model.busy)
            .launcherTooltip(loc.t("s2arm.action.import"), placement: .below).accessibilityLabel(loc.t("s2arm.action.import")).controllerID("top.import")
            Button { showHomeMore.toggle() } label: { Image(systemName: "ellipsis") }
                .controllerButtonStyle(ConsoleIconButtonStyle()).controllerID("home.more")
                .launcherTooltip(loc.t("home.details"), placement: .below).accessibilityLabel(loc.t("home.details"))
                .popover(isPresented: $showHomeMore, arrowEdge: .bottom) { homeMoreMenu }
        }
        .animation(reduceMotion ? nil : .easeInOut(duration: 0.24), value: showHomeSearch)
    }

    private var homeMoreMenu: some View {
        HomeMoreMenu(model: model, loc: loc) { showHomeMore = false }
    }

    private func homeCoverStrip(size: CGSize) -> some View {
        let side = min(136, max(112, size.width * 0.11))
        return ScrollViewReader { proxy in
            ScrollView(.horizontal, showsIndicators: false) {
                LazyHStack(alignment: .bottom, spacing: 16) {
                    if consoleEnabled { consoleCard(side: side).id("card." + S2ArmLauncherModel.consoleID) }   // 首位固定，不算进游戏数
                    ForEach(homeGames) { game in
                        homeCard(game, side: side).id("card." + game.id)
                    }
                }.padding(.horizontal, LauncherTheme.Metrics.libraryInset).padding(.top, 10).padding(.bottom, 14)
                    .background(HorizontalWheelScroll())
            }
            .frame(height: side * 1.4 + 44, alignment: .bottom)
            .accessibilityIdentifier("home.covers")
            .onAppear { if let game = homeSelected { proxy.scrollTo("card." + game.id, anchor: .center) } }
            .onChange(of: model.selectedID) { id in
                guard let id else { return }
                let target = "card." + id
                if !navigation.isFullyVisible(target) {
                    withAnimation(reduceMotion ? nil : .easeOut(duration: 0.24)) { proxy.scrollTo(target, anchor: .center) }
                }
            }
            .onChange(of: navigation.focusedID) { id in
                guard let id, id.hasPrefix("card.") else { return }
                let gameID = String(id.dropFirst(5))
                if consoleEnabled, gameID == S2ArmLauncherModel.consoleID {
                    if model.selectedID != gameID { model.selectedID = gameID; model.refreshPhoneOverview(probe: true) }   // 选中总控台时探一次 USB（几秒）
                    return
                }
                guard homeGames.contains(where: { $0.id == gameID }) else { return }
                if model.selectedID != gameID { model.selectedID = gameID }
                if !navigation.isFullyVisible(id) {
                    withAnimation(reduceMotion ? nil : .easeOut(duration: 0.24)) { proxy.scrollTo(id, anchor: .center) }
                }
            }
        }
        // A different result set owns a fresh scroll position, even when the selected game ID stays unchanged.
        .id(homeGames.map(\.id))
    }

    /// 首页顶栏分组标签（原型 .home-tabs）：透明胶囊按钮，选中浅底 + 2px 蓝色描边，图标 14 / 文字 13 semibold
    func homeGroups(compact: Bool) -> some View {
        HStack(spacing: compact ? 8 : 4) {
            ForEach(HomeGroup.allCases, id: \.self) { group in
                let on = home.group == group
                Button { home.group = group } label: {
                    Group {
                        if compact {
                            Image(systemName: group.symbol)
                                .frame(width: 40, height: 40)
                        } else {
                            HStack(spacing: 6) {
                                Image(systemName: group.symbol)
                                    .font(.system(size: 14, weight: .semibold)).frame(width: 14, height: 14)
                                Text(loc.t("home.group." + group.rawValue))
                                    .font(.manrope(13, .semibold))
                                    .lineLimit(1).fixedSize(horizontal: true, vertical: false)
                            }
                            .padding(.horizontal, 14).padding(.vertical, 7)
                        }
                    }
                    .font(.manrope(compact ? 15 : 13, .semibold))
                    .foregroundStyle(on ? LauncherTheme.Colors.text : Color.white.opacity(0.64))
                    .frame(height: compact ? 40 : nil)
                    .background(on ? Color.white.opacity(0.13) : Color.clear, in: Capsule(style: .circular))
                    .overlay(Capsule(style: .circular).strokeBorder(on ? LauncherPalette.accent.opacity(0.55) : .clear, lineWidth: 2))
                    .contentShape(Capsule(style: .circular))
                }.controllerButtonStyle(.plain).controllerRingRadius(.infinity, outset: 0)
                    .controllerID("home.group." + group.rawValue)
                    .help(loc.t("home.group." + group.rawValue)).accessibilityLabel(loc.t("home.group." + group.rawValue))
                    .accessibilityAddTraits(on ? .isSelected : [])
            }
        }
    }

    /// 数据校验不过的说明（作业层原句，六种语言在对照表；同 Windows LibraryPage IntegritySkippedNote）
    static let integritySkippedNote = "这份游戏文件里有数据和原版对不上（多半是改版 / 整合版，或个别块损坏），已跳过完整性校验照常导入。"

    private func homeCard(_ game: GameSummary, side: CGFloat) -> some View {
        let selected = homeSelected?.id == game.id
        let focused = navigation.visible && navigation.focusedID == "card." + game.id
        let artworkSide = selected ? side * 1.4 : side
        return Button {
            model.selectedID = game.id
            navigation.focus("card." + game.id)
            if game.location.state == "missing" { missingFor = game }
        } label: {
            HomeCardSurface(selected: selected, focused: focused) {
                GameArtwork(covers: covers, cover: game.cover).frame(width: artworkSide, height: artworkSide)
                    .clipped().clipShape(RoundedRectangle(cornerRadius: 15))
                    .overlay(alignment: .topLeading) {
                        if game.sgrade { SGradeBadge(size: max(24, artworkSide / 9)) }
                    }
                    .overlay(alignment: .topTrailing) {
                        HStack(spacing: 4) {
                            // 「建议更新」（0.6.0 通用壳开关后面）：收藏心旁边一个小角标，原因在选中后的状态行里
                            // 可点：选中这款、焦点落到详情区的「更新这款」（11-21 定稿：角标原先只是字，点了等于点卡片）
                            if !model.updateReasons(game).isEmpty {
                                Text(BackendText.launcherText("update.hint.badge", language: loc.lang.sharedCode))
                                    .font(.manrope(10.5, .bold)).foregroundStyle(.orange)
                                    .padding(.horizontal, 7).padding(.vertical, 4)
                                    .background(.black.opacity(0.68), in: Capsule()).overlay(Capsule().strokeBorder(.orange.opacity(0.6)))
                                    .contentShape(Capsule())
                                    .highPriorityGesture(TapGesture().onEnded { focusUpdate(game) })
                                    .accessibilityIdentifier("card.updateHint." + game.id)
                                    .accessibilityAddTraits(.isButton).accessibilityAction { focusUpdate(game) }
                            }
                            if home.favorites.contains(game.id) {
                                Image(systemName: "heart.fill")
                                    .font(.system(size: 10.5, weight: .semibold))
                                    .foregroundStyle(LauncherPalette.favorite)
                                    .padding(6.5)
                                    .background(.black.opacity(0.58), in: Circle())
                                    .overlay(Circle().strokeBorder(LauncherPalette.favorite.opacity(0.38), lineWidth: 0.75))
                                    .shadow(color: .black.opacity(0.35), radius: 3, y: 1)
                            }
                        }.padding(8)
                    }
                    .overlay { if model.sgradeUpgrading(game.id) { SGradeUpgradeRing(progress: model.sgradeProgress(game.id), side: artworkSide, queuedText: model.sgradeQueued(game.id) ? txt("sgrade.upgrade.queued") : nil) } }
                    .overlay(alignment: .bottomLeading) {   // Switch 风格状态圆点：就绪绿 / 更新中橙 / 未准备灰；出过安卓两件套的款旁边再出「安卓（Beta）」
                        HStack(spacing: 6) {
                            Circle().fill(statusLine(game).color).frame(width: selected ? 10 : 8, height: selected ? 10 : 8)
                                .overlay(Circle().strokeBorder(.black.opacity(0.45), lineWidth: 1.5))
                            if game.androidReady {
                                Text(BackendText.launcherText("batch.android", language: loc.lang.sharedCode))
                                    .font(.manrope(10.5, .bold)).foregroundStyle(LauncherPalette.ready).lineLimit(1).fixedSize()
                                    .padding(.horizontal, 7).padding(.vertical, 4)
                                    .background(.black.opacity(0.68), in: Capsule()).overlay(Capsule().strokeBorder(LauncherPalette.ready.opacity(0.6)))
                                    .accessibilityIdentifier("card.android." + game.id)
                            }
                        }.padding(8)
                    }
                    .overlay(alignment: .bottomTrailing) {   // 导入时数据校验不过、照常导入的款（11-17）：黄色提示角标，悬停 / 读屏说明见卡片 help
                        if game.integritySkipped {
                            Image(systemName: "exclamationmark.triangle.fill").font(.system(size: 11, weight: .semibold)).foregroundStyle(.yellow)
                                .padding(6).background(.black.opacity(0.6), in: Circle()).padding(8).accessibilityHidden(true)
                        }
                    }
                    .animation(reduceMotion ? nil : .spring(response: 0.30, dampingFraction: 0.84), value: selected)
            }
        }.controllerButtonStyle(.plain)
            .animation(reduceMotion ? nil : .spring(response: 0.30, dampingFraction: 0.84), value: selected)
            .help(game.name + " · " + statusLine(game).text + (game.integritySkipped ? "\n" + loc.backend(Self.integritySkippedNote) : ""))
            .accessibilityLabel(game.name).accessibilityValue(statusLine(game).text + (game.integritySkipped ? "\n" + loc.backend(Self.integritySkippedNote) : ""))
            .accessibilityAddTraits(selected ? .isSelected : []).controllerID("card." + game.id)
            .contextMenu { cardMenu(game) }
            .modifier(CardDrop(targeted: cardTargeted(game.id), artwork: artworkSide + 10) { dropOnCard($0, game: game) })
    }

    /// 免费签名只影响设备上的副本。把到期提示和续签放在选中游戏的设备操作下方。
    @ViewBuilder private func deviceSigningStatus(_ game: GameSummary) -> some View {
        if let days = model.freeSignDaysLeft(game) {
            let kind = BackendText.deviceKind(game.iphoneInstallKind)
            let text = days == 0 ? kind + " · " + loc.t("home.card.expired")
                : txt("library.status.installed").replacingOccurrences(of: "{0}", with: "\(days)")
                    .replacingOccurrences(of: "{1}", with: kind)
            HStack(spacing: 10) {
                Label(text, systemImage: S2ArmLauncherModel.deviceSymbol(game.iphoneInstallKind))
                    .font(.manrope(12, .medium))
                    .foregroundStyle(days == 0 ? LauncherPalette.danger : days <= 2 ? .orange : .secondary)
                    .accessibilityIdentifier("hero.deviceSigningStatus")
                if days <= 1, Self.homePrimaryID(game) != "hero.renew" {
                    Button(txt("library.hero.renew")) { openRenew(game) }
                        .controllerButtonStyle(LauncherSecondaryButtonStyle())
                        .controllerID("hero.deviceRenew")
                }
            }
        }
    }

    private var homeFooter: some View {
        HStack(spacing: 20) {
            switchHint("A", homeSelected.map(homePrimaryTitle) ?? loc.t("home.select"))
            switchHint("X", loc.t("home.group.all"))
            switchHint("Y", loc.t("home.group.favorites"))
            switchHint("+", loc.t("home.options"))
            Spacer(minLength: 8)
            Text(loc.t("home.hint.switchGame")).font(.manrope(10.5, .medium)).foregroundStyle(.white.opacity(0.42))
                .lineLimit(1).minimumScaleFactor(0.75).layoutPriority(0)
            versionBadge
        }
        .padding(.horizontal, 30)
        .frame(height: 54)
        .background(LinearGradient(colors: [LauncherPalette.surface.opacity(0), LauncherPalette.surface.opacity(0.72)],
                                   startPoint: .top, endPoint: .bottom))
        .accessibilityIdentifier("home.controller-hints")
    }
    private func switchHint(_ key: String, _ title: String) -> some View {
        HStack(spacing: 7) {
            Text(key).font(.system(size: 12, weight: .bold)).foregroundStyle(LauncherPalette.background)
                .frame(width: 22, height: 22)
                .background(LauncherPalette.cream, in: Circle())
            Text(title).font(.manrope(11.5, .semibold)).foregroundStyle(.white.opacity(0.62)).lineLimit(1)
        }.fixedSize().layoutPriority(1)
    }
    // 主按钮在这款开不了局 / 主槽有作业时变成「回到当前任务」：在玩（游戏槽）回那一局，否则回主槽的作业（出包 / 导入…）；
    //   出包在跑时别的款照样「开始游戏」（游戏槽并行），玩着时没出过 Mac 版的款照样「准备」（出包页）。手机作业在顶栏胶囊里看，不占主按钮
    private func homeReturnSlot(_ game: GameSummary) -> S2ArmLauncherModel.Slot? {
        if game.playable, model.canPlay(game.id) { return nil }
        if model.playBusy, game.playable || model.playHolds(game.id) { return .game }
        if model.mainBusy { return .main }
        return model.sideJobs.first { $0.session.phase == .running || $0.session.phase == .stopping }.map { .side($0.id) }   // 主槽出完、别的款还在搬：那一行在页顶
    }
    private func homePrimarySymbol(_ game: GameSummary) -> String {
        if homeReturnSlot(game) != nil { return "arrow.up.forward.app" }
        if game.playable { return model.cloudSyncing ? "arrow.triangle.2.circlepath" : "play.fill" }
        if game.iphoneReady { return "square.and.arrow.up" }
        return "play.fill"
    }
    func homePrimaryTitle(_ game: GameSummary) -> String {
        if model.sgradeQueued(game.id) { return txt("sgrade.upgrade.queued") }   // 排在队里还没轮到：写「排队中」，不冒充在升
        if model.sgradeUpgrading(game.id) { return Self.sgradeUpgradingTitle(model.sgradeProgress(game.id), txt) }   // 这款在升 S 级优化：按钮上直接写进度，不另弹框
        if homeReturnSlot(game) != nil { return loc.t("home.currentTask") }
        if game.playable { return loc.t(model.cloudSyncing ? "s2arm.cloud.syncing" : "home.launch") }
        if game.iphoneReady { return txt(Self.renews(game) ? "library.hero.renew" : "exportsheet.open") }
        return loc.t("home.launch")   // 还没准备运行文件也统一显示「启动」：按下进准备 / 出包流程（Switch 风格主操作）
    }
    /// 主按钮的手柄 id：能玩 → 开始游戏；做过 iPhone 版 → 导出（免费账号装过的是续签）；都没有 → 准备（出包页）。
    ///   续签单独一个 id：主按钮是「续签」时旁边照样给「导出…」（续签只预勾原来那台，要装到另一台的玩家得有导出入口）
    static func homePrimaryID(_ game: GameSummary) -> String {
        game.playable ? "hero.play" : !game.iphoneReady ? "hero.export" : renews(game) ? "hero.renew" : "hero.exportSheet"
    }
    /// 免费账号装过的款：主按钮写「续签」
    static func renews(_ game: GameSummary) -> Bool { game.iphoneInstalledAt != nil && game.iphoneFree }
    /// 续签：打开导出确认页、预勾这款当初装的那台（唯一的预勾例外：续签就是重新签给原来那台；那台没连着时那一行置灰，不替玩家换）
    func openRenew(_ game: GameSummary) { model.openExportSheet(game.id, preselect: Self.renews(game) ? game.iphoneInstallDevice : nil) }
    /// 角标点了：选中这款，焦点移到「更新这款」
    func focusUpdate(_ game: GameSummary) {
        model.selectedID = game.id
        DispatchQueue.main.async { navigation.focus("hero.update") }   // 等详情区换成这款再落焦点
    }
    /// 「正在升级 xx%」；作业还没给出百分比 / 排队中写「正在升级…」
    static func sgradeUpgradingTitle(_ progress: Double?, _ txt: (String) -> String) -> String {
        guard let p = progress else { return txt("sgrade.upgrading.wait") }
        return txt("sgrade.upgrading").replacingOccurrences(of: "{0}", with: String(Int((p * 100).rounded(.down))))
    }
    func homePrimary(_ game: GameSummary) {
        if model.sgradeUpgrading(game.id) { return }   // 升级中不能开这款
        switch homeReturnSlot(game) {
        case .game?: model.playHidden = false; return
        case .main?, .phone?:
            model.sessionHidden = false
            if model.batchRunning { model.batchShown = true }
            return
        case .side?: return   // 按款作业的进度行就在页顶（LauncherView.sideJobsBar），不换页
        case nil: break
        }
        if game.location.state == "missing" { missingFor = game; return }
        if game.playable { model.play(game, uiLanguage: uiLanguage) }
        else if game.iphoneReady { openRenew(game) }
        else { model.exportFor = game.id }
    }
    func reconcileHomeSelection() {
        if consoleEnabled && model.consoleSelected { return }   // 首位卡选中着：不改
        let games = homeGames
        if !games.contains(where: { $0.id == model.selectedID }), let first = games.first { model.selectedID = first.id }
        if let id = navigation.focusedID, id.hasPrefix("card."), !games.contains(where: { "card." + $0.id == id }) {
            navigation.focus(games.first.map { "card." + $0.id } ?? "home.search")
        }
    }
    var showingHome: Bool {
        if model.showsWelcome || model.batchShown || model.viewingResult != nil || model.exportFor != nil { return false }
        if model.playVisible { return false }
        if let session = model.session, !model.sessionHidden, !model.isInline(session) { return false }
        return true
    }
    func configurePadNavigation() {
        navigation.language = uiLanguage
        navigation.text = { loc.t($0) }
        navigation.defaultFocus = { showingHome ? homeSelected.map { "card." + $0.id } : nil }
        navigation.context = { showingHome ? "home" : model.showsWelcome ? "welcome" : "job.\((model.playVisible ? "play" : nil) ?? model.exportFor ?? model.session?.kind.rawValue ?? "")" }
        navigation.source.relayPath = { model.controller.phase == .ready && !model.controller.assigning ? model.controller.socketURL.path : nil }
        navigation.source.relayAllowed = { !model.playSessionActive && !model.controller.assigning }
        navigation.source.relayConnected = { model.controller.deviceCount > 0 }
        navigation.source.assignment = { model.controller.assignment }
        navigation.source.faceMapping = { model.controller.faceMaps.mapping(for: $0) }
        navigation.onAction = { action in
            if action == .back, !showingHome, !model.showsWelcome { model.goToLibrary(); return true }
            guard showingHome else { return false }
            switch action {
            case .previousGroup, .nextGroup:
                home.cycle(action == .previousGroup ? -1 : 1)
                navigation.focus("home.group." + home.group.rawValue)
                return true
            case .filter:
                home.group = .all
                if let game = homeSelected { navigation.focus("card." + game.id) }
                return true
            case .details:
                if let game = homeSelected { home.toggleFavorite(game.id) }
                return true
            case .menu:
                if let game = homeSelected { moreFor = game.id }
                return true
            // 左右移动就是选中；焦点所在的卡片按 A = 主操作（同 ZR）。提示列确认键统一显示 A，单只 Joy-Con 没有 ZR
            case .confirm:
                if let game = homeSelected, navigation.focusedID == "card." + game.id { navigation.handle(.submit); return true }
            case .search:
                navigation.focus("home.search")
                navigation.activateFocused(); return true
            case .back:
                if showHomeSearch { showHomeSearch = false; navigation.focus("home.search") }
                else if !home.search.isEmpty { home.search = "" }
                else if let game = homeSelected { navigation.focus("card." + game.id) }
                return true
            default: break
            }
            if action == .up, navigation.focusedID?.hasPrefix("hero.") == true, let game = homeSelected {
                navigation.focus("card." + game.id); return true
            }
            if action == .down, let focused = navigation.focusedID,
               focused == "home.search" || focused == "home.refresh" || focused == "library.sgradeUpgrade" || focused.hasPrefix("home.group."),
               let game = homeSelected {
                navigation.focus("card." + game.id); return true
            }
            guard let id = navigation.focusedID, id.hasPrefix("card."),
                  let index = homeGames.firstIndex(where: { "card." + $0.id == id }) else { return false }
            switch action {
            case .left, .right:
                let next = index + (action == .left ? -1 : 1)
                if homeGames.indices.contains(next) {
                    model.selectedID = homeGames[next].id
                    navigation.focus("card." + homeGames[next].id)
                }
                return true
            case .down:
                let game = homeGames[index]
                navigation.focus(Self.homePrimaryID(game))
                return true
            case .up: navigation.focus("home.search"); return true
            default: return false
            }
        }
    }
}

private struct HomeControllerHint: View {
    @ObservedObject var presentation: PadPresentation
    let shortcut: PadShortcut
    let title: String
    var body: some View {
        HStack(spacing: 6) {
            Image(systemName: presentation.symbols[shortcut.displayed] ?? shortcut.displayed.symbol).font(.system(size: 19))
            Text(title).font(.manrope(11.5))
        }.fixedSize()
    }
}

/// 角标里的小图标 + 字
struct ConsoleBadgeLabelStyle: LabelStyle {
    func makeBody(configuration: Configuration) -> some View {
        HStack(spacing: 4) { configuration.icon.font(.system(size: 10, weight: .bold)); configuration.title }
    }
}

struct HomeCardSurface<Label: View>: View {
    let selected: Bool
    let focused: Bool
    @ViewBuilder let label: () -> Label
    @Environment(\.accessibilityReduceMotion) private var reduceMotion
    @State private var hovered = false

    var body: some View {
        // 选中 / 聚焦卡片：白色焦点环 + 青蓝外光（Switch HOME 方块），未选中的压暗降饱和。
        let active = selected || focused
        label()
            .overlay(
                RoundedRectangle(cornerRadius: 15)
                    .strokeBorder(.white.opacity(active ? 0 : (hovered ? 0.42 : 0.12)), lineWidth: hovered ? 1.25 : 1)
            )
            .overlay {
                if active {
                    RoundedRectangle(cornerRadius: 18, style: .continuous)
                        .strokeBorder(LauncherPalette.cream, lineWidth: 4)
                        .padding(-4)
                    RoundedRectangle(cornerRadius: 22, style: .continuous)
                        .strokeBorder(LauncherPalette.accent.opacity(0.5), lineWidth: 4)
                        .padding(-8)
                }
            }
            .scaleEffect(!reduceMotion && hovered && !active ? 1.03 : 1)
            .saturation(active ? 1 : 0.88)
            .brightness(active ? 0 : -0.04)
            .shadow(color: active ? LauncherPalette.accent.opacity(0.32) : .clear, radius: 14, y: 4)
            .shadow(color: .black.opacity(active ? 0.5 : (hovered ? 0.34 : 0.22)), radius: active ? 20 : (hovered ? 10 : 6), y: active ? 10 : 5)
            .padding(5)
            .contentShape(RoundedRectangle(cornerRadius: 20))
            .animation(reduceMotion ? nil : .spring(response: 0.30, dampingFraction: 0.84), value: active)
            .animation(reduceMotion ? nil : .easeOut(duration: 0.16), value: hovered)
            .onHover { hovered = $0 }
    }
}

/// 将桌面鼠标的垂直滚轮事件转为首页封面横排的横向滚动，方便无触控板用户浏览全部游戏。
private struct HorizontalWheelScroll: NSViewRepresentable {
    func makeNSView(context: Context) -> Host { Host() }
    func updateNSView(_ view: Host, context: Context) {}
    static func dismantleNSView(_ view: Host, coordinator: ()) { view.stopObserving() }

    final class Host: NSView {
        private var monitor: Any?
        override func hitTest(_ point: NSPoint) -> NSView? { nil }
        override func isAccessibilityElement() -> Bool { false }
        override func viewDidMoveToWindow() {
            super.viewDidMoveToWindow()
            stopObserving()
            guard window != nil else { return }
            monitor = NSEvent.addLocalMonitorForEvents(matching: .scrollWheel) { [weak self] event in
                self?.handle(event) ?? event
            }
        }
        private func handle(_ event: NSEvent) -> NSEvent? {
            guard let scrollView = enclosingScrollView,
                  let window = scrollView.window,
                  event.window === window,
                  !scrollView.isHiddenOrHasHiddenAncestor,
                  abs(event.scrollingDeltaY) > 0.01,
                  abs(event.scrollingDeltaX) < abs(event.scrollingDeltaY) else {
                return event
            }
            let point = scrollView.convert(event.locationInWindow, from: nil)
            guard scrollView.bounds.contains(point) else { return event }
            let clipView = scrollView.contentView
            guard let documentView = scrollView.documentView else { return event }
            let maxX = max(0, documentView.frame.width - clipView.bounds.width)
            guard maxX > 0 else { return event }
            let delta = event.hasPreciseScrollingDeltas ? event.scrollingDeltaY : event.scrollingDeltaY * 24
            let current = clipView.bounds.origin
            let nextX = min(max(0, current.x - delta), maxX)
            guard abs(nextX - current.x) > 0.01 else { return event }
            clipView.scroll(to: NSPoint(x: nextX, y: current.y))
            scrollView.reflectScrolledClipView(clipView)
            return nil
        }
        func stopObserving() {
            if let monitor { NSEvent.removeMonitor(monitor) }
            monitor = nil
        }
        deinit { stopObserving() }
    }
}

/// 游戏库标题行「…」弹出的菜单（游戏库级动作）。菜单项是一张表（id / 标题 / 图标 / 动作）：界面照表画，单测直接核表里有哪几项、点了发出什么作业，
///   不用在桌面上开窗（离屏 NSHostingView 读不到无障碍树）
struct HomeMoreMenu: View {
    struct Item {
        let id: String, title: String, symbol: String
        let disabled: Bool
        let action: () -> Void
    }
    @ObservedObject var model: S2ArmLauncherModel
    let loc: Localizer
    let dismiss: () -> Void

    var items: [Item] {
        let lang = loc.lang.sharedCode
        return [
            Item(id: "home.refresh", title: loc.t("s2arm.library.refresh"), symbol: "arrow.clockwise", disabled: model.loading) { [model] in model.refresh() },
            // 不连手机、不经总控台：组不带游戏的通用 Raynex.ipa 放进「S2Arm 游戏包」（作业 installUpdate + mode export → export_shell_ipa），
            //   给 LiveContainer / SideStore / AltStore 自签（11-21 维护者；同总控台「别的工具装的」那台手机下的同名按钮）
            Item(id: "home.exportShellIpa", title: BackendText.launcherText("console.button.exportShellIpa", language: lang), symbol: "square.and.arrow.up",
                 disabled: false) { [model] in model.updatePhone(acceptStale: false, repack: [], language: lang, mode: "export") },
        ]
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            ForEach(items, id: \.id) { item in
                Button { dismiss(); item.action() } label: {
                    HStack(spacing: 10) {
                        Image(systemName: item.symbol).font(.system(size: 14, weight: .medium)).frame(width: 20, height: 20)
                        Text(item.title).lineLimit(1)
                    }
                    .frame(maxWidth: .infinity, alignment: .leading).padding(.horizontal, 10).padding(.vertical, 8).contentShape(Rectangle())
                }
                .controllerButtonStyle(.plain).controllerID(item.id).disabled(item.disabled)
            }
        }
        .padding(8).frame(width: 220).font(.manrope(13.5, .semibold)).preferredColorScheme(.dark)
    }
}
