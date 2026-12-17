// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
import SwiftUI
import NXLauncher

/// Compact controls keep the artwork visible; labels remain available to VoiceOver and on hover.
struct ConsoleIconButtonStyle: ButtonStyle {
    var size: CGFloat = 40
    var backgroundless = false   // 顶栏等只要图标的圆钮：不画底与描边，按下变淡（main）
    var accent: Color? = nil     // 强调色（收藏等）：图标、底色与描边按它着色（外部贡献 #1537）
    @Environment(\.isEnabled) private var enabled
    @State private var hovered = false

    func makeBody(configuration: Configuration) -> some View {
        let hot = enabled && hovered
        let tint = accent ?? .white
        let activeTint = accent != nil
        configuration.label
            .labelStyle(.iconOnly)
            .font(.system(size: size > 44 ? 20 : 16, weight: .medium))
            .frame(width: size, height: size)
            .foregroundStyle((activeTint ? tint : .white).opacity(enabled ? 0.95 : 0.35))
            .opacity(backgroundless && configuration.isPressed ? 0.6 : 1)
            .background {
                if !backgroundless {
                    Circle()
                        .fill(activeTint ? tint.opacity(configuration.isPressed ? 0.26 : (hot ? 0.18 : 0.13)) : LauncherTheme.Colors.control)
                        .overlay(Circle().fill(.white.opacity(!activeTint && hot ? 0.05 : 0)))
                }
            }
            .overlay {
                if !backgroundless { Circle().strokeBorder(activeTint ? tint.opacity(hot ? 0.46 : 0.32) : LauncherTheme.Colors.border) }
            }
            .contentShape(Circle())
            .animation(.easeOut(duration: 0.14), value: hovered)
            .onHover { hovered = $0 }
    }
}

/// 首页主操作（启动 / 更新 / 导出 / 查看当前任务）：Switch 白色胶囊，白色焦点环 + 青蓝外光，图标 + 文字。
///   主操作 58 高；次要操作（ConsolePillButtonStyle）与圆钮（ConsoleIconButtonStyle size 42）同排 42 高
struct ConsolePlayButtonStyle: ButtonStyle {
    @Environment(\.isEnabled) private var enabled
    @State private var hovered = false

    func makeBody(configuration: Configuration) -> some View {
        let hot = enabled && hovered
        let spec = LauncherTheme.buttonSpec(.hero, primary: true)
        configuration.label
            .labelStyle(LauncherLabelStyle(iconSize: spec.iconSize, spacing: spec.iconSpacing))
            .font(spec.font)
            .lineLimit(1)
            .padding(.horizontal, spec.horizontalPadding)
            .frame(minWidth: spec.minWidth, minHeight: spec.height, maxHeight: spec.height)
            .foregroundStyle(LauncherPalette.background)
            .background(LauncherPalette.cream.opacity(enabled ? (configuration.isPressed ? 0.82 : (hot ? 0.94 : 1)) : 0.4), in: Capsule(style: .circular))
            .overlay(Capsule(style: .circular).strokeBorder(LauncherPalette.accent.opacity(enabled ? 0.55 : 0), lineWidth: 3).padding(-4))
            .shadow(color: LauncherPalette.accent.opacity(enabled ? 0.22 : 0), radius: 12, y: 2)
            .shadow(color: .black.opacity(0.28), radius: 16, y: 6)
            .scaleEffect(enabled && configuration.isPressed ? 0.985 : (hot ? 1.03 : 1))
            .contentShape(Capsule(style: .circular))
            .animation(.easeOut(duration: 0.14), value: hovered)
            .onHover { hovered = $0 }
    }
}

/// 首页次要操作（导出… / 无需更新 / 更新这款）：42 高胶囊，面板灰底 + 细边（同圆钮），与主按钮同圆心形状
struct ConsolePillButtonStyle: ButtonStyle {
    @Environment(\.isEnabled) private var enabled
    @State private var hovered = false

    func makeBody(configuration: Configuration) -> some View {
        let hot = enabled && hovered
        let spec = LauncherTheme.buttonSpec(.hero, primary: false)
        configuration.label
            .labelStyle(LauncherLabelStyle(iconSize: spec.iconSize, spacing: spec.iconSpacing))
            .font(spec.font)
            .lineLimit(1)
            .padding(.horizontal, spec.horizontalPadding)
            .frame(minHeight: spec.height, maxHeight: spec.height)
            .foregroundStyle(.white.opacity(enabled ? 0.95 : 0.35))
            .background {
                Capsule(style: .circular)
                    .fill(configuration.isPressed ? LauncherTheme.Colors.pressed : LauncherPalette.surface)
                    .overlay(Capsule(style: .circular).fill(.white.opacity(hot && !configuration.isPressed ? 0.05 : 0)))
            }
            .overlay(Capsule(style: .circular).strokeBorder(LauncherTheme.Colors.border))
            .contentShape(Capsule(style: .circular))
            .animation(.easeOut(duration: 0.14), value: hovered)
            .onHover { hovered = $0 }
    }
}

/// 图标 + 文字，图标比文字略大、垂直居中
struct ConsoleLabelStyle: LabelStyle {
    func makeBody(configuration: Configuration) -> some View {
        HStack(spacing: 8) {
            configuration.icon.font(.system(size: 17, weight: .semibold))
            configuration.title
        }
    }
}

// 圆钮 / 胶囊：焦点框跟着画成圆 / 胶囊
extension ConsoleIconButtonStyle: PadRingShaped { var padRingRadius: CGFloat { .infinity } }
extension ConsolePillButtonStyle: PadRingShaped { var padRingRadius: CGFloat { .infinity } }
extension ConsolePlayButtonStyle: PadRingShaped {   // 白底胶囊：贴边的白框看不见，改外扩青蓝外光
    var padRingRadius: CGFloat { .infinity }
    var padRingOutset: CGFloat { LauncherTheme.Focus.creamOutset }
}
